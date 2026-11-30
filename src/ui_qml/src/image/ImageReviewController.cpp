#include "dvs/ui/ImageReviewController.h"

#include "ByteLruCache.h"
#include "ImageHeaderProbe.h"

#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QUrlQuery>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

namespace dvs::ui {
namespace {

constexpr qreal kMinZoom = 0.1;
constexpr qreal kMaxZoom = 64.0;
constexpr int kMaxImageEdge = 8192;
constexpr qint64 kMaxDecodedImageBytes = 128LL * 1024LL * 1024LL;

std::mutex g_loaderMutex;
ImageReviewController::StillImageLoader g_stillImageLoader;
ImageReviewController::StillImageProbe g_stillImageProbe;
ImageReviewController::StillImageColorProbe g_stillImageColorProbe;
std::atomic<quint64> g_loaderRevision{1U};

[[nodiscard]] ImageReviewController::StillImageLoader processStillImageLoader() {
    const std::lock_guard lock{g_loaderMutex};
    return g_stillImageLoader;
}

[[nodiscard]] ImageReviewController::StillImageProbe processStillImageProbe() {
    const std::lock_guard lock{g_loaderMutex};
    return g_stillImageProbe;
}

[[nodiscard]] qreal clampZoom(const qreal value) noexcept {
    // A non-finite request is a saturated one, not "no request": +inf is a zoom-out
    // demand past the ceiling and -inf one past the floor, so they clamp to the
    // respective end instead of collapsing to 1.0 (which made an enormous wheel step
    // indistinguishable from no change at all, and swallowed the limit notice).
    if (std::isnan(value)) {
        return 1.0;
    }
    if (value > kMaxZoom) {
        return kMaxZoom;
    }
    if (value < kMinZoom) {
        return kMinZoom;
    }
    return value;
}

[[nodiscard]] int channel8(const int value) noexcept {
    return std::clamp(value, 0, 255);
}

[[nodiscard]] bool isDifferenceMode(const int mode) noexcept {
    // Wipe (5) is a spatial comparison, not a per-pixel diff request.
    return mode >= ImageReviewController::AbsDifference &&
           (mode <= ImageReviewController::Highlight ||
            mode == ImageReviewController::AlphaDifference);
}

// The neutral mask drawn where the alpha filter hides a pixel. Byte-identical to the QML
// CheckerboardBackground pair (#272727 / #404040) so a filtered region reads as "no value
// here" and never as "this pixel was black".
constexpr QRgb kAlphaFilterMaskA = 0xff272727;
constexpr QRgb kAlphaFilterMaskB = 0xff404040;
// The filter ships off; "off" and "on with T = 0" are deliberately different states.
constexpr int kDefaultAlphaThreshold = 0;
constexpr int kMaxAlphaThreshold = 255;
// Digits after the decimal point in the normalized readout. Six is enough to tell a
// 1/255 step (0.003922) from a 1/65535 step while keeping the field width stable.
constexpr int kNormalizedDigits = 6;

// Six decimals, never a negative zero, and no exponent form: the readout and the copied
// text must stay byte-comparable between the two.
[[nodiscard]] QString fixedNormalized(const qreal value) {
    qreal clamped = value;
    if (!std::isfinite(clamped)) {
        clamped = 0.0;
    }
    // Snap values that round to zero so "-0.000000" can never reach the UI or the
    // clipboard; the sign of a real delta is unaffected.
    if (std::abs(clamped) < 0.5e-6) {
        clamped = 0.0;
    }
    return QString::number(clamped, 'f', kNormalizedDigits);
}

// A signed delta on the normalized scale: the sign is part of the meaning (Δ = B − A), so
// a negative value keeps it and a positive one is marked, exactly as the integer form
// does. Only a value that rounds to zero carries no sign, which is what keeps
// "-0.000000" out of the readout and the clipboard.
[[nodiscard]] QString signedNormalized(const qreal delta) {
    QString magnitude = fixedNormalized(std::abs(delta));
    if (delta > 0.0) {
        return QString(QChar('+')) + magnitude;
    }
    if (delta < 0.0) {
        return QString(QChar('-')) + magnitude;
    }
    return magnitude;
}

[[nodiscard]] bool dimensionsWithinBudget(const int width, const int height, QString* error) {
    if (width <= 0 || height <= 0) {
        if (error != nullptr) {
            *error = QObject::tr("图像尺寸为空。");
        }
        return false;
    }
    if (width > kMaxImageEdge || height > kMaxImageEdge) {
        if (error != nullptr) {
            *error = QObject::tr("图像单边超过 %1 像素。").arg(kMaxImageEdge);
        }
        return false;
    }
    const qint64 decodedBytes = static_cast<qint64>(width) * static_cast<qint64>(height) * 4LL;
    if (decodedBytes > kMaxDecodedImageBytes) {
        if (error != nullptr) {
            *error = QObject::tr("图像超出解码内存预算。");
        }
        return false;
    }
    return true;
}

[[nodiscard]] QString imageContentIdentity(const QImage& image) {
    if (image.isNull()) {
        return {};
    }
    return QStringLiteral("image:%1|%2x%3|%4")
        .arg(image.cacheKey(), 0, 16)
        .arg(image.width())
        .arg(image.height())
        .arg(static_cast<int>(image.format()));
}

[[nodiscard]] QVariantMap pixelMap(const int x, const int y, const QRgb pixel) {
    const int alpha = qAlpha(pixel);
    return QVariantMap{
        {QStringLiteral("valid"), true},
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("r"), qRed(pixel)},
        {QStringLiteral("g"), qGreen(pixel)},
        {QStringLiteral("b"), qBlue(pixel)},
        {QStringLiteral("a"), alpha},
        // Normalized alpha readout: A=128 → "50.2%". Always relative to the decoded
        // straight-alpha buffer, never to a premultiplied representation.
        {QStringLiteral("alphaPercent"),
         QString::number(static_cast<double>(alpha) / 255.0 * 100.0, 'f', 1)},
        {QStringLiteral("hex"), QColor(pixel).name(QColor::HexRgb).toUpper()},
    };
}

} // namespace

struct DifferenceEntry final {
    ImagePairLoader::DifferenceResult result;
};

struct ImageReviewController::AsyncState final {
    explicit AsyncState(ImageReviewController* owner) : loader(owner) {}

    enum class PendingKind : std::uint8_t {
        None,
        Primary,
        Secondary,
        Pair,
        ReplacePrimary,
        ReplaceSecondary,
    };

    ImagePairLoader loader;
    ByteLruCache<DifferenceEntry> diffCache{
        64LL * 1024LL * 1024LL, [](const DifferenceEntry& entry) {
            return entry.result.image.isNull()
                       ? 0
                       : static_cast<qint64>(entry.result.image.sizeInBytes());
        }};
    quint64 activeLoadRequestId = 0;
    PendingKind pendingKind = PendingKind::None;
    int pendingPairId = -1;
    quint64 activeDifferenceRequestId = 0;
    quint64 sourceGeneration = 0;
    bool differencePending = false;
    QString primaryIdentity;
    QString secondaryIdentity;
};

ImageReviewController::ImageReviewController(QObject* parent)
    : QObject(parent), async_(std::make_unique<AsyncState>(this)) {}

ImageReviewController::~ImageReviewController() = default;

void ImageReviewController::setProcessStillImageLoader(StillImageLoader loader) {
    {
        const std::lock_guard lock{g_loaderMutex};
        g_stillImageLoader = std::move(loader);
    }
    ++g_loaderRevision;
}

void ImageReviewController::setProcessStillImageProbe(StillImageProbe probe) {
    {
        const std::lock_guard lock{g_loaderMutex};
        g_stillImageProbe = std::move(probe);
    }
    ++g_loaderRevision;
}

void ImageReviewController::setProcessStillImageColorProbe(StillImageColorProbe probe) {
    {
        const std::lock_guard lock{g_loaderMutex};
        g_stillImageColorProbe = std::move(probe);
    }
    ++g_loaderRevision;
}

bool ImageReviewController::hasPrimary() const noexcept {
    return !primary_.isNull();
}

bool ImageReviewController::hasSecondary() const noexcept {
    return !secondary_.isNull();
}

bool ImageReviewController::hasPair() const noexcept {
    return hasPrimary() && hasSecondary();
}

int ImageReviewController::primaryWidth() const noexcept {
    return primary_.width();
}

int ImageReviewController::primaryHeight() const noexcept {
    return primary_.height();
}

int ImageReviewController::secondaryWidth() const noexcept {
    return secondary_.width();
}

int ImageReviewController::secondaryHeight() const noexcept {
    return secondary_.height();
}

QString ImageReviewController::primaryPath() const {
    return primaryPath_;
}

QString ImageReviewController::secondaryPath() const {
    return secondaryPath_;
}

int ImageReviewController::compareMode() const noexcept {
    return compareMode_;
}

int ImageReviewController::viewMode() const noexcept {
    return viewMode_;
}

void ImageReviewController::setViewMode(const int mode) {
    if (mode < RgbaView || mode > RgbOpaqueView || viewMode_ == mode) {
        return;
    }
    viewMode_ = mode;
    // Derived channel views are invalidated so the next display/sample re-derives them.
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    clearCursorPixel();
    bumpGeneration();
}

bool ImageReviewController::openPending() const noexcept {
    return async_ != nullptr && async_->activeLoadRequestId != 0;
}

bool ImageReviewController::diffPending() const noexcept {
    return async_ != nullptr && async_->differencePending;
}

void ImageReviewController::setCompareMode(const int mode) {
    // Fade (7) is a presentation-only comparison mode; it must pass the range guard so the
    // QML entry point can actually engage it instead of silently no-oping.
    if (mode < PrimaryOnly || mode > Fade) {
        return;
    }
    if (compareMode_ == mode) {
        return;
    }
    if (mode != PrimaryOnly && mode != SideBySide && !hasPair()) {
        // Preserve an existing failure source (e.g. a failed pair open); only fill the
        // generic hint when nothing else explains the state (T1 error-text retention).
        if (errorText_.isEmpty()) {
            setError(tr("请打开第二张图片进行对比。"));
        }
        return;
    }
    compareMode_ = mode;
    if (isDifferenceMode(mode)) {
        requestDifferenceForCurrentMode();
        return;
    }
    cancelDifferenceRequest();
    errorText_.clear();
    emit stateChanged();
}

qreal ImageReviewController::wipePosition() const noexcept {
    return wipePosition_;
}

void ImageReviewController::setWipePosition(const qreal position) {
    const qreal clamped = std::max(0.0, std::min(1.0, position));
    if (!qFuzzyCompare(clamped, wipePosition_)) {
        wipePosition_ = clamped;
        emit viewChanged();
    }
}

int ImageReviewController::wipeOrientation() const noexcept {
    return wipeOrientation_;
}

void ImageReviewController::setWipeOrientation(const int orientation) {
    const int clamped = std::max(0, std::min(1, orientation));
    if (wipeOrientation_ != clamped) {
        wipeOrientation_ = clamped;
        emit viewChanged();
    }
}

qreal ImageReviewController::fadePosition() const noexcept {
    return fadePosition_;
}

void ImageReviewController::setFadePosition(const qreal position) {
    const qreal clamped = std::max(0.0, std::min(1.0, position));
    if (clamped != fadePosition_) {
        fadePosition_ = clamped;
        emit viewChanged();
    }
}

qreal ImageReviewController::zoom() const noexcept {
    return zoom_;
}

qreal ImageReviewController::panX() const noexcept {
    return panX_;
}

qreal ImageReviewController::panY() const noexcept {
    return panY_;
}

QVariantMap ImageReviewController::cursorPixel() const {
    return cursorPixel_;
}

QString ImageReviewController::errorText() const {
    return errorText_;
}

int ImageReviewController::contentGeneration() const noexcept {
    return contentGeneration_;
}

int ImageReviewController::maxAbsDifference() const noexcept {
    return maxAbsDifference_;
}

double ImageReviewController::meanAbsDifference() const noexcept {
    return meanAbsDifference_;
}

int ImageReviewController::committedPairId() const noexcept {
    return committedPairId_;
}

bool ImageReviewController::hasDiffResult() const noexcept {
    return hasDiffResult_;
}

bool ImageReviewController::diffResampled() const noexcept {
    return diffResampled_;
}

bool ImageReviewController::alphaDifferenceOnly() const noexcept {
    return alphaDifferenceOnly_;
}

int ImageReviewController::peakAlphaDifference() const noexcept {
    return peakAlphaDifference_;
}

double ImageReviewController::meanAlphaDifference() const noexcept {
    return meanAlphaDifference_;
}

qint64 ImageReviewController::alphaChangedPixels() const noexcept {
    return alphaChangedPixels_;
}

bool ImageReviewController::diffHasAlpha() const noexcept {
    return diffHasAlpha_;
}

int ImageReviewController::primaryBitDepth() const noexcept {
    return primaryInfo_.bitDepth;
}

int ImageReviewController::primaryChannels() const noexcept {
    return primaryInfo_.channels;
}

bool ImageReviewController::primaryHasAlpha() const noexcept {
    return primaryInfo_.hasAlpha;
}

QString ImageReviewController::primarySourceFormat() const {
    return primaryInfo_.sourceFormat;
}

bool ImageReviewController::primaryDisplayConverted() const noexcept {
    return primaryInfo_.displayConverted;
}

int ImageReviewController::secondaryBitDepth() const noexcept {
    return secondaryInfo_.bitDepth;
}

int ImageReviewController::secondaryChannels() const noexcept {
    return secondaryInfo_.channels;
}

bool ImageReviewController::secondaryHasAlpha() const noexcept {
    return secondaryInfo_.hasAlpha;
}

QString ImageReviewController::secondarySourceFormat() const {
    return secondaryInfo_.sourceFormat;
}

bool ImageReviewController::secondaryDisplayConverted() const noexcept {
    return secondaryInfo_.displayConverted;
}

namespace {

// COLOR1: which point of the pixel path the probe/difference statistics read. A source that
// needed a decode conversion is labelled as display values; only a plain RGBA8 source keeps
// the file's own code values in the analysis buffer.
[[nodiscard]] ImagePixelValuePath analysisValuePath(const StillImageSourceInfo& info) noexcept {
    return info.displayConverted ? ImagePixelValuePath::DecodedDisplayRgba8
                                 : ImagePixelValuePath::FileRgba8CodeValues;
}

// COLOR3: one sentence naming every colour state the user can be in. The status must never
// let "profile declared" read as "colour-managed display"; the display-environment clause is
// appended until COLOR5 actually verifies a Windows output path. COLOR4 adds the display
// conversion state: applied only when the engine parsed the profile and the switch is on.
[[nodiscard]] QString colorStatusText(const StillImageSourceInfo& info,
                                      const bool displayVerified,
                                      const bool displayEnabled) {
    QString text;
    const bool displayApplied =
        info.color.profileStatus == ImageColorProfileStatus::EmbeddedSupported &&
        info.colorSpace.isValid() && displayEnabled;
    switch (info.color.profileStatus) {
    case ImageColorProfileStatus::NotProbed:
        text = QObject::tr("颜色：未探测（该加载路径未提供配置文件）");
        break;
    case ImageColorProfileStatus::None:
        text = QObject::tr("颜色：无嵌入配置（按 sRGB 假设观察，未验证）");
        break;
    case ImageColorProfileStatus::EmbeddedSupported:
        if (displayApplied) {
            text = QObject::tr("颜色：已应用文件配置转换");
        } else if (!displayEnabled) {
            text = QObject::tr("颜色：嵌入配置有效，显示转换已关闭");
        } else {
            text = QObject::tr("颜色：嵌入配置有效，转换引擎未就绪");
        }
        break;
    case ImageColorProfileStatus::EmbeddedUnsupported:
        text = QObject::tr("颜色：配置不受支持（未应用，回退显示）");
        break;
    case ImageColorProfileStatus::Corrupt:
        text = QObject::tr("颜色：配置损坏（未应用，回退显示）");
        break;
    }
    if (!info.color.profileDataSpace.isEmpty()) {
        text += QObject::tr(" · %1").arg(info.color.profileDataSpace.trimmed());
    }
    if (!displayVerified) {
        text += QObject::tr(" · 显示环境未验证");
    }
    return text;
}

// Compact form for the always-visible status badge. It keeps the same state switch and the
// same "not verified" admission, but fits next to the readouts at the minimum window size.
[[nodiscard]] QString colorStateCompactText(const StillImageSourceInfo& info,
                                            const bool displayVerified,
                                            const bool displayEnabled) {
    QString text;
    const bool displayApplied =
        info.color.profileStatus == ImageColorProfileStatus::EmbeddedSupported &&
        info.colorSpace.isValid() && displayEnabled;
    switch (info.color.profileStatus) {
    case ImageColorProfileStatus::NotProbed:
        text = QObject::tr("颜色未探测");
        break;
    case ImageColorProfileStatus::None:
        text = QObject::tr("颜色：无配置·sRGB 假设");
        break;
    case ImageColorProfileStatus::EmbeddedSupported:
        if (displayApplied) {
            text = QObject::tr("颜色：已转换");
        } else if (!displayEnabled) {
            text = QObject::tr("颜色：转换已关闭");
        } else {
            text = QObject::tr("颜色：配置未转换");
        }
        break;
    case ImageColorProfileStatus::EmbeddedUnsupported:
        text = QObject::tr("颜色：配置不支持");
        break;
    case ImageColorProfileStatus::Corrupt:
        text = QObject::tr("颜色：配置损坏");
        break;
    }
    if (!displayVerified) {
        text += QObject::tr(" · 显示未验证");
    }
    return text;
}

} // namespace

int ImageReviewController::primaryColorProfileStatus() const noexcept {
    return static_cast<int>(primaryInfo_.color.profileStatus);
}

QString ImageReviewController::primaryColorProfileSha256() const {
    return primaryInfo_.color.profileSha256;
}

QString ImageReviewController::primaryColorProfileDataSpace() const {
    return primaryInfo_.color.profileDataSpace;
}

QString ImageReviewController::primaryColorProfileClass() const {
    return primaryInfo_.color.profileClass;
}

int ImageReviewController::primaryColorProfileVersionMajor() const noexcept {
    return primaryInfo_.color.profileVersionMajor;
}

int ImageReviewController::primaryDeclaredPrimaries() const noexcept {
    return primaryInfo_.color.declaredPrimaries;
}

int ImageReviewController::primaryDeclaredTransfer() const noexcept {
    return primaryInfo_.color.declaredTransfer;
}

int ImageReviewController::primaryDeclaredColorSpace() const noexcept {
    return primaryInfo_.color.declaredColorSpace;
}

bool ImageReviewController::primaryColorConversionApplied() const noexcept {
    return primaryInfo_.color.conversionApplied;
}

QString ImageReviewController::primaryColorStatusText() const {
    return colorStatusText(primaryInfo_, displayColorEnvironmentVerified(), colorDisplayEnabled_);
}

QString ImageReviewController::primaryColorStateCompactText() const {
    return colorStateCompactText(
        primaryInfo_, displayColorEnvironmentVerified(), colorDisplayEnabled_);
}

bool ImageReviewController::primaryColorProfileNeedsFallback() const noexcept {
    return imageColorProfileNeedsFallback(primaryInfo_.color.profileStatus);
}

int ImageReviewController::secondaryColorProfileStatus() const noexcept {
    return static_cast<int>(secondaryInfo_.color.profileStatus);
}

QString ImageReviewController::secondaryColorProfileSha256() const {
    return secondaryInfo_.color.profileSha256;
}

QString ImageReviewController::secondaryColorProfileDataSpace() const {
    return secondaryInfo_.color.profileDataSpace;
}

QString ImageReviewController::secondaryColorProfileClass() const {
    return secondaryInfo_.color.profileClass;
}

int ImageReviewController::secondaryColorProfileVersionMajor() const noexcept {
    return secondaryInfo_.color.profileVersionMajor;
}

int ImageReviewController::secondaryDeclaredPrimaries() const noexcept {
    return secondaryInfo_.color.declaredPrimaries;
}

int ImageReviewController::secondaryDeclaredTransfer() const noexcept {
    return secondaryInfo_.color.declaredTransfer;
}

int ImageReviewController::secondaryDeclaredColorSpace() const noexcept {
    return secondaryInfo_.color.declaredColorSpace;
}

bool ImageReviewController::secondaryColorConversionApplied() const noexcept {
    return secondaryInfo_.color.conversionApplied;
}

QString ImageReviewController::secondaryColorStatusText() const {
    return colorStatusText(secondaryInfo_, displayColorEnvironmentVerified(), colorDisplayEnabled_);
}

QString ImageReviewController::secondaryColorStateCompactText() const {
    return colorStateCompactText(
        secondaryInfo_, displayColorEnvironmentVerified(), colorDisplayEnabled_);
}

bool ImageReviewController::secondaryColorProfileNeedsFallback() const noexcept {
    return imageColorProfileNeedsFallback(secondaryInfo_.color.profileStatus);
}

int ImageReviewController::primaryAnalysisValuePath() const noexcept {
    return static_cast<int>(analysisValuePath(primaryInfo_));
}

int ImageReviewController::secondaryAnalysisValuePath() const noexcept {
    return static_cast<int>(analysisValuePath(secondaryInfo_));
}

bool ImageReviewController::primaryNativeValuePathAvailable() const noexcept {
    return !primaryNative_.isNull();
}

bool ImageReviewController::secondaryNativeValuePathAvailable() const noexcept {
    return !secondaryNative_.isNull();
}

bool ImageReviewController::displayColorEnvironmentVerified() const noexcept {
    // COLOR5 owns this claim. Until a Windows output path has been verified, every display
    // status says so instead of inheriting "colour managed" from a profile being present.
    return false;
}

bool ImageReviewController::colorDisplayEnabled() const noexcept {
    return colorDisplayEnabled_;
}

void ImageReviewController::setColorDisplayEnabled(const bool enabled) {
    if (colorDisplayEnabled_ == enabled) {
        return;
    }
    colorDisplayEnabled_ = enabled;
    {
        const std::lock_guard lock{viewCacheMutex_};
        primaryViewCache_ = QImage();
        secondaryViewCache_ = QImage();
        viewCacheGeneration_ = -1;
    }
    emit colorDisplayChanged();
    emit stateChanged();
}

bool ImageReviewController::primaryColorDisplayApplied() const noexcept {
    return colorDisplayEnabled_ &&
           primaryInfo_.color.profileStatus == ImageColorProfileStatus::EmbeddedSupported &&
           primaryInfo_.colorSpace.isValid();
}

bool ImageReviewController::secondaryColorDisplayApplied() const noexcept {
    return colorDisplayEnabled_ &&
           secondaryInfo_.color.profileStatus == ImageColorProfileStatus::EmbeddedSupported &&
           secondaryInfo_.colorSpace.isValid();
}

bool ImageReviewController::resampleAllowed() const noexcept {
    return resampleAllowed_;
}

int ImageReviewController::diffGain() const noexcept {
    return diffGain_;
}

void ImageReviewController::setDiffGain(const int gain) {
    const int clamped = std::clamp(gain, kMinimumDifferenceGain, kMaximumDifferenceGain);
    if (diffGain_ == clamped) {
        return;
    }
    diffGain_ = clamped;
    if (isDifferenceMode(compareMode_) && hasPair() && hasDiffResult_) {
        // The pair analysis (and therefore every statistic) is unchanged; only the display
        // variant is re-rendered from the cached field.
        requestDifferenceForCurrentMode();
        return;
    }
    emit stateChanged();
}

bool ImageReviewController::nativeStatsAvailable() const noexcept {
    return nativeStatsAvailable_;
}

int ImageReviewController::nativeMaxAbsDifference() const noexcept {
    return nativeMaxAbsDifference_;
}

double ImageReviewController::nativeMeanAbsDifference() const noexcept {
    return nativeMeanAbsDifference_;
}

int ImageReviewController::nativePeakAlphaDifference() const noexcept {
    return nativePeakAlphaDifference_;
}

qint64 ImageReviewController::nativeChangedPixels() const noexcept {
    return nativeChangedPixels_;
}

qint64 ImageReviewController::nativeBeyondDisplayPixels() const noexcept {
    return nativeBeyondDisplayPixels_;
}

bool ImageReviewController::displayEqualButNativeDifferent() const noexcept {
    return nativeBeyondDisplayPixels_ > 0;
}

QString ImageReviewController::nativeStatsText() const {
    if (!nativeStatsAvailable_) {
        return {};
    }
    // "Converted RGBA16" is deliberate: the sidecar is a decoder conversion of the source
    // plane, so these are not raw file channel values even though they carry 16 bits.
    QString text = tr("转换后 RGBA16 码值：峰值 %1 · 均值 %2 · 差异像素 %3")
                       .arg(nativeMaxAbsDifference_)
                       .arg(nativeMeanAbsDifference_, 0, 'f', 2)
                       .arg(nativeChangedPixels_);
    if (nativePeakAlphaDifference_ > 0) {
        text += tr(" · 峰值 α %1").arg(nativePeakAlphaDifference_);
    }
    if (nativeBeyondDisplayPixels_ > 0) {
        text += tr(" · 其中 %1 像素在 RGBA8 显示缓冲上相同").arg(nativeBeyondDisplayPixels_);
    }
    return text;
}

void ImageReviewController::setResampleAllowed(const bool allowed) {
    if (resampleAllowed_ == allowed) {
        return;
    }
    resampleAllowed_ = allowed;
    if (isDifferenceMode(compareMode_) && hasPair()) {
        // T4: toggling the policy invalidates any in-flight value, then either hits the
        // matching derived cache or schedules one bounded background computation.
        requestDifferenceForCurrentMode();
        return;
    }
    emit stateChanged();
}

QString ImageReviewController::diffScopeText() const {
    // Scope contract: the difference image and every statistic are computed from the decoded
    // RGBA8 display buffers, and the rendered image is amplified by diffGain while the numbers
    // stay raw 8-bit deltas. Converted RGBA64 sidecars are reported separately; they are not raw
    // file planes. Alpha is straight (unassociated) on both sides, so a difference between a
    // premultiplied and a straight representation is never judged as a broken asset.
    if (compareMode_ == AlphaDifference) {
        return tr("解码后 RGBA8（直通 alpha）；差异为 alpha 差值，非 RGB；图放大 ×%1")
            .arg(diffGain_);
    }
    QString text = tr("解码后 RGBA8（直通 alpha）；图放大 ×%1，统计为原始值").arg(diffGain_);
    text += (diffHasAlpha_ || primaryHasAlpha() || secondaryHasAlpha())
                ? tr("；差异统计为 RGB（不含 alpha），alpha 为直通值")
                : tr("；差异统计为 RGB（不含 alpha）");
    if (nativeStatsAvailable_) {
        text += tr("；另见转换后 RGBA16 统计");
    }
    return text;
}

// Callers that inject a buffer without decoder metadata retain unknown provenance.
bool ImageReviewController::openPrimaryImage(QImage image, QString pathLabel) {
    return openPrimaryImage(std::move(image), std::move(pathLabel), StillImageSourceInfo{});
}

bool ImageReviewController::openPrimaryImage(QImage image,
                                             QString pathLabel,
                                             StillImageSourceInfo info) {
    if (image.isNull()) {
        setError(tr("无法打开图片。"));
        return false;
    }
    QString dimensionError;
    if (!dimensionsWithinBudget(image.width(), image.height(), &dimensionError)) {
        setError(dimensionError);
        return false;
    }
    // Same observation contract as the pair path: only the very first image starts at the
    // default view; a folder walk or a replacement keeps the region under the pointer.
    const bool hadPrimary = hasPrimary();
    cancelPendingOpen();
    cancelDifferenceRequest();
    // New content: the previous pair's analysis field (and the buffers it pins) must not be
    // reused even when the replacement is filed under the same name.
    async_->loader.clearAnalysisCache();
    ++async_->sourceGeneration;
    resetDifferenceState();
    primary_ = std::move(image);
    // Direct injection carries no original-depth sidecar; clear any stale one.
    primaryNative_ = QImage();
    primaryPath_ = std::move(pathLabel);
    primaryInfo_ = std::move(info);
    // Only fall back to the buffer when the source provenance is unknown: a loader-reported
    // gray source (hasAlpha=false) must not be re-labeled alpha just because the display
    // buffer is RGBA8.
    if (primaryInfo_.sourceFormat.isEmpty()) {
        primaryInfo_.hasAlpha = primary_.hasAlphaChannel();
        primaryInfo_.channels = 4;
    }
    async_->primaryIdentity = imageContentIdentity(primary_);
    errorText_.clear();
    if (compareMode_ != PrimaryOnly && compareMode_ != SideBySide && !hasPair()) {
        compareMode_ = PrimaryOnly;
    }
    if (!retainsObservationPosition(hadPrimary)) {
        resetView();
    }
    bumpGeneration();
    return true;
}

bool ImageReviewController::openSecondaryImage(QImage image, QString pathLabel) {
    return openSecondaryImage(std::move(image), std::move(pathLabel), StillImageSourceInfo{});
}

bool ImageReviewController::openSecondaryImage(QImage image,
                                               QString pathLabel,
                                               StillImageSourceInfo info) {
    if (image.isNull()) {
        setError(tr("无法打开图片。"));
        return false;
    }
    QString dimensionError;
    if (!dimensionsWithinBudget(image.width(), image.height(), &dimensionError)) {
        setError(dimensionError);
        return false;
    }
    cancelPendingOpen();
    cancelDifferenceRequest();
    async_->loader.clearAnalysisCache();
    ++async_->sourceGeneration;
    resetDifferenceState();
    secondary_ = std::move(image);
    secondaryNative_ = QImage();
    secondaryPath_ = std::move(pathLabel);
    secondaryInfo_ = std::move(info);
    if (secondaryInfo_.sourceFormat.isEmpty()) {
        secondaryInfo_.hasAlpha = secondary_.hasAlphaChannel();
        secondaryInfo_.channels = 4;
    }
    async_->secondaryIdentity = imageContentIdentity(secondary_);
    errorText_.clear();
    if (compareMode_ == PrimaryOnly && hasPair()) {
        compareMode_ = SideBySide;
    }
    bumpGeneration();
    return true;
}

void ImageReviewController::deliverLoadResultForTesting(ImagePairLoader::Result result) {
    handleLoadFinished(std::move(result));
}

bool ImageReviewController::openPrimary(const QUrl& url) {
    QImage image;
    QImage nativeImage;
    StillImageSourceInfo info;
    QString error;
    if (!loadChecked(url, &image, &nativeImage, &info, &error)) {
        setError(error);
        return false;
    }
    if (!openPrimaryImage(std::move(image),
                          url.isLocalFile() ? url.toLocalFile() : url.toString(),
                          std::move(info))) {
        return false;
    }
    // The injection overload clears the sidecar; restore the one loaded with this image.
    primaryNative_ = std::move(nativeImage);
    return true;
}

bool ImageReviewController::openSecondary(const QUrl& url) {
    QImage image;
    QImage nativeImage;
    StillImageSourceInfo info;
    QString error;
    if (!loadChecked(url, &image, &nativeImage, &info, &error)) {
        setError(error);
        return false;
    }
    if (!openSecondaryImage(std::move(image),
                            url.isLocalFile() ? url.toLocalFile() : url.toString(),
                            std::move(info))) {
        return false;
    }
    secondaryNative_ = std::move(nativeImage);
    return true;
}

bool ImageReviewController::openPairImages(QImage primary,
                                           QString primaryLabel,
                                           QImage secondary,
                                           QString secondaryLabel,
                                           const int pairId) {
    return openPairImages(std::move(primary),
                          std::move(primaryLabel),
                          std::move(secondary),
                          std::move(secondaryLabel),
                          pairId,
                          StillImageSourceInfo{},
                          StillImageSourceInfo{});
}

bool ImageReviewController::openPairImages(QImage primary,
                                           QString primaryLabel,
                                           QImage secondary,
                                           QString secondaryLabel,
                                           const int pairId,
                                           StillImageSourceInfo primaryInfo,
                                           StillImageSourceInfo secondaryInfo) {
    // Validate both sides before touching any member: a failed candidate must leave the
    // previous committed pair (or the explicit empty state) fully intact (T1 atomicity).
    if (primary.isNull() || secondary.isNull()) {
        setError(tr("无法打开图片。"));
        return false;
    }
    if (primary.width() > kMaxImageEdge || primary.height() > kMaxImageEdge ||
        secondary.width() > kMaxImageEdge || secondary.height() > kMaxImageEdge) {
        setError(tr("图像单边超过 %1 像素。").arg(kMaxImageEdge));
        return false;
    }
    if (!dimensionsWithinBudget(primary.width(), primary.height(), &errorText_) ||
        !dimensionsWithinBudget(secondary.width(), secondary.height(), &errorText_)) {
        // dimensionsWithinBudget writes the concrete failure source above.
        emit stateChanged();
        return false;
    }
    const bool hadPrimary = hasPrimary();
    const QSize previousPrimarySize = primary_.size();
    cancelPendingOpen();
    cancelDifferenceRequest();
    async_->loader.clearAnalysisCache();
    ++async_->sourceGeneration;
    resetDifferenceState();
    primary_ = std::move(primary);
    secondary_ = std::move(secondary);
    primaryNative_ = QImage();
    secondaryNative_ = QImage();
    primaryPath_ = std::move(primaryLabel);
    secondaryPath_ = std::move(secondaryLabel);
    primaryInfo_ = std::move(primaryInfo);
    secondaryInfo_ = std::move(secondaryInfo);
    if (primaryInfo_.sourceFormat.isEmpty()) {
        primaryInfo_.hasAlpha = primary_.hasAlphaChannel();
        primaryInfo_.channels = 4;
    }
    if (secondaryInfo_.sourceFormat.isEmpty()) {
        secondaryInfo_.hasAlpha = secondary_.hasAlphaChannel();
        secondaryInfo_.channels = 4;
    }
    async_->primaryIdentity = imageContentIdentity(primary_);
    async_->secondaryIdentity = imageContentIdentity(secondary_);
    committedPairId_ = pairId;
    errorText_.clear();
    QString modeExplanation;
    compareMode_ = retainedCompareModeFor(
        hadPrimary, previousPrimarySize, primary_.size(), secondary_.size(), &modeExplanation);
    if (!modeExplanation.isEmpty()) {
        // The mode fell back because the new pair is not pixel-comparable; the reason
        // stays visible instead of silently switching the user's selected mode (T6).
        errorText_ = modeExplanation;
    }
    if (!retainsObservationPosition(hadPrimary)) {
        resetView();
    }
    bumpGeneration();
    if (isDifferenceMode(compareMode_)) {
        // A retained diff mode stays live: the new pair's difference is computed on
        // demand in the background (T4/T6).
        requestDifferenceForCurrentMode();
    }
    return true;
}

bool ImageReviewController::openPairAtomically(const QUrl& primary,
                                               const QUrl& secondary,
                                               const int pairId) {
    QImage primaryImage;
    QImage primaryNative;
    StillImageSourceInfo primaryInfo;
    QString primaryError;
    if (!loadChecked(primary, &primaryImage, &primaryNative, &primaryInfo, &primaryError)) {
        setError(tr("无法打开 A：%1").arg(primaryError));
        return false;
    }
    QImage secondaryImage;
    QImage secondaryNative;
    StillImageSourceInfo secondaryInfo;
    QString secondaryError;
    if (!loadChecked(
            secondary, &secondaryImage, &secondaryNative, &secondaryInfo, &secondaryError)) {
        setError(tr("无法打开 B：%1").arg(secondaryError));
        return false;
    }
    if (!openPairImages(std::move(primaryImage),
                        primary.isLocalFile() ? primary.toLocalFile() : primary.toString(),
                        std::move(secondaryImage),
                        secondary.isLocalFile() ? secondary.toLocalFile() : secondary.toString(),
                        pairId,
                        std::move(primaryInfo),
                        std::move(secondaryInfo))) {
        return false;
    }
    primaryNative_ = std::move(primaryNative);
    secondaryNative_ = std::move(secondaryNative);
    return true;
}

int ImageReviewController::requestOpenPrimary(const QUrl& url, const int pairId) {
    const QString label = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (!url.isValid() || label.isEmpty()) {
        setError(tr("图片路径无效。"));
        return -1;
    }
    cancelPendingOpen();
    async_->loader.cancelPrefetches();
    async_->pendingKind = AsyncState::PendingKind::Primary;
    async_->pendingPairId = pairId;
    const quint64 requestId = async_->loader.requestPrimary(
        url, pairId, currentDecodePolicy(), [this](ImagePairLoader::Result result) {
            handleLoadFinished(std::move(result));
        });
    async_->activeLoadRequestId = requestId;
    errorText_.clear();
    emit stateChanged();
    return static_cast<int>(requestId);
}

int ImageReviewController::requestOpenSecondary(const QUrl& url) {
    if (!hasPrimary()) {
        setError(tr("请先打开一张图片。"));
        return -1;
    }
    const QString label = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (!url.isValid() || label.isEmpty()) {
        setError(tr("图片路径无效。"));
        return -1;
    }
    cancelPendingOpen();
    async_->loader.cancelPrefetches();
    async_->pendingKind = AsyncState::PendingKind::Secondary;
    async_->pendingPairId = committedPairId_;
    const quint64 requestId = async_->loader.requestSecondary(
        url, committedPairId_, currentDecodePolicy(), [this](ImagePairLoader::Result result) {
            handleLoadFinished(std::move(result));
        });
    async_->activeLoadRequestId = requestId;
    errorText_.clear();
    emit stateChanged();
    return static_cast<int>(requestId);
}

int ImageReviewController::requestOpenPair(const QUrl& primary,
                                           const QUrl& secondary,
                                           const int pairId) {
    const QString primaryLabel = primary.isLocalFile() ? primary.toLocalFile() : primary.toString();
    const QString secondaryLabel =
        secondary.isLocalFile() ? secondary.toLocalFile() : secondary.toString();
    if (!primary.isValid() || !secondary.isValid() || primaryLabel.isEmpty() ||
        secondaryLabel.isEmpty()) {
        setError(tr("图片路径无效。"));
        return -1;
    }
    cancelPendingOpen();
    async_->loader.cancelPrefetches();
    async_->pendingKind = AsyncState::PendingKind::Pair;
    async_->pendingPairId = pairId;
    const quint64 requestId = async_->loader.requestPair(
        primary, secondary, pairId, currentDecodePolicy(), [this](ImagePairLoader::Result result) {
            handleLoadFinished(std::move(result));
        });
    async_->activeLoadRequestId = requestId;
    errorText_.clear();
    emit stateChanged();
    return static_cast<int>(requestId);
}

int ImageReviewController::requestReplacePrimary(const QUrl& url) {
    const QString label = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (!url.isValid() || label.isEmpty()) {
        setError(tr("图片路径无效。"));
        return -1;
    }
    if (!hasPrimary()) {
        setError(tr("请先打开一张图片。"));
        return -1;
    }
    cancelPendingOpen();
    async_->loader.cancelPrefetches();
    async_->pendingKind = AsyncState::PendingKind::ReplacePrimary;
    // pairId is not forwarded: a slot replace must not rewrite committedPairId.
    async_->pendingPairId = committedPairId_;
    const quint64 requestId = async_->loader.requestPrimary(
        url, committedPairId_, currentDecodePolicy(), [this](ImagePairLoader::Result result) {
            handleLoadFinished(std::move(result));
        });
    async_->activeLoadRequestId = requestId;
    errorText_.clear();
    emit stateChanged();
    return static_cast<int>(requestId);
}

int ImageReviewController::requestReplaceSecondary(const QUrl& url) {
    if (!hasPrimary()) {
        setError(tr("请先打开一张图片。"));
        return -1;
    }
    const QString label = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (!url.isValid() || label.isEmpty()) {
        setError(tr("图片路径无效。"));
        return -1;
    }
    cancelPendingOpen();
    async_->loader.cancelPrefetches();
    // Same load path as append-B; the ReplaceSecondary commit keeps A and pair identity.
    async_->pendingKind = AsyncState::PendingKind::ReplaceSecondary;
    async_->pendingPairId = committedPairId_;
    const quint64 requestId = async_->loader.requestSecondary(
        url, committedPairId_, currentDecodePolicy(), [this](ImagePairLoader::Result result) {
            handleLoadFinished(std::move(result));
        });
    async_->activeLoadRequestId = requestId;
    errorText_.clear();
    emit stateChanged();
    return static_cast<int>(requestId);
}

bool ImageReviewController::swapSides() {
    if (!hasPair()) {
        if (errorText_.isEmpty()) {
            setError(tr("请打开第二张图片进行对比。"));
        }
        return false;
    }
    cancelPendingOpen();
    cancelDifferenceRequest();
    ++async_->sourceGeneration;
    std::swap(primary_, secondary_);
    std::swap(primaryNative_, secondaryNative_);
    std::swap(primaryPath_, secondaryPath_);
    std::swap(primaryInfo_, secondaryInfo_);
    std::swap(async_->primaryIdentity, async_->secondaryIdentity);
    // committedPairId_ and zoom/pan stay: this is an orientation flip, not a new commit.
    errorText_.clear();
    resetDifferenceState();
    bumpGeneration();
    refreshDifferenceAfterSideChange();
    return true;
}

void ImageReviewController::cancelPendingOpen() {
    if (async_ == nullptr) {
        return;
    }
    if (async_->activeLoadRequestId != 0) {
        async_->loader.cancel(async_->activeLoadRequestId);
        async_->activeLoadRequestId = 0;
        async_->pendingKind = AsyncState::PendingKind::None;
        async_->pendingPairId = -1;
        emit stateChanged();
    }
}

void ImageReviewController::cancelOpenRequest(const int requestId) {
    if (async_ == nullptr || requestId <= 0) {
        return;
    }
    const quint64 unsignedId = static_cast<quint64>(requestId);
    if (async_->activeLoadRequestId == unsignedId) {
        async_->loader.cancel(unsignedId);
        async_->activeLoadRequestId = 0;
        async_->pendingKind = AsyncState::PendingKind::None;
        async_->pendingPairId = -1;
        emit stateChanged();
    } else {
        async_->loader.cancel(unsignedId);
    }
}

void ImageReviewController::prefetchPair(const QUrl& primary, const QUrl& secondary) {
    if (async_ == nullptr || primary.isEmpty() || secondary.isEmpty() || openPending()) {
        return;
    }
    async_->loader.prefetchPair(primary, secondary, currentDecodePolicy());
}

QVariantMap ImageReviewController::asyncStats() const {
    QVariantMap result;
    if (async_ == nullptr) {
        return result;
    }
    const ImagePairLoader::Stats loaderStats = async_->loader.stats();
    result.insert(QStringLiteral("load_cache_bytes"), loaderStats.cacheBytes);
    result.insert(QStringLiteral("load_cache_budget_bytes"), loaderStats.cacheBudgetBytes);
    result.insert(QStringLiteral("load_cache_entries"), loaderStats.cacheEntries);
    result.insert(QStringLiteral("load_cache_hits"), loaderStats.cacheHits);
    result.insert(QStringLiteral("load_cache_misses"), loaderStats.cacheMisses);
    result.insert(QStringLiteral("active_requests"), loaderStats.activeRequests);
    result.insert(QStringLiteral("worker_thread_count"), loaderStats.maxThreadCount);
    result.insert(QStringLiteral("diff_cache_bytes"), async_->diffCache.currentBytes());
    result.insert(QStringLiteral("diff_cache_budget_bytes"), async_->diffCache.maximumBytes());
    result.insert(QStringLiteral("diff_cache_entries"), async_->diffCache.size());
    result.insert(QStringLiteral("diff_cache_hits"), async_->diffCache.hits());
    result.insert(QStringLiteral("diff_cache_misses"), async_->diffCache.misses());
    // Per-pair analysis reuse and whole-working-set accounting. "analysis_runs" counts the full
    // passes over both sources (plus sidecars); "analysis_reuses" counts the mode/gain changes
    // that only re-rendered a variant from the cached field.
    result.insert(QStringLiteral("analysis_runs"), loaderStats.analysisRuns);
    result.insert(QStringLiteral("analysis_reuses"), loaderStats.analysisReuses);
    result.insert(QStringLiteral("render_runs"), loaderStats.renderRuns);
    result.insert(QStringLiteral("working_set_bytes"), loaderStats.workingSet.totalBytes);
    result.insert(QStringLiteral("working_set_display_bytes"), loaderStats.workingSet.displayBytes);
    result.insert(QStringLiteral("working_set_native_bytes"), loaderStats.workingSet.nativeBytes);
    result.insert(QStringLiteral("working_set_analysis_bytes"),
                  loaderStats.workingSet.analysisBytes);
    result.insert(QStringLiteral("working_set_derived_bytes"), loaderStats.workingSet.derivedBytes);
    result.insert(QStringLiteral("working_set_resample_bytes"),
                  loaderStats.workingSet.resampleBytes);
    result.insert(QStringLiteral("working_set_budget_bytes"), loaderStats.workingSetBudgetBytes);
    result.insert(QStringLiteral("diff_gain"), diffGain_);
    result.insert(QStringLiteral("open_pending"), openPending());
    result.insert(QStringLiteral("diff_pending"), diffPending());
    return result;
}

qint64 ImageReviewController::workingSetBudgetBytes() const noexcept {
    return async_ == nullptr ? kImagePairWorkingSetBudgetBytes
                             : async_->loader.workingSetBudgetBytes();
}

void ImageReviewController::setWorkingSetBudgetBytes(const qint64 bytes) {
    if (async_ == nullptr) {
        return;
    }
    async_->loader.setWorkingSetBudgetBytes(bytes);
    emit stateChanged();
}

void ImageReviewController::clearAsyncCaches() {
    if (async_ == nullptr) {
        return;
    }
    async_->loader.clearCache();
    async_->diffCache.clear();
    async_->diffCache.resetStats();
    emit stateChanged();
}

void ImageReviewController::closeAll() {
    if (async_ != nullptr) {
        if (async_->activeLoadRequestId != 0) {
            async_->loader.cancel(async_->activeLoadRequestId);
            async_->activeLoadRequestId = 0;
            async_->pendingKind = AsyncState::PendingKind::None;
            async_->pendingPairId = -1;
        }
        cancelDifferenceRequest();
        // No pair is committed any more, so the analysis field and its source buffers are
        // released instead of being retained for a comparison that no longer exists.
        async_->loader.clearAnalysisCache();
    }
    ++async_->sourceGeneration;
    primary_ = QImage();
    secondary_ = QImage();
    primaryNative_ = QImage();
    secondaryNative_ = QImage();
    diff_ = QImage();
    primaryPath_.clear();
    secondaryPath_.clear();
    primaryInfo_ = StillImageSourceInfo{};
    secondaryInfo_ = StillImageSourceInfo{};
    errorText_.clear();
    compareMode_ = PrimaryOnly;
    viewMode_ = RgbaView;
    committedPairId_ = -1;
    maxAbsDifference_ = 0;
    meanAbsDifference_ = 0.0;
    peakAlphaDifference_ = 0;
    meanAlphaDifference_ = 0.0;
    alphaChangedPixels_ = 0;
    hasDiffResult_ = false;
    diffResampled_ = false;
    alphaDifferenceOnly_ = false;
    diffHasAlpha_ = false;
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    async_->primaryIdentity.clear();
    async_->secondaryIdentity.clear();
    clearCursorPixel();
    resetView();
    bumpGeneration();
}

void ImageReviewController::resetView() {
    zoom_ = 1.0;
    panX_ = 0.5;
    panY_ = 0.5;
    emit viewChanged();
}

void ImageReviewController::zoomBy(const qreal factor,
                                   const qreal anchorNormalizedX,
                                   const qreal anchorNormalizedY) {
    if (!std::isfinite(factor) || factor <= 0.0) {
        return;
    }
    const qreal requested = zoom_ * factor;
    const qreal next = clampZoom(requested);
    // The clamp absorbed the request when the answer differs from what was asked for.
    // That is the moment to say so: the wheel keeps arriving after a limit is reached,
    // and silence reads as a frozen view. (Comparing against the *request* rather than
    // the previous zoom is what makes the first saturated step speak up too - a jump
    // from 1.0 straight to the 64x ceiling is a limit event, not an ordinary step.)
    const bool clamped = !qFuzzyCompare(next, requested);
    if (qFuzzyCompare(next, zoom_)) {
        if (clamped)
            emit zoomLimitReached(next >= kMaxZoom);
        return;
    }
    // Keep the anchor point under the cursor stable while scaling.
    panX_ = anchorNormalizedX - (anchorNormalizedX - panX_) * (zoom_ / next);
    panY_ = anchorNormalizedY - (anchorNormalizedY - panY_) * (zoom_ / next);
    zoom_ = next;
    panX_ = std::clamp(panX_, 0.0, 1.0);
    panY_ = std::clamp(panY_, 0.0, 1.0);
    if (clamped)
        emit zoomLimitReached(next >= kMaxZoom);
    emit viewChanged();
}

void ImageReviewController::zoomToRect(const qreal normalizedX0,
                                       const qreal normalizedY0,
                                       const qreal normalizedX1,
                                       const qreal normalizedY1) {
    if (!std::isfinite(normalizedX0) || !std::isfinite(normalizedY0) ||
        !std::isfinite(normalizedX1) || !std::isfinite(normalizedY1)) {
        return;
    }
    const qreal minX = std::clamp(std::min(normalizedX0, normalizedX1), 0.0, 1.0);
    const qreal maxX = std::clamp(std::max(normalizedX0, normalizedX1), 0.0, 1.0);
    const qreal minY = std::clamp(std::min(normalizedY0, normalizedY1), 0.0, 1.0);
    const qreal maxY = std::clamp(std::max(normalizedY0, normalizedY1), 0.0, 1.0);
    const qreal boxW = maxX - minX;
    const qreal boxH = maxY - minY;
    if (boxW < 0.005 || boxH < 0.005) {
        return;
    }
    const qreal factor = std::min(1.0 / boxW, 1.0 / boxH);
    const qreal next = clampZoom(factor);
    panX_ = std::clamp((minX + maxX) * 0.5, 0.0, 1.0);
    panY_ = std::clamp((minY + maxY) * 0.5, 0.0, 1.0);
    zoom_ = next;
    emit viewChanged();
}

void ImageReviewController::panBy(const qreal deltaNormalizedX, const qreal deltaNormalizedY) {
    if (!std::isfinite(deltaNormalizedX) || !std::isfinite(deltaNormalizedY)) {
        return;
    }
    panX_ = std::clamp(panX_ - deltaNormalizedX / zoom_, 0.0, 1.0);
    panY_ = std::clamp(panY_ - deltaNormalizedY / zoom_, 0.0, 1.0);
    emit viewChanged();
}

void ImageReviewController::setZoom(const qreal value) {
    const qreal next = clampZoom(value);
    if (qFuzzyCompare(next, zoom_)) {
        return;
    }
    zoom_ = next;
    emit viewChanged();
}

void ImageReviewController::restoreObservationPosition(const qreal zoom,
                                                       const qreal panX,
                                                       const qreal panY) {
    const qreal nextZoom = clampZoom(zoom);
    const qreal nextPanX = std::isfinite(panX) ? std::clamp(panX, 0.0, 1.0) : 0.5;
    const qreal nextPanY = std::isfinite(panY) ? std::clamp(panY, 0.0, 1.0) : 0.5;
    if (qFuzzyCompare(nextZoom, zoom_) && qFuzzyCompare(nextPanX, panX_) &&
        qFuzzyCompare(nextPanY, panY_)) {
        return;
    }
    zoom_ = nextZoom;
    panX_ = nextPanX;
    panY_ = nextPanY;
    emit viewChanged();
}

QVariantMap ImageReviewController::samplePixel(const int imageSlot,
                                               const qreal imageX,
                                               const qreal imageY) const {
    const QImage* image = nullptr;
    switch (imageSlot) {
    case PrimarySlot:
    case DisplayPrimarySlot:
        image = &primary_;
        break;
    case SecondarySlot:
    case DisplaySecondarySlot:
        image = &secondary_;
        break;
    case DisplayDiffSlot:
        image = &diff_;
        break;
    default:
        break;
    }
    if (image == nullptr || image->isNull() || !std::isfinite(imageX) || !std::isfinite(imageY)) {
        return {{QStringLiteral("valid"), false}};
    }
    const int x = static_cast<int>(std::floor(imageX));
    const int y = static_cast<int>(std::floor(imageY));
    if (x < 0 || y < 0 || x >= image->width() || y >= image->height()) {
        return {{QStringLiteral("valid"), false}};
    }
    // Captured before the observation view rewrites the pixel: the filter decision must be
    // made on the source alpha, not on a derived view's alpha.
    const int sourceAlpha = qAlpha(image->pixel(x, y));
    // Hover sampling runs on the GUI thread. Derive one observed pixel directly instead
    // of waiting for the image provider to build and lock an entire channel-view image.
    QRgb pixel = image->pixel(x, y);
    if (imageSlot != DisplayDiffSlot && viewMode_ == AlphaGrayView) {
        const int alpha = qAlpha(pixel);
        pixel = qRgb(alpha, alpha, alpha);
    } else if (imageSlot != DisplayDiffSlot && viewMode_ == RgbOpaqueView) {
        pixel = qRgb(qRed(pixel), qGreen(pixel), qBlue(pixel));
    }
    QVariantMap result = pixelMap(x, y, pixel);
    // In the alpha-gray view the pixel brightness IS the source alpha and the buffer is
    // opaque; report the true alpha value/percent from the brightness so the readout shows
    // A=128 → 50.2% instead of the forced opaque 255.
    if (imageSlot != DisplayDiffSlot && viewMode_ == AlphaGrayView) {
        const int grayAlpha = qRed(pixel);
        result[QStringLiteral("a")] = grayAlpha;
        result[QStringLiteral("alphaPercent")] =
            QString::number(static_cast<double>(grayAlpha) / 255.0 * 100.0, 'f', 1);
    }
    // Sampling source label: original pixels for the primary/secondary slots, derived
    // pixels for the diff slot (T2 原图/派生取样来源).
    result.insert(QStringLiteral("source"),
                  imageSlot == DisplayDiffSlot ? QStringLiteral("diff")
                                               : QStringLiteral("original"));
    if (imageSlot != DisplayDiffSlot) {
        // The alpha filter is an observation, so the probe keeps reporting the original
        // RGBA and only names that the current threshold hides it.
        const bool sampleSecondary =
            imageSlot == SecondarySlot || imageSlot == DisplaySecondarySlot;
        result.insert(QStringLiteral("alphaHidden"),
                      alphaHiddenAt(!sampleSecondary, x, y, sourceAlpha));
    }
    // The channel view may alter what the RGB values mean; name it so the readout is
    // never mistaken for plain RGBA.
    if (imageSlot != DisplayDiffSlot && viewMode_ == AlphaGrayView) {
        result.insert(QStringLiteral("channelView"), QStringLiteral("alphaGray"));
    } else if (imageSlot != DisplayDiffSlot && viewMode_ == RgbOpaqueView) {
        result.insert(QStringLiteral("channelView"), QStringLiteral("rgbOpaque"));
    }
    // High-bit-depth sidecar (I-02): when sampling a raw side in plain RGBA view, report the
    // original-depth code values alongside the 8-bit display values so a 16-bit source never
    // reads back as "already quantized" numbers.
    if (imageSlot != DisplayDiffSlot && viewMode_ == RgbaView) {
        const bool sampleSecondary =
            imageSlot == SecondarySlot || imageSlot == DisplaySecondarySlot;
        const QImage& native = sampleSecondary ? secondaryNative_ : primaryNative_;
        const StillImageSourceInfo& sideInfo = sampleSecondary ? secondaryInfo_ : primaryInfo_;
        if (!native.isNull() && x < native.width() && y < native.height()) {
            // QImage::pixel() would truncate 64-bit formats; go through the color API.
            const QRgba64 sample = native.pixelColor(x, y).rgba64();
            result.insert(QStringLiteral("nativeBitDepth"), sideInfo.bitDepth);
            result.insert(QStringLiteral("r16"), static_cast<int>(sample.red()));
            result.insert(QStringLiteral("g16"), static_cast<int>(sample.green()));
            result.insert(QStringLiteral("b16"), static_cast<int>(sample.blue()));
            result.insert(QStringLiteral("a16"), static_cast<int>(sample.alpha()));
        }
    }
    return result;
}

QVariantMap ImageReviewController::samplePixelOriginal(const int imageSlot,
                                                       const qreal imageX,
                                                       const qreal imageY) const {
    // Pair readouts (A/B and Δ) must name the committed decode buffers, never the derived
    // channel view and never the difference image, so the observation mode cannot repaint
    // the numbers a comparison is judged by.
    const QImage* image = nullptr;
    switch (imageSlot) {
    case PrimarySlot:
    case DisplayPrimarySlot:
        image = &primary_;
        break;
    case SecondarySlot:
    case DisplaySecondarySlot:
        image = &secondary_;
        break;
    default:
        break;
    }
    if (image == nullptr || image->isNull() || !std::isfinite(imageX) || !std::isfinite(imageY)) {
        return {{QStringLiteral("valid"), false}};
    }
    const int x = static_cast<int>(std::floor(imageX));
    const int y = static_cast<int>(std::floor(imageY));
    if (x < 0 || y < 0 || x >= image->width() || y >= image->height()) {
        return {{QStringLiteral("valid"), false}};
    }
    const bool sampleSecondary = imageSlot == SecondarySlot || imageSlot == DisplaySecondarySlot;
    QVariantMap result = pixelMap(x, y, image->pixel(x, y));
    result.insert(QStringLiteral("source"), QStringLiteral("original"));
    const QImage& native = sampleSecondary ? secondaryNative_ : primaryNative_;
    const StillImageSourceInfo& sideInfo = sampleSecondary ? secondaryInfo_ : primaryInfo_;
    if (!native.isNull() && x < native.width() && y < native.height()) {
        const QRgba64 sample = native.pixelColor(x, y).rgba64();
        result.insert(QStringLiteral("nativeBitDepth"), sideInfo.bitDepth);
        result.insert(QStringLiteral("r16"), static_cast<int>(sample.red()));
        result.insert(QStringLiteral("g16"), static_cast<int>(sample.green()));
        result.insert(QStringLiteral("b16"), static_cast<int>(sample.blue()));
        result.insert(QStringLiteral("a16"), static_cast<int>(sample.alpha()));
    }
    return result;
}

void ImageReviewController::updateCursorPixel(const int imageSlot,
                                              const qreal imageX,
                                              const qreal imageY) {
    const QVariantMap next = samplePixel(imageSlot, imageX, imageY);
    if (next == cursorPixel_) {
        return;
    }
    cursorPixel_ = next;
    emit cursorPixelChanged();
}

void ImageReviewController::clearCursorPixel() {
    if (cursorPixel_.isEmpty()) {
        return;
    }
    cursorPixel_ = QVariantMap{};
    emit cursorPixelChanged();
}

// ---- Single-side close ------------------------------------------------------------------

bool ImageReviewController::closeSecondary() {
    if (!hasSecondary()) {
        return false;
    }
    // Any in-flight load for this side is cancelled first: the terminal it eventually
    // delivers is rejected by the request-id check, so a late B can never land in a slot
    // the user just closed.
    cancelPendingOpen();
    cancelDifferenceRequest();
    ++async_->sourceGeneration;
    secondary_ = QImage();
    secondaryNative_ = QImage();
    secondaryPath_.clear();
    secondaryInfo_ = StillImageSourceInfo{};
    async_->secondaryIdentity.clear();
    // No pair is committed any more, so the analysis field and its source buffers are
    // released instead of being retained for a comparison that no longer exists.
    async_->loader.clearAnalysisCache();
    resetDifferenceState();
    // A single image cannot carry a pair-only mode: difference, wipe and fade all become
    // meaningless, so the workspace falls back to the plain single view.
    compareMode_ = PrimaryOnly;
    committedPairId_ = -1;
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    viewCacheFilterEnabled_ = false;
    viewCacheThreshold_ = -1;
    clearFrozenProbeSample();
    clearCursorPixel();
    errorText_.clear();
    // Zoom and pan are deliberately kept: the surviving image is already decoded and in
    // memory, and the user's observation position is worth more than a reset.
    bumpGeneration();
    return true;
}

bool ImageReviewController::closePrimary() {
    if (!hasPrimary()) {
        return false;
    }
    if (!hasSecondary()) {
        // The last image: the honest empty state, reached through the same teardown the
        // session close uses. This is not a single-side close standing in for closeAll -
        // there is no other side to keep.
        closeAll();
        return true;
    }
    cancelPendingOpen();
    cancelDifferenceRequest();
    ++async_->sourceGeneration;
    // Promote B into the internal primary slot. The buffers, the labels, the provenance
    // and the frozen identities all travel together, so the surviving file keeps its own
    // identity, content and source information instead of being relabelled as A.
    primary_ = std::move(secondary_);
    primaryNative_ = std::move(secondaryNative_);
    primaryPath_ = std::move(secondaryPath_);
    primaryInfo_ = std::move(secondaryInfo_);
    async_->primaryIdentity = std::move(async_->secondaryIdentity);
    async_->secondaryIdentity.clear();
    secondary_ = QImage();
    secondaryNative_ = QImage();
    secondaryInfo_ = StillImageSourceInfo{};
    async_->loader.clearAnalysisCache();
    resetDifferenceState();
    compareMode_ = PrimaryOnly;
    committedPairId_ = -1;
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    viewCacheFilterEnabled_ = false;
    viewCacheThreshold_ = -1;
    clearFrozenProbeSample();
    clearCursorPixel();
    errorText_.clear();
    bumpGeneration();
    return true;
}

// ---- Numeric readout format -------------------------------------------------------------

int ImageReviewController::numericFormat() const noexcept {
    return numericFormat_;
}

void ImageReviewController::setNumericFormat(const int format) {
    const int next = format == NormalizedFloat ? NormalizedFloat : IntegerCodeValues;
    if (numericFormat_ == next) {
        return;
    }
    numericFormat_ = next;
    // Presentation only: no buffer, no sampling value, no difference field and no
    // statistic is touched, so the generation deliberately does not move.
    emit stateChanged();
}

QString ImageReviewController::channelText(const int channel8) const {
    if (numericFormat_ == NormalizedFloat) {
        // 8-bit display buffer: the normalized value is channel / 255.
        return fixedNormalized(static_cast<qreal>(channel8) / 255.0);
    }
    return QString::number(channel8);
}

QString ImageReviewController::channelText16(const int channel16) const {
    if (numericFormat_ == NormalizedFloat) {
        // Converted 16-bit sidecar: channel16 / 65535, never quantized to 8 bits first.
        return fixedNormalized(static_cast<qreal>(channel16) / 65535.0);
    }
    return QString::number(channel16);
}

QString ImageReviewController::deltaText(const int low8, const int high8) const {
    if (numericFormat_ == NormalizedFloat) {
        return signedNormalized((static_cast<qreal>(high8) - static_cast<qreal>(low8)) / 255.0);
    }
    const int difference = high8 - low8;
    return difference >= 0 ? QString(QChar('+')) + QString::number(difference)
                           : QString::number(difference);
}

QString ImageReviewController::deltaText16(const int low16, const int high16) const {
    if (numericFormat_ == NormalizedFloat) {
        return signedNormalized((static_cast<qreal>(high16) - static_cast<qreal>(low16)) / 65535.0);
    }
    const int difference = high16 - low16;
    return difference >= 0 ? QString(QChar('+')) + QString::number(difference)
                           : QString::number(difference);
}

QString ImageReviewController::hexText(const int r, const int g, const int b, const int a) {
    // Always #RRGGBBAA: the alpha byte is never dropped, and the order is never ARGB.
    // Hex stays a hexadecimal expression of the code values, so the numeric-format switch
    // does not change what it means.
    return QStringLiteral("#%1%2%3%4")
        .arg(channel8(r), 2, 16, QChar('0'))
        .arg(channel8(g), 2, 16, QChar('0'))
        .arg(channel8(b), 2, 16, QChar('0'))
        .arg(channel8(a), 2, 16, QChar('0'))
        .toUpper();
}

QString ImageReviewController::rgbText(const int r, const int g, const int b) const {
    if (numericFormat_ == NormalizedFloat) {
        return QStringLiteral("rgb(%1, %2, %3)")
            .arg(fixedNormalized(static_cast<qreal>(r) / 255.0))
            .arg(fixedNormalized(static_cast<qreal>(g) / 255.0))
            .arg(fixedNormalized(static_cast<qreal>(b) / 255.0));
    }
    return QStringLiteral("rgb(%1, %2, %3)").arg(r).arg(g).arg(b);
}

QString ImageReviewController::rgbaText(const int r, const int g, const int b, const int a) const {
    if (numericFormat_ == NormalizedFloat) {
        return QStringLiteral("rgba(%1, %2, %3, %4)")
            .arg(fixedNormalized(static_cast<qreal>(r) / 255.0))
            .arg(fixedNormalized(static_cast<qreal>(g) / 255.0))
            .arg(fixedNormalized(static_cast<qreal>(b) / 255.0))
            .arg(fixedNormalized(static_cast<qreal>(a) / 255.0));
    }
    // The alpha component is on the 0..255 code-value scale, stated by the label next to
    // the button so it can never be read as a 0..1 fraction.
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(r).arg(g).arg(b).arg(a);
}

// ---- Alpha threshold observation filter -------------------------------------------------

bool ImageReviewController::alphaFilterEnabled() const noexcept {
    return alphaFilterEnabled_;
}

void ImageReviewController::setAlphaFilterEnabled(const bool enabled) {
    if (alphaFilterEnabled_ == enabled) {
        return;
    }
    alphaFilterEnabled_ = enabled;
    // The derived views depend on the filter, so their cache has to be dropped.
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    viewCacheFilterEnabled_ = false;
    viewCacheThreshold_ = -1;
    // The frozen sample's "hidden by the current threshold" hint is recomputed on read,
    // so the probe readout has to be re-evaluated as well.
    emit frozenProbeSampleChanged();
    emit stateChanged();
}

int ImageReviewController::alphaThreshold() const noexcept {
    return alphaThreshold_;
}

void ImageReviewController::setAlphaThreshold(const int threshold) {
    const int next = std::clamp(threshold, 0, kMaxAlphaThreshold);
    if (alphaThreshold_ == next) {
        return;
    }
    alphaThreshold_ = next;
    primaryViewCache_ = QImage();
    secondaryViewCache_ = QImage();
    viewCacheGeneration_ = -1;
    viewCacheMode_ = -1;
    viewCacheFilterEnabled_ = false;
    viewCacheThreshold_ = -1;
    // The frozen sample's hidden-by-threshold hint is recomputed on read, so the probe
    // readout follows the live threshold instead of the one that was set when the sample
    // was captured.
    emit frozenProbeSampleChanged();
    emit stateChanged();
}

bool ImageReviewController::alphaFilterActive() const noexcept {
    return alphaFilterEnabled_ && viewMode_ == RgbOpaqueView;
}

bool ImageReviewController::alphaPassesFilter(const bool primarySide,
                                              const int alpha8,
                                              const quint16 alpha16) const {
    if (!alphaFilterEnabled_) {
        return true;
    }
    const QImage& native = primarySide ? primaryNative_ : secondaryNative_;
    if (!native.isNull()) {
        // High depth: compare the un-quantized sidecar alpha. T corresponds to T/255 in
        // normalized terms, so the 16-bit bound is T * 65535 / 255. The cross-multiplied
        // integer form keeps the boundary exact and testable (A=26, T=25 passes;
        // A=25, T=25 does not).
        return static_cast<qint64>(alpha16) * 255LL >
               static_cast<qint64>(alphaThreshold_) * 65535LL;
    }
    // 8-bit display buffer: strict greater-than on its own code value.
    return static_cast<qint64>(alpha8) > static_cast<qint64>(alphaThreshold_);
}

bool ImageReviewController::alphaHiddenAt(const bool primarySide,
                                          const int x,
                                          const int y,
                                          const int alpha8) const {
    if (!alphaFilterEnabled_) {
        return false;
    }
    const QImage& native = primarySide ? primaryNative_ : secondaryNative_;
    if (!native.isNull() && x < native.width() && y < native.height()) {
        // Read the sidecar's own alpha at this pixel instead of the 8-bit display value:
        // a high-depth source must not be quantized before the comparison. QColor::alpha()
        // is an 8-bit accessor, so the 64-bit form has to be used explicitly.
        const quint16 alpha16 = native.pixelColor(x, y).rgba64().alpha();
        return !alphaPassesFilter(primarySide, alpha8, alpha16);
    }
    return !alphaPassesFilter(primarySide, alpha8, 0U);
}

// ---- Frozen probe sample ----------------------------------------------------------------

QVariantMap ImageReviewController::frozenProbeSample() const {
    if (frozenProbe_.isEmpty() || frozenProbe_.value(QStringLiteral("valid")).toBool() != true) {
        return {};
    }
    // The "hidden by the current threshold" hint is recomputed on every read rather than
    // frozen at capture time: the threshold is live view state, so a sample captured
    // before the filter was enabled (or before the slider moved) must still name the
    // state the user is looking at now. The values themselves never change.
    QVariantMap next = frozenProbe_;
    const bool primarySide =
        next.value(QStringLiteral("slot")).toInt() == SecondarySlot ||
                next.value(QStringLiteral("slot")).toInt() == DisplaySecondarySlot
            ? false
            : true;
    next.insert(QStringLiteral("alphaHidden"),
                alphaHiddenAt(primarySide,
                              next.value(QStringLiteral("x")).toInt(),
                              next.value(QStringLiteral("y")).toInt(),
                              next.value(QStringLiteral("a")).toInt()));
    return next;
}

bool ImageReviewController::captureProbeSample(const int imageSlot,
                                               const qreal imageX,
                                               const qreal imageY) {
    if (!std::isfinite(imageX) || !std::isfinite(imageY)) {
        return false;
    }
    const QVariantMap sample = samplePixelOriginal(imageSlot, imageX, imageY);
    if (sample.value(QStringLiteral("valid")).toBool() != true) {
        // No valid sample at this position: the previously frozen one stays, because it
        // still names a real pixel of the current generation. It is only dropped when the
        // material itself changes (see clearFrozenProbeSample callers).
        return false;
    }
    QVariantMap next = sample;
    next.insert(QStringLiteral("slot"), imageSlot);
    next.insert(QStringLiteral("side"),
                imageSlot == SecondarySlot || imageSlot == DisplaySecondarySlot
                    ? QStringLiteral("B")
                    : QStringLiteral("A"));
    next.insert(QStringLiteral("generation"), contentGeneration_);
    const bool primarySide = !(imageSlot == SecondarySlot || imageSlot == DisplaySecondarySlot);
    const int alpha8 = sample.value(QStringLiteral("a")).toInt();
    const auto alpha16 = static_cast<quint16>(sample.value(QStringLiteral("a16")).toUInt());
    next.insert(QStringLiteral("alphaHidden"), !alphaPassesFilter(primarySide, alpha8, alpha16));
    if (next == frozenProbe_) {
        return true;
    }
    frozenProbe_ = next;
    emit frozenProbeSampleChanged();
    return true;
}

void ImageReviewController::clearFrozenProbeSample() {
    if (frozenProbe_.isEmpty()) {
        return;
    }
    frozenProbe_ = QVariantMap{};
    emit frozenProbeSampleChanged();
}

QString ImageReviewController::probeColorText(const int format) const {
    if (frozenProbe_.isEmpty() || frozenProbe_.value(QStringLiteral("valid")).toBool() != true) {
        return {};
    }
    const int r = frozenProbe_.value(QStringLiteral("r")).toInt();
    const int g = frozenProbe_.value(QStringLiteral("g")).toInt();
    const int b = frozenProbe_.value(QStringLiteral("b")).toInt();
    const int a = frozenProbe_.value(QStringLiteral("a")).toInt();
    switch (format) {
    case ProbeRgba:
        return rgbaText(r, g, b, a);
    case ProbeHex:
        return hexText(r, g, b, a);
    case ProbeRgb:
    default:
        return rgbText(r, g, b);
    }
}

QString ImageReviewController::imageUrl(const int imageSlot) const {
    // A display filter changes the provider result without changing the decoded material
    // generation (and without invalidating its probe). Give Qt's image cache a distinct URL.
    QString url = QStringLiteral("image://vcs-review/%1/%2/%3/%4/%5/%6")
                      .arg(imageSlot)
                      .arg(contentGeneration_)
                      .arg(viewMode_)
                      .arg(alphaFilterEnabled_ ? 1 : 0)
                      .arg(alphaThreshold_)
                      .arg(colorDisplayEnabled_ ? 1 : 0);
    if (!imageToken_.isEmpty()) {
        // Two tasks can legitimately share slot and generation values; the token keeps their
        // cached textures apart while the provider resolves the same token back to the task.
        url += QStringLiteral("?w=") + imageToken_;
    }
    return url;
}

void ImageReviewController::setImageToken(const QString& token) {
    imageToken_ = token.trimmed();
}

QString ImageReviewController::imageToken() const noexcept {
    return imageToken_;
}

QImage ImageReviewController::imageForSlot(const int imageSlot) const {
    return displayImage(imageSlot);
}

QImage ImageReviewController::rawImageForSlot(const int imageSlot) const {
    switch (imageSlot) {
    case PrimarySlot:
    case DisplayPrimarySlot:
        return primary_;
    case SecondarySlot:
    case DisplaySecondarySlot:
        return secondary_;
    case DisplayDiffSlot:
        return diff_;
    default:
        return {};
    }
}

void ImageReviewController::setError(QString text) {
    errorText_ = std::move(text);
    emit stateChanged();
}

void ImageReviewController::bumpGeneration() {
    ++contentGeneration_;
    // A new generation replaces the pixels the frozen sample named, so the copy button can
    // never offer a value from a buffer that no longer exists.
    clearFrozenProbeSample();
    emit stateChanged();
}

ImagePairLoader::DecodePolicy ImageReviewController::currentDecodePolicy() const {
    ImagePairLoader::DecodePolicy policy;
    policy.revision = g_loaderRevision.load();
    const std::lock_guard lock{g_loaderMutex};
    policy.loader = g_stillImageLoader;
    policy.probe = g_stillImageProbe;
    policy.colorProbe = g_stillImageColorProbe;
    return policy;
}

void ImageReviewController::handleLoadFinished(ImagePairLoader::Result result) {
    if (async_ == nullptr || result.requestId != async_->activeLoadRequestId) {
        return; // Stale N after N+1/N+2 or explicit cancellation.
    }
    const AsyncState::PendingKind kind = async_->pendingKind;
    async_->activeLoadRequestId = 0;
    async_->pendingKind = AsyncState::PendingKind::None;
    async_->pendingPairId = -1;
    const int requestId = static_cast<int>(result.requestId);
    const int pairId = result.pairId;

    if (!result.succeeded()) {
        QString detail = result.error;
        if (result.failedSide == 0) {
            detail = tr("无法打开 A：%1").arg(result.error);
        } else if (result.failedSide == 1) {
            detail = tr("无法打开 B：%1").arg(result.error);
        }
        setError(std::move(detail));
        emit openFinished(requestId, pairId, false, errorText_);
        return;
    }

    // Failed candidates leave the committed pair and its pending difference intact.
    cancelDifferenceRequest();
    ++async_->sourceGeneration;
    errorText_.clear();
    switch (kind) {
    case AsyncState::PendingKind::Primary:
        primaryNative_ = std::move(result.primaryNative);
        commitLoadedPrimary(std::move(result.primary),
                            std::move(result.primaryLabel),
                            std::move(result.primaryIdentity),
                            std::move(result.primaryInfo));
        break;
    case AsyncState::PendingKind::Secondary:
        secondaryNative_ = std::move(result.secondaryNative);
        commitLoadedSecondary(std::move(result.secondary),
                              std::move(result.secondaryLabel),
                              std::move(result.secondaryIdentity),
                              std::move(result.secondaryInfo));
        break;
    case AsyncState::PendingKind::Pair:
        commitLoadedPair(std::move(result));
        break;
    case AsyncState::PendingKind::ReplacePrimary:
        primaryNative_ = std::move(result.primaryNative);
        commitReplacePrimary(std::move(result.primary),
                             std::move(result.primaryLabel),
                             std::move(result.primaryIdentity),
                             std::move(result.primaryInfo));
        break;
    case AsyncState::PendingKind::ReplaceSecondary:
        secondaryNative_ = std::move(result.secondaryNative);
        commitReplaceSecondary(std::move(result.secondary),
                               std::move(result.secondaryLabel),
                               std::move(result.secondaryIdentity),
                               std::move(result.secondaryInfo));
        break;
    case AsyncState::PendingKind::None:
        break;
    }
    emit openFinished(requestId, pairId, true, QString{});
}

void ImageReviewController::handleDifferenceFinished(
    const ImagePairLoader::DifferenceResult& result,
    const quint64 sourceGeneration,
    const QString& cacheKey) {
    if (async_ == nullptr || result.requestId != async_->activeDifferenceRequestId ||
        sourceGeneration != async_->sourceGeneration || cacheKey != differenceCacheKey()) {
        return;
    }
    async_->activeDifferenceRequestId = 0;
    async_->differencePending = false;
    if (!result.succeeded()) {
        resetDifferenceState();
        setError(result.error);
        return;
    }
    DifferenceEntry entry;
    entry.result = result;
    async_->diffCache.put(cacheKey, std::move(entry));
    applyDifferenceResult(result);
    errorText_.clear();
    bumpGeneration();
}

int ImageReviewController::retainedCompareModeFor(const bool hadPrimary,
                                                  const QSize& previousPrimarySize,
                                                  const QSize& newPrimarySize,
                                                  const QSize& newSecondarySize,
                                                  QString* explanation) const {
    if (!hadPrimary) {
        return SideBySide; // First pair: the established behaviour opens side by side.
    }
    if (previousPrimarySize == newPrimarySize) {
        return compareMode_; // Same geometry: every mode stays meaningful.
    }
    if (isDifferenceMode(compareMode_) && !resampleAllowed_) {
        if (explanation != nullptr) {
            *explanation = tr("新配对尺寸不同（%1×%2 与 "
                              "%3×%4），已切换回并排查看；逐像素差异需要相同尺寸或启用重采样。")
                               .arg(newPrimarySize.width())
                               .arg(newPrimarySize.height())
                               .arg(newSecondarySize.width())
                               .arg(newSecondarySize.height());
        }
        return SideBySide;
    }
    return compareMode_;
}

bool ImageReviewController::retainsObservationPosition(const bool hadPrimary) const noexcept {
    // Zoom/pan are normalized observation state, so they stay meaningful across pair
    // switches; only the very first pair (or an explicit reset) starts at the default.
    return hadPrimary;
}

void ImageReviewController::commitLoadedPrimary(QImage image,
                                                QString label,
                                                QString identity,
                                                StillImageSourceInfo info) {
    // Folder paging and opening the next picture are the same observation walk as switching
    // pairs: a reviewer zoomed into a defect expects the region under the pointer to stay put.
    // The pair commit already honours retainsObservationPosition(); this path reset on every
    // load, so the position was lost exactly where it is most useful.
    const bool hadPrimary = !primary_.isNull();
    primary_ = std::move(image);
    primaryPath_ = std::move(label);
    secondary_ = QImage();
    secondaryPath_.clear();
    secondaryNative_ = QImage();
    primaryInfo_ = std::move(info);
    if (primaryInfo_.sourceFormat.isEmpty()) {
        primaryInfo_.hasAlpha = primary_.hasAlphaChannel();
        primaryInfo_.channels = 4;
    }
    secondaryInfo_ = StillImageSourceInfo{};
    async_->primaryIdentity =
        identity.isEmpty() ? imageContentIdentity(primary_) : std::move(identity);
    async_->secondaryIdentity.clear();
    committedPairId_ = -1;
    compareMode_ = PrimaryOnly;
    resetDifferenceState();
    if (!retainsObservationPosition(hadPrimary)) {
        resetView();
    }
    bumpGeneration();
}

void ImageReviewController::commitLoadedSecondary(QImage image,
                                                  QString label,
                                                  QString identity,
                                                  StillImageSourceInfo info) {
    secondary_ = std::move(image);
    secondaryPath_ = std::move(label);
    secondaryInfo_ = std::move(info);
    if (secondaryInfo_.sourceFormat.isEmpty()) {
        secondaryInfo_.hasAlpha = secondary_.hasAlphaChannel();
        secondaryInfo_.channels = 4;
    }
    async_->secondaryIdentity =
        identity.isEmpty() ? imageContentIdentity(secondary_) : std::move(identity);
    resetDifferenceState();
    if (compareMode_ == PrimaryOnly && hasPair()) {
        compareMode_ = SideBySide;
    }
    bumpGeneration();
    refreshDifferenceAfterSideChange();
}

void ImageReviewController::commitReplacePrimary(QImage image,
                                                 QString label,
                                                 QString identity,
                                                 StillImageSourceInfo info) {
    primary_ = std::move(image);
    primaryPath_ = std::move(label);
    primaryInfo_ = std::move(info);
    if (primaryInfo_.sourceFormat.isEmpty()) {
        primaryInfo_.hasAlpha = primary_.hasAlphaChannel();
        primaryInfo_.channels = 4;
    }
    async_->primaryIdentity =
        identity.isEmpty() ? imageContentIdentity(primary_) : std::move(identity);
    // committedPairId_ is intentionally unchanged: a slot replace is not a new pair commit.
    // Observation position (zoom/pan/mode) is retained unless the new side makes a
    // non-resampled pixel diff impossible.
    if (isDifferenceMode(compareMode_) && !resampleAllowed_ &&
        primary_.size() != secondary_.size()) {
        errorText_ = tr("A 与 B 尺寸不同（%1×%2 与 %3×%4），已切换回并排查看；"
                        "逐像素差异需要相同尺寸或启用重采样。")
                         .arg(primary_.width())
                         .arg(primary_.height())
                         .arg(secondary_.width())
                         .arg(secondary_.height());
        compareMode_ = SideBySide;
    } else {
        errorText_.clear();
    }
    resetDifferenceState();
    bumpGeneration();
    refreshDifferenceAfterSideChange();
}

void ImageReviewController::commitReplaceSecondary(QImage image,
                                                   QString label,
                                                   QString identity,
                                                   StillImageSourceInfo info) {
    secondary_ = std::move(image);
    secondaryPath_ = std::move(label);
    secondaryInfo_ = std::move(info);
    if (secondaryInfo_.sourceFormat.isEmpty()) {
        secondaryInfo_.hasAlpha = secondary_.hasAlphaChannel();
        secondaryInfo_.channels = 4;
    }
    async_->secondaryIdentity =
        identity.isEmpty() ? imageContentIdentity(secondary_) : std::move(identity);
    // committedPairId_ is intentionally unchanged: a slot replace is not a new pair commit.
    if (compareMode_ == PrimaryOnly && hasPair()) {
        compareMode_ = SideBySide;
    }
    if (isDifferenceMode(compareMode_) && !resampleAllowed_ &&
        primary_.size() != secondary_.size()) {
        errorText_ = tr("A 与 B 尺寸不同（%1×%2 与 %3×%4），已切换回并排查看；"
                        "逐像素差异需要相同尺寸或启用重采样。")
                         .arg(primary_.width())
                         .arg(primary_.height())
                         .arg(secondary_.width())
                         .arg(secondary_.height());
        compareMode_ = SideBySide;
    } else {
        errorText_.clear();
    }
    resetDifferenceState();
    bumpGeneration();
    refreshDifferenceAfterSideChange();
}

void ImageReviewController::refreshDifferenceAfterSideChange() {
    if (isDifferenceMode(compareMode_) && hasPair()) {
        requestDifferenceForCurrentMode();
        return;
    }
    if (isDifferenceMode(compareMode_)) {
        cancelDifferenceRequest();
        resetDifferenceState();
        emit stateChanged();
    }
}

void ImageReviewController::commitLoadedPair(ImagePairLoader::Result result) {
    const bool hadPrimary = hasPrimary();
    const QSize previousPrimarySize = primary_.size();
    primary_ = std::move(result.primary);
    secondary_ = std::move(result.secondary);
    primaryNative_ = std::move(result.primaryNative);
    secondaryNative_ = std::move(result.secondaryNative);
    primaryPath_ = std::move(result.primaryLabel);
    secondaryPath_ = std::move(result.secondaryLabel);
    primaryInfo_ = result.primaryInfo;
    secondaryInfo_ = result.secondaryInfo;
    if (primaryInfo_.sourceFormat.isEmpty()) {
        primaryInfo_.hasAlpha = primary_.hasAlphaChannel();
        primaryInfo_.channels = 4;
    }
    if (secondaryInfo_.sourceFormat.isEmpty()) {
        secondaryInfo_.hasAlpha = secondary_.hasAlphaChannel();
        secondaryInfo_.channels = 4;
    }
    async_->primaryIdentity = result.primaryIdentity.isEmpty() ? imageContentIdentity(primary_)
                                                               : std::move(result.primaryIdentity);
    async_->secondaryIdentity = result.secondaryIdentity.isEmpty()
                                    ? imageContentIdentity(secondary_)
                                    : std::move(result.secondaryIdentity);
    committedPairId_ = result.pairId;
    QString modeExplanation;
    compareMode_ = retainedCompareModeFor(
        hadPrimary, previousPrimarySize, primary_.size(), secondary_.size(), &modeExplanation);
    if (!modeExplanation.isEmpty()) {
        errorText_ = modeExplanation;
    }
    resetDifferenceState();
    if (!retainsObservationPosition(hadPrimary)) {
        resetView();
    }
    bumpGeneration();
    if (isDifferenceMode(compareMode_)) {
        // A retained diff mode stays live: the new pair's difference is computed on
        // demand in the background (T4/T6).
        requestDifferenceForCurrentMode();
    }
}

void ImageReviewController::cancelDifferenceRequest() {
    if (async_ == nullptr) {
        return;
    }
    if (async_->activeDifferenceRequestId != 0) {
        async_->loader.cancel(async_->activeDifferenceRequestId);
        async_->activeDifferenceRequestId = 0;
    }
    async_->differencePending = false;
}

void ImageReviewController::resetDifferenceState() {
    diff_ = QImage();
    maxAbsDifference_ = 0;
    meanAbsDifference_ = 0.0;
    peakAlphaDifference_ = 0;
    meanAlphaDifference_ = 0.0;
    alphaChangedPixels_ = 0;
    hasDiffResult_ = false;
    diffResampled_ = false;
    alphaDifferenceOnly_ = false;
    diffHasAlpha_ = false;
    nativeStatsAvailable_ = false;
    nativeMaxAbsDifference_ = 0;
    nativeMeanAbsDifference_ = 0.0;
    nativePeakAlphaDifference_ = 0;
    nativeChangedPixels_ = 0;
    nativeBeyondDisplayPixels_ = 0;
}

QString ImageReviewController::differenceCacheKey() const {
    const QString primaryIdentity = async_ != nullptr && !async_->primaryIdentity.isEmpty()
                                        ? async_->primaryIdentity
                                        : imageContentIdentity(primary_);
    const QString secondaryIdentity = async_ != nullptr && !async_->secondaryIdentity.isEmpty()
                                          ? async_->secondaryIdentity
                                          : imageContentIdentity(secondary_);
    const bool sizesDiffer = primary_.size() != secondary_.size();
    // The gain is part of the key because the rendered image depends on it, but it only ever
    // changes the display variant: the cached pair analysis is keyed independently inside the
    // loader. Including the sidecar identities keeps a same-buffer pair separate from a
    // re-decoded one.
    return QStringLiteral("diff-v2|%1|%2|mode:%3|gain:%4|resample:%5|target:%6x%7|sizesDiffer:%8")
        .arg(primaryIdentity,
             secondaryIdentity,
             QString::number(compareMode_),
             QString::number(diffGain_),
             resampleAllowed_ ? QStringLiteral("on") : QStringLiteral("off"))
        .arg(primary_.width())
        .arg(primary_.height())
        .arg(sizesDiffer ? 1 : 0);
}

void ImageReviewController::requestDifferenceForCurrentMode() {
    if (async_ == nullptr) {
        return;
    }
    if (!hasPair() || !isDifferenceMode(compareMode_)) {
        cancelDifferenceRequest();
        resetDifferenceState();
        emit stateChanged();
        return;
    }
    if (primary_.size() != secondary_.size() && !resampleAllowed_) {
        cancelDifferenceRequest();
        resetDifferenceState();
        setError(tr("A 与 B 尺寸不同（%1×%2 与 %3×%4），未启用重采样时不计算逐像素差异。")
                     .arg(primary_.width())
                     .arg(primary_.height())
                     .arg(secondary_.width())
                     .arg(secondary_.height()));
        return;
    }

    DifferenceEntry cached;
    if (async_->diffCache.get(differenceCacheKey(), &cached) && cached.result.succeeded()) {
        cancelDifferenceRequest();
        applyDifferenceResult(cached.result);
        errorText_.clear();
        bumpGeneration();
        return;
    }

    cancelDifferenceRequest();
    resetDifferenceState();
    async_->differencePending = true;
    const quint64 sourceGeneration = async_->sourceGeneration;
    const QString cacheKey = differenceCacheKey();
    ImagePairLoader::DifferenceOptions options;
    options.compareMode = compareMode_;
    options.resample = resampleAllowed_;
    options.gain = diffGain_;
    async_->activeDifferenceRequestId = async_->loader.requestDifference(
        primary_,
        secondary_,
        primaryNative_,
        secondaryNative_,
        options,
        [this, sourceGeneration, cacheKey](const ImagePairLoader::DifferenceResult& result) {
            handleDifferenceFinished(result, sourceGeneration, cacheKey);
        });
    emit stateChanged();
}

void ImageReviewController::applyDifferenceResult(const ImagePairLoader::DifferenceResult& result) {
    diff_ = result.image;
    maxAbsDifference_ = result.maxAbsDifference;
    meanAbsDifference_ = result.meanAbsDifference;
    peakAlphaDifference_ = result.peakAlphaDifference;
    meanAlphaDifference_ = result.meanAlphaDifference;
    alphaChangedPixels_ = result.alphaChangedPixels;
    hasDiffResult_ = !diff_.isNull();
    diffResampled_ = result.resampled;
    alphaDifferenceOnly_ = result.alphaDifferenceOnly;
    diffHasAlpha_ = result.hasAlpha;
    nativeStatsAvailable_ = result.nativeAvailable;
    nativeMaxAbsDifference_ = result.nativeMaxAbsDifference;
    nativeMeanAbsDifference_ = result.nativeMeanAbsDifference;
    nativePeakAlphaDifference_ = result.nativePeakAlphaDifference;
    nativeChangedPixels_ = result.nativeChangedPixels;
    nativeBeyondDisplayPixels_ = result.nativeBeyondDisplayPixels;
}

QImage ImageReviewController::displayColorImage(const QImage& source,
                                                const StillImageSourceInfo& info) const {
    // COLOR4: only the presentation derivative is converted. Analysis buffers, statistics and
    // probe samples keep reading primary_/secondary_ as delivered by the decoder. An
    // unsupported or corrupt profile must fall back even if a stale colour space were attached.
    if (!colorDisplayEnabled_ ||
        info.color.profileStatus != ImageColorProfileStatus::EmbeddedSupported ||
        !info.colorSpace.isValid() || source.isNull()) {
        return source;
    }
    QImage tagged = source;
    tagged.setColorSpace(info.colorSpace);
    const QImage converted = tagged.convertedToColorSpace(QColorSpace::SRgb);
    return converted.isNull() ? source : converted;
}

QImage ImageReviewController::displayImage(const int slot) const {
    switch (slot) {
    case PrimarySlot:
    case DisplayPrimarySlot:
        return channelView(
            displayColorImage(primary_, primaryInfo_), primaryNative_, viewMode_, true);
    case SecondarySlot:
    case DisplaySecondarySlot:
        return channelView(
            displayColorImage(secondary_, secondaryInfo_), secondaryNative_, viewMode_, false);
    case DisplayDiffSlot:
        return diff_;
    default:
        return {};
    }
}

QImage ImageReviewController::channelView(const QImage& source,
                                          const QImage& native,
                                          const int mode,
                                          const bool primarySide) const {
    if (source.isNull() || mode == RgbaView) {
        return source;
    }
    // I-06: the QML image provider builds this view on its own thread while hover sampling
    // reads it on the GUI thread. The cache (including the invalidation counters) is shared
    // mutable state, so every access must hold the lock; whichever thread arrives first pays
    // the single build, and hover afterwards reads a cached view without a GUI stall.
    const std::lock_guard lock{viewCacheMutex_};
    // One derived view per side and mode; invalidated on commit, view mode changes and
    // alpha-filter changes.
    QImage& cache = primarySide ? primaryViewCache_ : secondaryViewCache_;
    if (viewCacheGeneration_ != contentGeneration_ || viewCacheMode_ != mode ||
        viewCacheFilterEnabled_ != alphaFilterEnabled_ ||
        viewCacheThreshold_ != (alphaFilterEnabled_ ? alphaThreshold_ : -1) ||
        viewCacheColorEnabled_ != colorDisplayEnabled_) {
        viewCacheGeneration_ = contentGeneration_;
        viewCacheMode_ = mode;
        viewCacheFilterEnabled_ = alphaFilterEnabled_;
        viewCacheThreshold_ = alphaFilterEnabled_ ? alphaThreshold_ : -1;
        viewCacheColorEnabled_ = colorDisplayEnabled_;
        primaryViewCache_ = QImage();
        secondaryViewCache_ = QImage();
    }
    if (!cache.isNull() && cache.size() == source.size()) {
        return cache;
    }
    // The decode pipeline stores every buffer as Format_RGBA8888 (byte order R,G,B,A),
    // but QRgb is the 0xAARRGGBB integer: reinterpreting those scan lines as QRgb swaps
    // red and blue on little-endian targets (alpha happens to stay aligned, which is why
    // the alpha-gray view looked right while "ignore alpha" showed swapped colors).
    // ImagePairLoader's analysis path already reads explicit RGBA8888 bytes for the same
    // reason; normalize the format once (a shallow copy for RGBA8888 buffers) so injected
    // ARGB32 images take the same correct path as production buffers.
    const QImage canonical = source.format() == QImage::Format_RGBA8888
                                 ? source
                                 : source.convertToFormat(QImage::Format_RGBA8888);
    QImage view(source.size(), QImage::Format_ARGB32);
    if (canonical.isNull() || view.isNull()) {
        return source;
    }
    // The alpha filter only ever applies to the "RGB ignoring alpha" observation. Alpha
    // gray, the difference image and every other mode keep their own explicit rule, so no
    // mode silently inherits an undefined behaviour.
    const bool filterAlpha = mode == RgbOpaqueView && alphaFilterEnabled_;
    // A high-depth sidecar is read in its own format so the filter never rounds alpha to
    // 8 bits before comparing it with T (T maps to T/255, i.e. T * 65535 / 255 at 16 bit).
    const QImage nativeCanonical = filterAlpha && !native.isNull() && native.size() == source.size()
                                       ? (native.format() == QImage::Format_RGBA64
                                              ? native
                                              : native.convertToFormat(QImage::Format_RGBA64))
                                       : QImage{};
    for (int y = 0; y < canonical.height(); ++y) {
        const uchar* sourceLine = canonical.constScanLine(y);
        const QRgba64* nativeLine =
            nativeCanonical.isNull()
                ? nullptr
                : reinterpret_cast<const QRgba64*>(nativeCanonical.constScanLine(y));
        auto* viewLine = reinterpret_cast<QRgb*>(view.scanLine(y));
        for (int x = 0; x < canonical.width(); ++x) {
            const uchar* const pixel = sourceLine + static_cast<std::size_t>(x) * 4U;
            if (mode == AlphaGrayView) {
                // Mask shape and gradient: brightness equals alpha, fully opaque.
                const int alpha = pixel[3];
                viewLine[x] = qRgb(alpha, alpha, alpha);
            } else { // RgbOpaqueView
                // Colors hidden in transparent regions: RGB unchanged, alpha forced opaque.
                if (!filterAlpha ||
                    alphaPassesFilter(primarySide,
                                      pixel[3],
                                      nativeLine != nullptr ? nativeLine[x].alpha()
                                                            : static_cast<quint16>(0U))) {
                    viewLine[x] = qRgb(pixel[0], pixel[1], pixel[2]);
                } else {
                    // Neutral checkerboard mask: the same two grays as the content-area
                    // CheckerboardBackground, so a filtered cell can never be mistaken for
                    // a pixel that was actually black.
                    viewLine[x] = ((x + y) & 1) == 0 ? kAlphaFilterMaskA : kAlphaFilterMaskB;
                }
            }
        }
    }
    cache = view;
    return cache;
}

bool ImageReviewController::loadChecked(const QUrl& url,
                                        QImage* image,
                                        QImage* nativeImage,
                                        StillImageSourceInfo* info,
                                        QString* error) {
    if (!url.isValid()) {
        if (error) {
            *error = tr("图片路径无效。");
        }
        return false;
    }
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (localPath.isEmpty()) {
        if (error) {
            *error = tr("图片路径无效。");
        }
        return false;
    }

    QImage loaded;
    bool decoded = false;
    {
        QFile file(localPath);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = file.readAll();
            QSize headerSize;
            const StillImageProbe probe = processStillImageProbe();
            const bool haveHeader =
                (probe && probe(bytes, &headerSize)) || probeImageHeader(bytes, &headerSize);
            if (haveHeader) {
                QString dimensionError;
                if (!dimensionsWithinBudget(
                        headerSize.width(), headerSize.height(), &dimensionError)) {
                    if (error) {
                        *error = dimensionError;
                    }
                    return false;
                }
            }

            const StillImageLoader loader = processStillImageLoader();
            std::string loaderError;
            if (loader) {
                try {
                    decoded = loader(bytes, &loaded, nativeImage, info, &loaderError);
                } catch (...) {
                    decoded = false;
                    loaderError = "Still-image loader threw an unknown exception.";
                }
            }
            if (!decoded && (!loaded.loadFromData(bytes) || loaded.isNull())) {
                if (error) {
                    if (!loaderError.empty()) {
                        *error = QString::fromStdString(loaderError);
                    } else if (error->isEmpty()) {
                        *error = tr("无法打开图片：%1").arg(QFileInfo(localPath).fileName());
                    }
                }
            } else if (!loaded.isNull()) {
                decoded = true;
                if (info != nullptr && info->sourceFormat.isEmpty()) {
                    // Qt's own loader gives no source provenance beyond the display buffer.
                    *info = StillImageSourceInfo{};
                    info->sourceFormat = QStringLiteral("rgba8 (qt)");
                    info->channels = 4;
                    info->hasAlpha = loaded.hasAlphaChannel();
                }
            }
        }
    }
    if (!decoded && (!loaded.load(localPath) || loaded.isNull())) {
        if (error) {
            *error = tr("无法打开图片：%1").arg(QFileInfo(localPath).fileName());
        }
        return false;
    }
    QString dimensionError;
    if (!dimensionsWithinBudget(loaded.width(), loaded.height(), &dimensionError)) {
        if (error) {
            *error = dimensionError;
        }
        return false;
    }
    if (info != nullptr) {
        if (info->sourceFormat.isEmpty()) {
            info->hasAlpha = loaded.hasAlphaChannel();
            info->channels = 4;
        }
        info->displayConverted =
            info->bitDepth != 8 || info->channels != 4 ||
            (!info->sourceFormat.isEmpty() && info->sourceFormat != QStringLiteral("rgba"));
    }
    *image = std::move(loaded);
    return true;
}

} // namespace dvs::ui
