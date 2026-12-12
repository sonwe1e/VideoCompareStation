#include "dvs/ui/ReviewController.h"

#include "dvs/application/ComparisonExactness.h"
#include "dvs/application/MediaPaths.h"
#include "dvs/domain/ComparisonSelection.h"
#include "dvs/domain/PlaybackContinuityPolicy.h"
#include "dvs/ui/JogStateMachine.h"
#include "dvs/ui/SourceIdentity.h"
#include "dvs/ui/SourceListModel.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QMetaObject>
#include <QSet>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace dvs::ui {
namespace {

constexpr int kFallbackProjectionIntervalMilliseconds = 10;
constexpr int kSourceDiskStatusPollMilliseconds = 50;
constexpr qint64 kSourceDiskStatusRefreshMilliseconds = 250;
constexpr qsizetype kMaximumAlignmentTimelineMarkers = 256;
constexpr qsizetype kAnomalySummaryLimit = 3;

struct SourceDiskStatusRequest final {
    QString key;
    QString path;
    std::uint64_t expectedBytes = 0U;
    std::int64_t expectedModifiedMilliseconds = 0;
    bool hasExpectedIdentity = false;
};

struct SourceDiskStatusResult final {
    QString key;
    bool changedOnDisk = false;
};

struct SourceDiskStatusCompletion final {
    std::uint64_t generation = 0U;
    std::optional<std::vector<SourceDiskStatusResult>> results;
};

class SourceDiskStatusMailbox final {
public:
    void publish(const std::uint64_t generation,
                 std::optional<std::vector<SourceDiskStatusResult>> results) noexcept {
        try {
            auto completion =
                std::make_shared<const SourceDiskStatusCompletion>(SourceDiskStatusCompletion{
                    .generation = generation, .results = std::move(results)});
            std::lock_guard lock(mutex_);
            if (generation < highestPublishedGeneration_) {
                return;
            }
            highestPublishedGeneration_ = generation;
            completion_ = std::move(completion);
        } catch (...) { // NOLINT(bugprone-empty-catch): noexcept counter guard
        }
    }

    [[nodiscard]] std::shared_ptr<const SourceDiskStatusCompletion> tryTake() noexcept {
        try {
            std::unique_lock lock(mutex_, std::try_to_lock);
            if (!lock.owns_lock()) {
                return {};
            }
            return std::exchange(completion_, {});
        } catch (...) {
            return {};
        }
    }

    void taskScheduled() noexcept {
        try {
            std::lock_guard lock(mutex_);
            ++activeTasks_;
        } catch (...) { // NOLINT(bugprone-empty-catch): noexcept counter guard
        }
    }

    void taskFinished() noexcept {
        try {
            {
                std::lock_guard lock(mutex_);
                if (activeTasks_ > 0U) {
                    --activeTasks_;
                }
            }
            idleCondition_.notify_all();
        } catch (...) { // NOLINT(bugprone-empty-catch): noexcept counter guard
        }
    }

    [[nodiscard]] bool waitForIdle(const std::chrono::milliseconds timeout) noexcept {
        try {
            std::unique_lock lock(mutex_);
            return idleCondition_.wait_for(lock, timeout, [this] { return activeTasks_ == 0U; });
        } catch (...) {
            return false;
        }
    }

private:
    std::mutex mutex_;
    std::condition_variable idleCondition_;
    std::uint64_t highestPublishedGeneration_ = 0U;
    std::size_t activeTasks_ = 0U;
    std::shared_ptr<const SourceDiskStatusCompletion> completion_;
};

class SourceDiskStatusTaskLease final {
public:
    explicit SourceDiskStatusTaskLease(std::shared_ptr<SourceDiskStatusMailbox> mailbox) noexcept
        : mailbox_(std::move(mailbox)) {
        mailbox_->taskScheduled();
    }

    ~SourceDiskStatusTaskLease() {
        finish();
    }

    SourceDiskStatusTaskLease(const SourceDiskStatusTaskLease&) = delete;
    SourceDiskStatusTaskLease& operator=(const SourceDiskStatusTaskLease&) = delete;

    void finish() noexcept {
        if (mailbox_) {
            mailbox_->taskFinished();
            mailbox_.reset();
        }
    }

private:
    std::shared_ptr<SourceDiskStatusMailbox> mailbox_;
};

class SourceDiskStatusTaskState final {
public:
    SourceDiskStatusTaskState(
        std::shared_ptr<SourceDiskStatusMailbox> mailbox,
        std::function<ReviewController::SourceFileMetadata(const QString&)> metadataProbe,
        const std::uint64_t generation,
        std::vector<SourceDiskStatusRequest> requests)
        : lease_(mailbox), mailbox_(std::move(mailbox)), metadataProbe_(std::move(metadataProbe)),
          generation_(generation), requests_(std::move(requests)) {}

    void run() noexcept {
        try {
            std::vector<SourceDiskStatusResult> results;
            results.reserve(requests_.size());
            for (const SourceDiskStatusRequest& request : requests_) {
                ReviewController::SourceFileMetadata live;
                if (metadataProbe_) {
                    live = metadataProbe_(request.path);
                } else {
                    const QFileInfo liveInfo{request.path};
                    live.exists = liveInfo.exists();
                    if (live.exists) {
                        live.byteSize = static_cast<std::uint64_t>(liveInfo.size());
                        live.modifiedUtcMilliseconds = liveInfo.lastModified().toMSecsSinceEpoch();
                    }
                }
                bool changed = !live.exists;
                if (live.exists && request.hasExpectedIdentity) {
                    changed = live.byteSize != request.expectedBytes ||
                              live.modifiedUtcMilliseconds != request.expectedModifiedMilliseconds;
                }
                results.push_back(SourceDiskStatusResult{
                    .key = request.key,
                    .changedOnDisk = changed,
                });
            }
            mailbox_->publish(generation_, std::move(results));
        } catch (...) {
            mailbox_->publish(generation_, std::nullopt);
        }
    }

private:
    // Declared first so its destructor runs after the payload and mailbox members. Shutdown does
    // not observe the task as idle while Qt/standard-library payload destruction is still active.
    SourceDiskStatusTaskLease lease_;
    std::shared_ptr<SourceDiskStatusMailbox> mailbox_;
    std::function<ReviewController::SourceFileMetadata(const QString&)> metadataProbe_;
    std::uint64_t generation_ = 0U;
    std::vector<SourceDiskStatusRequest> requests_;
};

[[nodiscard]] QString twoDigits(const std::int64_t value) {
    return QString::number(value).rightJustified(2, QLatin1Char{'0'});
}

[[nodiscard]] QString mediaClock(const domain::MediaTime time) {
    const std::int64_t milliseconds = std::max<std::int64_t>(0, time.microseconds() / 1'000);
    const std::int64_t hours = milliseconds / 3'600'000;
    const std::int64_t minutes = (milliseconds / 60'000) % 60;
    const std::int64_t seconds = (milliseconds / 1'000) % 60;
    const std::int64_t millis = milliseconds % 1'000;
    return QStringLiteral("%1:%2:%3.%4")
        .arg(twoDigits(hours),
             twoDigits(minutes),
             twoDigits(seconds),
             QString::number(millis).rightJustified(3, QLatin1Char{'0'}));
}

[[nodiscard]] bool supportsDropFrame(const domain::RationalRate& rate) noexcept {
    return (rate.numerator() == 30'000 && rate.denominator() == 1'001) ||
           (rate.numerator() == 60'000 && rate.denominator() == 1'001);
}

[[nodiscard]] QString cfrTimecode(std::int64_t frame, const int nominalFps, const bool dropFrame) {
    frame = std::max<std::int64_t>(0, frame);
    std::int64_t timecodeFrame = frame;
    if (dropFrame) {
        const std::int64_t droppedPerMinute = nominalFps == 60 ? 4 : 2;
        const std::int64_t framesPerTenMinutes =
            std::int64_t{nominalFps} * 600 - droppedPerMinute * 9;
        const std::int64_t framesPerMinute = std::int64_t{nominalFps} * 60 - droppedPerMinute;
        const std::int64_t tenMinuteBlocks = frame / framesPerTenMinutes;
        const std::int64_t remaining = frame % framesPerTenMinutes;
        timecodeFrame += droppedPerMinute * 9 * tenMinuteBlocks;
        if (remaining >= droppedPerMinute) {
            timecodeFrame += droppedPerMinute * ((remaining - droppedPerMinute) / framesPerMinute);
        }
    }
    const std::int64_t frames = timecodeFrame % nominalFps;
    const std::int64_t totalSeconds = timecodeFrame / nominalFps;
    const std::int64_t seconds = totalSeconds % 60;
    const std::int64_t minutes = (totalSeconds / 60) % 60;
    const std::int64_t hours = (totalSeconds / 3'600) % 24;
    const QLatin1Char separator = dropFrame ? QLatin1Char{';'} : QLatin1Char{':'};
    return QStringLiteral("%1:%2:%3%4%5")
        .arg(twoDigits(hours),
             twoDigits(minutes),
             twoDigits(seconds),
             QString{separator},
             twoDigits(frames));
}

[[nodiscard]] QString timingModeName(const domain::TimingConfidence confidence) {
    switch (confidence) {
    case domain::TimingConfidence::kDeclaredCfr:
        return QStringLiteral("Declared CFR");
    case domain::TimingConfidence::kVerifiedCfr:
        return QStringLiteral("Verified CFR");
    case domain::TimingConfidence::kVariableFrameRate:
        return QStringLiteral("VFR");
    }
    return QStringLiteral("Unknown");
}

[[nodiscard]] QString colorMatrixName(const domain::ColorMatrix matrix) {
    switch (matrix) {
    case domain::ColorMatrix::kBt601:
        return QStringLiteral("BT.601");
    case domain::ColorMatrix::kBt709:
        return QStringLiteral("BT.709");
    }
    return QStringLiteral("Unknown");
}

[[nodiscard]] QString colorRangeName(const domain::ColorRange range) {
    return range == domain::ColorRange::kFull ? QStringLiteral("Full") : QStringLiteral("Limited");
}

struct LocalFileCandidate final {
    std::filesystem::path path;
    QString filename;
};

struct LocalFileValidation final {
    std::optional<LocalFileCandidate> candidate;
    QString errorKey;
};

[[nodiscard]] LocalFileValidation validateLocalFile(const QUrl& url) {
    if (!url.isValid() || !url.isLocalFile() || url.toLocalFile().isEmpty()) {
        return LocalFileValidation{.errorKey = QStringLiteral("invalid-argument")};
    }

    const QFileInfo input{url.toLocalFile()};
    const QString canonicalPath = input.canonicalFilePath();
    if (!input.isFile() || canonicalPath.isEmpty()) {
        return LocalFileValidation{.errorKey = QStringLiteral("source-missing")};
    }

    const QFileInfo canonical{canonicalPath};
    return LocalFileValidation{
        .candidate =
            LocalFileCandidate{
                .path = std::filesystem::path{canonicalPath.toStdWString()},
                .filename = canonical.fileName(),
            },
    };
}

[[nodiscard]] bool isStillImageFile(const QUrl& url) {
    // One still-image list, owned by application::MediaPaths; the folder scan, the dialogs and the
    // command-line routing rule all answer this question the same way now.
    return application::isStillImagePath(std::filesystem::path{url.toLocalFile().toStdWString()});
}

[[nodiscard]] QVariantMap rejectedDrop(const QString& errorKey, const QString& detail = {}) {
    return QVariantMap{
        {QStringLiteral("accepted"), false},
        {QStringLiteral("errorKey"), errorKey},
        {QStringLiteral("detail"), detail},
    };
}

[[nodiscard]] ReviewController::ReviewDisplayState
mapDisplayState(const domain::SessionState state) noexcept {
    switch (state) {
    case domain::SessionState::kEmpty:
        return ReviewController::ReviewDisplayState::Empty;
    case domain::SessionState::kLoading:
        return ReviewController::ReviewDisplayState::Loading;
    case domain::SessionState::kReady:
        return ReviewController::ReviewDisplayState::Ready;
    case domain::SessionState::kInvalid:
        return ReviewController::ReviewDisplayState::Invalid;
    case domain::SessionState::kError:
        return ReviewController::ReviewDisplayState::Error;
    }
    return ReviewController::ReviewDisplayState::Error;
}

struct ReviewView final {
    QString sourceAFilename;
    QString sourceBFilename;
    QString sourceCFilename;
    QVariantList sourceUrls;
    QStringList sourceParentLabels;
    QStringList sourceFullPaths;
    int sourceCount = 0;
    bool anySourceChangedOnDisk = false;
    int canonicalSourceIndex = -1;
    int referenceSourceIndex = -1;
    // True only when the validated comparison actually identifies a reference (GT) source.
    // referenceSourceIndex carries the canonical-source fallback for its existing readers,
    // so the explicit role fact needs its own field - a predictions-only three-source set
    // must not read as "GT present".
    bool hasExplicitReference = false;
    ReviewController::ReviewDisplayState displayState = ReviewController::ReviewDisplayState::Empty;
    bool busy = false;
    bool framePending = false;
    bool playing = false;
    qreal playbackRate = 1.0;
    qint64 playbackRangeIn = -1;
    qint64 playbackRangeOut = -1;
    bool playbackRangeLoop = false;
    bool playbackRangeLoopActive = false;
    bool playbackRangePingPong = false;
    bool graphicsReady = false;
    qint64 currentFrame = -1;
    qulonglong totalFrames = 0U;
    int oneSecondStepFrames = 30;
    qint64 currentMediaTime = -1;
    QString currentTimecode = QStringLiteral("00:00:00:00");
    QString rationalFrameRate;
    QString timingMode;
    bool dropFrameTimecodeAvailable = false;
    QVariantList sourceMediaInfo;
    QString sourceAErrorKey;
    QString sourceBErrorKey;
    QString sourceCErrorKey;
    bool sourceAMissing = true;
    bool sourceBMissing = true;
    bool sourceCMissing = true;
    QString pairErrorKey;
    QString lastErrorTechnicalDetail;
    QString frameMappingStatus;
    QString alignmentEstimateStatus;
    QString sequenceAlignmentStatus;
    bool alignmentAnalysisRunning = false;
    qreal alignmentAnalysisProgress = 0.0;
    QString alignmentAnalysisStatus;
    QString manualAnchorStatus;
    QVariantList alignmentTimelineMarkers;
    qulonglong alignmentTimelineMarkerOverflowCount = 0U;
    bool manualAnchorActive = false;
    bool autoAlignmentActive = false;
    bool alignmentRequired = false;
    bool automaticAlignmentPending = false;
    bool canConfirmAutomaticAlignment = false;
    bool canUndoAutomaticAlignment = false;
    QVariantList compatibilityFindings;
    QVariantList differenceEdges;
    // C-02/C-07 projections from the session snapshot.
    int effectiveDifferenceEdge = 0;
    // The requested policy (2 = Contextual) and the policy the session actually resolved it to
    // (0 or 1). Both travel separately: the menu edits the request, the transport switch and
    // the status rail read the resolution, so the default Contextual preference still shows
    // which behaviour is active instead of leaving the switch unset.
    int playbackContinuityPolicy = 1;
    int playbackContinuityPolicyEffective = 1;
    QString playbackContinuityPolicyName;
    qulonglong playbackSkippedFrameSets = 0U;
    qulonglong playbackRunSkippedFrameSets = 0U;
    qulonglong playbackRunPresentedFrames = 0U;
    qreal playbackTargetRate = 1.0;
    qreal playbackPresentationRate = 0.0;
    qint64 playbackLagMicroseconds = 0;
    bool playbackCatchingUp = false;
    bool canOpen = false;
    bool canFirst = false;
    bool canPrevious = false;
    bool canNext = false;
    bool canLast = false;
    bool canPlay = false;
    bool canPause = false;
    int alignmentMode = 0;
    QString alignmentModeName = QStringLiteral("按帧号 (1:1)");
    QString currentInexactReason;
    QVariantMap activePairTimeInfo;

    [[nodiscard]] bool operator==(const ReviewView&) const = default;

    [[nodiscard]] bool sameFrameState(const ReviewView& other) const {
        return currentFrame == other.currentFrame && sourceAMissing == other.sourceAMissing &&
               sourceBMissing == other.sourceBMissing && sourceCMissing == other.sourceCMissing &&
               frameMappingStatus == other.frameMappingStatus &&
               autoAlignmentActive == other.autoAlignmentActive &&
               differenceEdges == other.differenceEdges && canPrevious == other.canPrevious &&
               canNext == other.canNext && alignmentMode == other.alignmentMode &&
               alignmentModeName == other.alignmentModeName &&
               currentInexactReason == other.currentInexactReason &&
               activePairTimeInfo == other.activePairTimeInfo;
    }
};

// Projection collections whose inputs do not change during playback are rebuilt only when the
// inputs differ. A cache hit hands the view implicitly shared copies of the stored lists, so the
// per-publish equality check compares shared backing stores instead of walking every marker map.
struct SourceInfoCache final {
    bool valid = false;
    std::vector<ReviewController::DecoderBackendState> backends;
    QVariantList sourceUrls;
    QVariantList sourceMediaInfo;
    QString sourceAFilename;
    QString sourceBFilename;
    QString sourceCFilename;
    QString timingMode;
    QString rationalFrameRate;
    bool dropFrameTimecodeAvailable = false;
    int oneSecondStepFrames = 30;
    int canonicalSourceIndex = -1;
    int referenceSourceIndex = -1;
    bool hasExplicitReference = false;
};

struct AlignmentViewCache final {
    bool valid = false;
    std::vector<application::GlobalOffsetEstimate> estimates;
    std::vector<application::SequenceAlignmentSummary> summaries;
    std::vector<application::SourceAlignmentAnchors> anchors;
    std::vector<application::CompatibilityFindingView> findings;
    bool automaticAlignmentPending = false;
    QVariantList markers;
    qulonglong markerOverflowCount = 0U;
    QVariantList compatibilityFindings;
    QString estimateStatus;
    QString sequenceStatus;
    QString anchorStatus;
    bool manualAnchorActive = false;
};

// Playback telemetry notification cadence while playing (about 4 Hz); anomaly transitions and
// non-playing updates bypass this interval.
inline constexpr int kPlaybackTelemetryNotifyIntervalMs = 250;
// The status rail calls lag at or above 200 ms out; crossing into that band is an anomaly
// transition that must notify without waiting for the throttle interval.
inline constexpr qint64 kPlaybackTelemetryLagThresholdMicroseconds = 200'000;

[[nodiscard]] QString sourceName(const domain::SourceId sourceId) {
    return sourceId < 3U ? QString{QChar{static_cast<char16_t>(u'A' + sourceId)}}
                         : QString::number(sourceId);
}

[[nodiscard]] QString frameMappingDetail(const application::PresentedSourceState& source,
                                         const qint64 currentFrame) {
    using application::FrameMatchKind;
    // A consistent snapshot has a missing reason or a valid source frame, according to matchKind.
    QString origin;
    switch (source.matchKind) {
    case FrameMatchKind::ExactIndex:
        if (source.sourceFrameId->value() == currentFrame && source.alignmentConfidence == 1.0F) {
            return {};
        }
        origin = QStringLiteral("按帧号");
        break;
    case FrameMatchKind::GlobalOffset:
        origin = QStringLiteral("手动偏移");
        break;
    case FrameMatchKind::AutoAligned:
        origin = QStringLiteral("自动");
        break;
    case FrameMatchKind::ManualAnchor:
        origin = QStringLiteral("锚点");
        break;
    case FrameMatchKind::TimeAligned:
        origin = QStringLiteral("按时间");
        break;
    case FrameMatchKind::Missing:
        switch (*source.missingReason) {
        case application::MissingReason::BeforeSourceStart:
            return QStringLiteral("%1：缺帧（早于片头）").arg(sourceName(source.sourceId));
        case application::MissingReason::AfterSourceEnd:
            return QStringLiteral("%1：缺帧（已过片尾）").arg(sourceName(source.sourceId));
        case application::MissingReason::AlignmentGap:
            return QStringLiteral("%1：缺帧（对齐缺口）").arg(sourceName(source.sourceId));
        }
        return QStringLiteral("%1：缺帧").arg(sourceName(source.sourceId));
    }
    const qint64 sourceFrame = source.sourceFrameId->value();
    const qint64 offset = sourceFrame - currentFrame;
    origin += (offset >= 0 ? QStringLiteral(" +%1 帧") : QStringLiteral(" %1 帧")).arg(offset);
    return QStringLiteral("%1：第 %2 帧（%3，%4%）")
        .arg(sourceName(source.sourceId),
             QString::number(sourceFrame + 1),
             origin,
             QString::number(qRound(source.alignmentConfidence * 100.0F)));
}

void appendTimelineMarker(QVariantList& markers,
                          qulonglong& overflowCount,
                          const domain::FrameId frameId,
                          const QString& kind,
                          const QString& source,
                          const int confidence = 100) {
    if (markers.size() >= kMaximumAlignmentTimelineMarkers) {
        ++overflowCount;
        return;
    }
    markers.push_back(QVariantMap{
        {QStringLiteral("frame"), QVariant::fromValue<qulonglong>(frameId.value())},
        {QStringLiteral("kind"), kind},
        {QStringLiteral("source"), source},
        {QStringLiteral("confidence"), confidence},
    });
}

} // namespace

class ReviewController::Impl final : private JogStateMachine::Host {
public:
    Impl(ReviewController& owner, Dependencies dependencies)
        : owner_(owner), dependencies_(std::move(dependencies)), sourceModel_(&owner), jog_(*this) {
        if (!dependencies_.submit || !dependencies_.snapshot ||
            !dependencies_.takeCompletedCommands) {
            throw std::invalid_argument{"Review controller dependencies must not be empty."};
        }

        QObject::connect(&projectionTimer_, &QTimer::timeout, &owner_, [this] { refresh(); });
        projectionTimer_.setInterval(kFallbackProjectionIntervalMilliseconds);
        QObject::connect(&jogPacingTimer_, &QTimer::timeout, &owner_, [this] {
            jog_.poll(jogClockNow());
            if (jog_.phase() == JogStateMachine::Phase::Idle) {
                jogPacingTimer_.stop();
            }
            syncJogProjection();
        });
        jogPacingTimer_.setInterval(static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(JogStateMachine::kPacingTick)
                .count()));
        QObject::connect(&sourceDiskStatusPollTimer_, &QTimer::timeout, &owner_, [this] {
            consumeSourceDiskStatusCompletion();
        });
        sourceDiskStatusPollTimer_.setInterval(kSourceDiskStatusPollMilliseconds);
        QObject::connect(&sourceDiskStatusRefreshTimer_, &QTimer::timeout, &owner_, [this] {
            scheduleSourceDiskStatusRefresh();
        });
        sourceDiskStatusRefreshTimer_.setSingleShot(true);
        telemetryTimer_.setSingleShot(true);
        QObject::connect(&telemetryTimer_, &QTimer::timeout, &owner_, [this] {
            emitPlaybackTelemetry(telemetryClock_.elapsed());
        });
        telemetryClock_.start();
        refresh();
        if (!stopped_ && !dependencies_.eventDriven) {
            projectionTimer_.start();
        }
    }

    ~Impl() {
        projectionTimer_.stop();
        telemetryTimer_.stop();
        sourceDiskStatusPollTimer_.stop();
        sourceDiskStatusRefreshTimer_.stop();
    }

    [[nodiscard]] const ReviewView& view() const noexcept {
        return view_;
    }

    // E04 jog projection reads; the projected copies update exactly when jogStateChanged fires.
    [[nodiscard]] bool joggingProjected() const noexcept {
        return joggingProjected_;
    }

    [[nodiscard]] bool jogActiveProjected() const noexcept {
        return jogActiveProjected_;
    }

    [[nodiscard]] int jogDirectionProjected() const noexcept {
        return jogDirectionProjected_;
    }

    // UX-JOG-01: the effective step, projected so the jog HUD can say five frames per step
    // instead of only the nominal rate while the walk is accelerated.
    [[nodiscard]] int jogStepFramesProjected() const noexcept {
        return jogStepFramesProjected_;
    }

    [[nodiscard]] double jogRate() const noexcept {
        return jog_.rate();
    }

    void setJogRate(const double rate) {
        jog_.setRate(rate);
        syncJogProjection();
    }

    [[nodiscard]] QAbstractItemModel* sources() noexcept {
        return &sourceModel_;
    }

    [[nodiscard]] std::uint64_t lastSubmittedCommandId() const noexcept {
        return lastSubmittedCommandId_;
    }

    [[nodiscard]] std::shared_ptr<const application::SessionSnapshot>
    currentSnapshot() const noexcept {
        return snapshot_;
    }

    [[nodiscard]] QString timecodeForFrame(const qint64 frame, const bool dropFrame) const {
        if (frame < 0 || !snapshot_ || !snapshot_->validatedComparison) {
            return QStringLiteral("00:00:00:00");
        }
        const domain::MediaDescriptor& descriptor =
            snapshot_->validatedComparison->canonicalDescriptor();
        std::optional<domain::MediaTime> frameTime;
        if (snapshot_->canonicalTimeline.has_value()) {
            auto converted = domain::canonicalFrameStartTime(
                *snapshot_->canonicalTimeline, domain::FrameId{static_cast<std::int64_t>(frame)});
            if (converted) {
                frameTime = converted.value();
            }
        } else if (descriptor.frameRate.has_value()) {
            auto converted = descriptor.frameRate->frameStartTime(
                domain::FrameId{static_cast<std::int64_t>(frame)});
            if (converted) {
                frameTime = converted.value();
            }
        }

        if (descriptor.timingConfidence == domain::TimingConfidence::kVariableFrameRate ||
            !descriptor.frameRate.has_value()) {
            return frameTime.has_value()
                       ? QStringLiteral("%1 · Frame %2")
                             .arg(mediaClock(*frameTime), QString::number(frame + 1))
                       : QStringLiteral("Frame %1").arg(frame + 1);
        }

        const domain::RationalRate& rate = *descriptor.frameRate;
        if (rate.denominator() == 1) {
            return cfrTimecode(frame, static_cast<int>(rate.numerator()), false);
        }
        if (supportsDropFrame(rate)) {
            return cfrTimecode(frame, rate.numerator() == 60'000 ? 60 : 30, dropFrame) +
                   (dropFrame ? QStringLiteral(" DF") : QStringLiteral(" NDF"));
        }
        return frameTime.has_value() ? QStringLiteral("%1 · Frame %2")
                                           .arg(mediaClock(*frameTime), QString::number(frame + 1))
                                     : QStringLiteral("Frame %1").arg(frame + 1);
    }

    [[nodiscard]] qint64 mediaTimeForFrame(const qint64 frame) const {
        if (frame < 0 || !snapshot_ || !snapshot_->canonicalTimeline.has_value()) {
            return -1;
        }
        auto converted = domain::canonicalFrameStartTime(
            *snapshot_->canonicalTimeline, domain::FrameId{static_cast<std::int64_t>(frame)});
        return converted ? converted.value().microseconds() : -1;
    }

    [[nodiscard]] qint64 frameForMediaTime(const qint64 microseconds) const {
        if (microseconds < 0 || !snapshot_ || !snapshot_->canonicalTimeline.has_value() ||
            snapshot_->canonicalFrameCount == 0U) {
            return -1;
        }
        auto converted = domain::canonicalFrameAtOrBefore(*snapshot_->canonicalTimeline,
                                                          domain::MediaTime{microseconds});
        if (!converted) {
            return -1;
        }
        return std::clamp<std::int64_t>(
            converted.value().value(),
            0,
            static_cast<std::int64_t>(snapshot_->canonicalFrameCount - 1U));
    }

    [[nodiscard]] bool openComparison(const QUrl& first, const QUrl& second) {
        return openComparisonSet(first, second, QUrl{}, 0);
    }

    [[nodiscard]] bool openComparisonSet(const QUrl& first,
                                         const QUrl& second,
                                         const QUrl& third,
                                         const int referenceSourceIndex) {
        QVariantList urls{first, second};
        if (!third.isEmpty()) {
            urls.push_back(third);
        }
        return openSources(
            urls, referenceSourceIndex, false, application::OpenReviewIntent::NewReview);
    }

    [[nodiscard]] bool openSources(const QVariantList& urls,
                                   const int referenceSourceIndex,
                                   const bool preserveDisplayedTime,
                                   const application::OpenReviewIntent intent) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || pendingCommand_.has_value()) {
            return false;
        }

        if (urls.empty() || urls.size() > 3 || referenceSourceIndex < 0 ||
            referenceSourceIndex >= urls.size()) {
            return false;
        }

        std::array<LocalFileValidation, 3U> validated;
        try {
            for (qsizetype index = 0; index < urls.size(); ++index) {
                validated[static_cast<std::size_t>(index)] = validateLocalFile(urls[index].toUrl());
            }
        } catch (...) {
            for (qsizetype index = 0; index < urls.size(); ++index) {
                validated[static_cast<std::size_t>(index)] =
                    LocalFileValidation{.errorKey = QStringLiteral("invalid-argument")};
            }
        }

        const int sourceCount = static_cast<int>(urls.size());
        candidateSourceAErrorKey_ = validated[0U].errorKey;
        candidateSourceBErrorKey_ = sourceCount > 1 ? validated[1U].errorKey : QString{};
        candidateSourceCErrorKey_ = sourceCount > 2 ? validated[2U].errorKey : QString{};
        if (!validated[0U].candidate.has_value() ||
            (sourceCount > 1 && !validated[1U].candidate.has_value()) ||
            (sourceCount > 2 && !validated[2U].candidate.has_value()) || !view_.canOpen) {
            publishProjection();
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        std::vector<application::OpenComparisonSource> sources;
        sources.reserve(static_cast<std::size_t>(sourceCount));
        const auto appendSource = [&sources, referenceSourceIndex](const LocalFileCandidate& source,
                                                                   const int index) {
            sources.push_back(application::OpenComparisonSource{
                .path = source.path,
                .role = index == referenceSourceIndex ? domain::ComparisonRole::kReference
                                                      : domain::ComparisonRole::kPrediction,
                .displayName = source.filename.toStdString(),
            });
        };
        appendSource(*validated[0U].candidate, 0);
        if (sourceCount > 1) {
            appendSource(*validated[1U].candidate, 1);
        }
        if (sourceCount > 2) {
            appendSource(*validated[2U].candidate, 2);
        }
        return dispatch(application::OpenComparisonCommand{
            .context = *context,
            .sources = std::move(sources),
            .intent = intent,
            .preserveDisplayedTime = preserveDisplayedTime,
        });
    }

    [[nodiscard]] bool changeReference(const int sourceIndex) {
        refresh();
        // D08: Reference ≠ timeline master. Reject only re-selecting the current reference.
        if (sourceIndex < 0 || sourceIndex >= view_.sourceCount ||
            sourceIndex == view_.referenceSourceIndex || view_.sourceUrls.isEmpty()) {
            return false;
        }
        return openSources(
            view_.sourceUrls, sourceIndex, true, application::OpenReviewIntent::ChangeReference);
    }

    [[nodiscard]] bool closeSources() {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || pendingCommand_.has_value()) {
            return false;
        }
        if (view_.sourceCount == 0) {
            clearCandidateSourceErrors();
            return true;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        return dispatch(application::CloseSessionCommand{.context = *context});
    }

    [[nodiscard]] bool first() {
        return dispatchNavigation([](const ReviewView& view) { return view.canFirst; },
                                  [](const application::CommandContext& context) {
                                      return application::PlaybackCommand{
                                          application::FirstFrameCommand{.context = context}};
                                  });
    }

    [[nodiscard]] bool previous() {
        return stepFrames(-1);
    }

    [[nodiscard]] bool next() {
        return stepFrames(1);
    }

    [[nodiscard]] bool last() {
        return dispatchNavigation([](const ReviewView& view) { return view.canLast; },
                                  [](const application::CommandContext& context) {
                                      return application::PlaybackCommand{
                                          application::LastFrameCommand{.context = context}};
                                  });
    }

    [[nodiscard]] bool stepFrames(const qint64 delta) {
        if (delta == 0) {
            return false;
        }
        return dispatchNavigation(
            [delta](const ReviewView& view) { return delta < 0 ? view.canPrevious : view.canNext; },
            [delta](const application::CommandContext& context) {
                return application::PlaybackCommand{application::StepFramesCommand{
                    .context = context,
                    .delta = static_cast<std::int64_t>(delta),
                }};
            });
    }

    [[nodiscard]] bool seekFrame(const qint64 frame) {
        return dispatchNavigation(
            [frame](const ReviewView& view) {
                return view.canFirst && frame >= 0 &&
                       static_cast<qulonglong>(frame) < view.totalFrames &&
                       frame != view.currentFrame;
            },
            [frame](const application::CommandContext& context) {
                return application::PlaybackCommand{application::SeekFrameCommand{
                    .context = context,
                    .frameId = domain::FrameId{static_cast<std::int64_t>(frame)},
                }};
            });
    }

    [[nodiscard]] bool applyAlignmentOffsets(const qint64 sourceAFrames,
                                             const qint64 sourceBFrames,
                                             const qint64 sourceCFrames) {
        return dispatchStateChange(
            [](const ReviewView& view) { return view.canFirst; },
            [this, sourceAFrames, sourceBFrames, sourceCFrames](
                const application::CommandContext& context) {
                std::vector<application::SourceFrameOffset> offsets;
                const std::array<qint64, 3U> values{sourceAFrames, sourceBFrames, sourceCFrames};
                const std::size_t sourceCount = static_cast<std::size_t>(sourceModel_.rowCount());
                offsets.reserve(sourceCount);
                for (std::size_t index = 0U; index < sourceCount; ++index) {
                    if (values[index] != 0) {
                        offsets.push_back(application::SourceFrameOffset{
                            .sourceId = static_cast<domain::SourceId>(index),
                            .frames = static_cast<std::int64_t>(values[index]),
                        });
                    }
                }
                return application::PlaybackCommand{application::SetAlignmentOffsetsCommand{
                    .context = context,
                    .sourceOffsets = std::move(offsets),
                }};
            });
    }

    [[nodiscard]] bool applySourceOffsets(const QVariantList& values) {
        if (values.size() > 3) {
            return false;
        }

        std::vector<application::SourceFrameOffset> offsets;
        offsets.reserve(static_cast<std::size_t>(values.size()));
        for (const QVariant& value : values) {
            const QVariantMap item = value.toMap();
            bool sourceOk = false;
            bool framesOk = false;
            const qulonglong sourceValue =
                item.value(QStringLiteral("sourceId")).toULongLong(&sourceOk);
            const qlonglong framesValue =
                item.value(QStringLiteral("frames")).toLongLong(&framesOk);
            if (!sourceOk || !framesOk ||
                sourceValue > std::numeric_limits<domain::SourceId>::max()) {
                return false;
            }
            const domain::SourceId sourceId = static_cast<domain::SourceId>(sourceValue);
            if (std::any_of(offsets.begin(),
                            offsets.end(),
                            [sourceId](const application::SourceFrameOffset& offset) {
                                return offset.sourceId == sourceId;
                            })) {
                return false;
            }
            offsets.push_back(application::SourceFrameOffset{
                .sourceId = sourceId,
                .frames = static_cast<std::int64_t>(framesValue),
            });
        }

        return dispatchStateChange(
            [](const ReviewView& view) { return view.canFirst; },
            [offsets = std::move(offsets)](const application::CommandContext& context) mutable {
                return application::PlaybackCommand{application::SetAlignmentOffsetsCommand{
                    .context = context,
                    .sourceOffsets = std::move(offsets),
                }};
            });
    }

    [[nodiscard]] bool estimateAlignment() {
        return dispatchBackgroundAnalysis(
            [](const ReviewView& view) { return view.canFirst; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::EstimateAlignmentCommand{.context = context}};
            });
    }

    [[nodiscard]] bool analyzeSequenceAlignment() {
        return dispatchBackgroundAnalysis(
            [](const ReviewView& view) { return view.canFirst; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::AnalyzeSequenceAlignmentCommand{.context = context}};
            });
    }

    [[nodiscard]] bool cancelAlignmentAnalysis() {
        return dispatchBackgroundAnalysis(
            [](const ReviewView& view) { return view.alignmentAnalysisRunning; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::CancelAlignmentAnalysisCommand{.context = context}};
            });
    }

    [[nodiscard]] bool confirmAutomaticAlignment() {
        return dispatchStateChange(
            [](const ReviewView& view) { return view.canConfirmAutomaticAlignment; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::ConfirmAutomaticAlignmentCommand{.context = context}};
            });
    }

    [[nodiscard]] bool undoAutomaticAlignment() {
        return dispatchStateChange(
            [](const ReviewView& view) { return view.canUndoAutomaticAlignment; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::UndoAutomaticAlignmentCommand{.context = context}};
            });
    }

    [[nodiscard]] bool setManualAlignmentAnchor(const int sourceIndex,
                                                const qint64 canonicalFrame,
                                                const qint64 sourceFrame) {
        if (sourceIndex < 0 || sourceIndex >= view_.sourceCount || canonicalFrame < 0 ||
            sourceFrame < 0) {
            return false;
        }
        return dispatchStateChange(
            [](const ReviewView& view) { return view.canFirst; },
            [sourceIndex, canonicalFrame, sourceFrame](const application::CommandContext& context) {
                return application::PlaybackCommand{application::SetManualAlignmentAnchorCommand{
                    .context = context,
                    .sourceId = static_cast<domain::SourceId>(sourceIndex),
                    .anchor =
                        application::ManualAlignmentAnchor{
                            .canonicalFrameId =
                                domain::FrameId{static_cast<std::int64_t>(canonicalFrame)},
                            .sourceFrameId =
                                domain::FrameId{static_cast<std::int64_t>(sourceFrame)},
                        },
                }};
            });
    }

    [[nodiscard]] bool clearManualAlignmentAnchors() {
        return dispatchStateChange(
            [](const ReviewView& view) { return view.canFirst; },
            [](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::ClearManualAlignmentAnchorsCommand{.context = context}};
            });
    }

    [[nodiscard]] bool play() {
        return dispatchTransport(
            [](const ReviewView& view) { return view.canPlay; },
            [rate = view_.playbackRate](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::PlayCommand{.context = context, .speed = rate}};
            });
    }

    [[nodiscard]] bool pause() {
        return dispatchTransport([](const ReviewView& view) { return view.canPause; },
                                 [](const application::CommandContext& context) {
                                     return application::PlaybackCommand{
                                         application::PauseCommand{.context = context}};
                                 });
    }

    [[nodiscard]] bool setPlaybackRate(const qreal rate) {
        return dispatchTransport(
            [](const ReviewView& view) { return view.canFirst; },
            [rate](const application::CommandContext& context) {
                return application::PlaybackCommand{
                    application::SetPlaybackRateCommand{.context = context, .speed = rate}};
            });
    }

    [[nodiscard]] bool setPlaybackRange(const qint64 inFrame,
                                        const qint64 outFrame,
                                        const bool loop,
                                        const bool pingPong = false) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || !(view_.canFirst || view_.totalFrames > 0U)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        std::optional<application::PlaybackRange> range;
        if (inFrame >= 0 && outFrame >= inFrame) {
            range = application::PlaybackRange{
                .inInclusive = domain::FrameId{inFrame},
                .outInclusive = domain::FrameId{outFrame},
            };
        }
        try {
            if (dependencies_.submit(
                    application::PlaybackCommand{application::SetPlaybackRangeCommand{
                        .context = *context,
                        .range = range,
                        .loop = loop && range.has_value(),
                        .pingPong = loop && range.has_value() && pingPong,
                    }}) != application::PortSubmitResult::Accepted) {
                return false;
            }
        } catch (...) {
            failClosed();
            return false;
        }
        // Optimistic local projection so playRange can immediately follow without waiting for the
        // coordinator terminal; the next snapshot publication overwrites with authoritative state.
        view_.playbackRangeIn = range.has_value() ? inFrame : -1;
        view_.playbackRangeOut = range.has_value() ? outFrame : -1;
        view_.playbackRangeLoop = range.has_value() && loop;
        view_.playbackRangePingPong = view_.playbackRangeLoop && pingPong;
        view_.playbackRangeLoopActive =
            view_.playing && view_.playbackRangeLoop && range.has_value();
        Q_EMIT owner_.stateChanged();
        return true;
    }

    // E3: flip the back-and-forth intent on the current loop range. Requires an active loop
    // range (both endpoints valid); submits loop=true with the flipped ping-pong flag so the
    // coordinator keeps the interval and only the walk mode changes.
    [[nodiscard]] bool togglePlaybackRangePingPong() {
        const qint64 inFrame = view_.playbackRangeIn;
        const qint64 outFrame = view_.playbackRangeOut;
        if (inFrame < 0 || outFrame < inFrame) {
            return false;
        }
        return setPlaybackRange(inFrame, outFrame, true, !view_.playbackRangePingPong);
    }

    // C-07: continuity is a coordinator side-channel; do not latch pendingCommand_ busy.
    [[nodiscard]] bool submitPlaybackContinuityPolicy(const int policyCode) {
        if (!onOwnerThread() || stopped_ || !snapshot_) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            return false;
        }
        try {
            return dependencies_.submit(
                       application::PlaybackCommand{application::SetPlaybackContinuityPolicyCommand{
                           .context = *context,
                           .policy = static_cast<domain::PlaybackContinuityPolicy>(policyCode),
                       }}) == application::PortSubmitResult::Accepted;
        } catch (...) {
            return false;
        }
    }

    [[nodiscard]] bool setPlaybackContinuityPolicy(const int policyCode) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        view_.playbackContinuityPolicy = policyCode;
        view_.playbackContinuityPolicyEffective = static_cast<int>(domain::resolveContinuityPolicy(
            static_cast<domain::PlaybackContinuityPolicy>(policyCode), 0U));
        desiredContinuityPolicy_ = policyCode;
        view_.playbackContinuityPolicyName = QString::fromLatin1(
            domain::playbackContinuityPolicyName(
                static_cast<domain::PlaybackContinuityPolicy>(policyCode))
                .data(),
            static_cast<qsizetype>(domain::playbackContinuityPolicyName(
                                       static_cast<domain::PlaybackContinuityPolicy>(policyCode))
                                       .size()));
        // Optimistic local projection like setPlaybackRange: the switch and the status rail must
        // move with the click, not wait for the coordinator's next snapshot publication.
        Q_EMIT owner_.stateChanged();
        return submitPlaybackContinuityPolicy(policyCode);
    }

    [[nodiscard]] bool setAlignmentMode(const int modeCode) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (modeCode < 0 || modeCode > 2) {
            return false;
        }
        const auto mode = static_cast<application::AlignmentMode>(modeCode);
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            return false;
        }
        try {
            return dependencies_.submit(
                       application::PlaybackCommand{application::SetAlignmentModeCommand{
                           .context = *context,
                           .mode = mode,
                       }}) == application::PortSubmitResult::Accepted;
        } catch (...) {
            return false;
        }
    }

    [[nodiscard]] bool applyComparisonPairFromEdge(const int preferenceValue,
                                                   const int pairPolicyCode) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (!snapshot_ || !snapshot_->validatedComparison) {
            return false;
        }
        std::optional<domain::ComparisonPair> pair;
        for (const QVariant& entry : view_.differenceEdges) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("preferenceValue")).toInt() != preferenceValue) {
                continue;
            }
            pair = domain::ComparisonPair{
                .first = static_cast<domain::SourceId>(
                    map.value(QStringLiteral("firstSourceId")).toULongLong()),
                .second = static_cast<domain::SourceId>(
                    map.value(QStringLiteral("secondSourceId")).toULongLong()),
            };
            break;
        }
        if (!pair.has_value() || !pair->isValid()) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            return false;
        }
        try {
            const bool accepted =
                dependencies_.submit(
                    application::PlaybackCommand{application::SetActiveComparisonPairCommand{
                        .context = *context,
                        .pair = pair,
                        .policy = static_cast<domain::DefaultPairPolicy>(pairPolicyCode),
                    }}) == application::PortSubmitResult::Accepted;
            if (accepted) {
                lastSubmittedCommandId_ = context->commandId.value();
            }
            return accepted;
        } catch (...) {
            return false;
        }
    }

    // D07: preferences store only DefaultPairPolicy. Applying a policy re-resolves the pair
    // without replaying a legacy A/B/C edge ordinal.
    [[nodiscard]] bool applyDefaultPairPolicy(const int policyCode) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (!snapshot_ || !snapshot_->validatedComparison) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            return false;
        }
        try {
            return dependencies_.submit(
                       application::PlaybackCommand{application::SetActiveComparisonPairCommand{
                           .context = *context,
                           .pair = std::nullopt,
                           .policy = static_cast<domain::DefaultPairPolicy>(policyCode),
                       }}) == application::PortSubmitResult::Accepted;
        } catch (...) {
            return false;
        }
    }

    [[nodiscard]] bool playRange(const qint64 inFrame, const qint64 outFrame) {
        if (inFrame < 0 || outFrame < inFrame) {
            return false;
        }
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || !(view_.canFirst || view_.totalFrames > 0U)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        try {
            if (dependencies_.submit(
                    application::PlaybackCommand{application::StartRangePlaybackCommand{
                        .context = *context,
                        .range =
                            application::PlaybackRange{
                                .inInclusive = domain::FrameId{inFrame},
                                .outInclusive = domain::FrameId{outFrame},
                            },
                        .loop = true,
                        // E3: a walk armed BEFORE range playback must survive the play
                        // entry - the StartRangePlayback command carries the same intent.
                        .pingPong = view_.playbackRangePingPong,
                        .speed = view_.playbackRate,
                    }}) != application::PortSubmitResult::Accepted) {
                return false;
            }
        } catch (...) {
            failClosed();
            return false;
        }
        view_.playbackRangeIn = inFrame;
        view_.playbackRangeOut = outFrame;
        view_.playbackRangeLoop = true;
        view_.playbackRangeLoopActive = true;
        Q_EMIT owner_.stateChanged();
        return true;
    }

    [[nodiscard]] bool stopRangeLoop() {
        const qint64 inFrame = view_.playbackRangeIn;
        const qint64 outFrame = view_.playbackRangeOut;
        if (inFrame >= 0 && outFrame >= inFrame) {
            if (!setPlaybackRange(inFrame, outFrame, false)) {
                return false;
            }
        }
        if (view_.playing) {
            return pause();
        }
        view_.playbackRangeLoopActive = false;
        Q_EMIT owner_.stateChanged();
        return true;
    }

    [[nodiscard]] bool togglePlayback() {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_) {
            return false;
        }
        return view_.playing ? pause() : play();
    }

    void refreshProjection() noexcept {
        refresh();
    }

    [[nodiscard]] bool
    waitForSourceDiskStatusIdle(const std::chrono::milliseconds timeout) noexcept {
        return sourceDiskStatusMailbox_->waitForIdle(timeout);
    }

    [[nodiscard]] QString frozenSourceIdentity(const QUrl& source) const {
        if (!source.isLocalFile()) {
            return canonicalSourceIdentity(source);
        }
        const QString key = QDir::cleanPath(source.toLocalFile()).toCaseFolded();
        const auto it = frozenIdentitiesByPath_.constFind(key);
        if (it != frozenIdentitiesByPath_.cend()) {
            return *it;
        }
        return canonicalSourceIdentity(source);
    }

    void clearCandidateSourceErrors() noexcept {
        if (!onOwnerThread() || stopped_) {
            return;
        }
        if (candidateSourceAErrorKey_.isEmpty() && candidateSourceBErrorKey_.isEmpty() &&
            candidateSourceCErrorKey_.isEmpty()) {
            return;
        }
        candidateSourceAErrorKey_.clear();
        candidateSourceBErrorKey_.clear();
        candidateSourceCErrorKey_.clear();
        publishProjection();
    }

    void stop() noexcept {
        if (stopped_) {
            return;
        }
        stopped_ = true;
        projectionTimer_.stop();
        jog_.cancel();
        jogPacingTimer_.stop();
        sourceDiskStatusPollTimer_.stop();
        sourceDiskStatusRefreshTimer_.stop();
        ++sourceDiskStatusGeneration_;
        sourceDiskStatusCheckPending_ = false;
        pendingCommand_.reset();
        pendingNavigationCommand_.reset();
        pendingTransportCommand_.reset();
        publishProjection();
    }

private:
    [[nodiscard]] bool onOwnerThread() const noexcept {
        return owner_.thread() == QThread::currentThread();
    }

    [[nodiscard]] std::vector<DecoderBackendState> decoderBackendStates() const noexcept {
        if (!dependencies_.decoderBackendStates) {
            return {};
        }
        try {
            return dependencies_.decoderBackendStates();
        } catch (...) {
            return {};
        }
    }

    void scheduleSourceDiskStatusRefresh() noexcept {
        try {
            if (stopped_ || !frozenComparison_ || sourceDiskStatusCheckPending_) {
                return;
            }
            if (sourceDiskStatusTimer_.isValid() &&
                !sourceDiskStatusTimer_.hasExpired(kSourceDiskStatusRefreshMilliseconds)) {
                const qint64 remaining =
                    kSourceDiskStatusRefreshMilliseconds - sourceDiskStatusTimer_.elapsed();
                sourceDiskStatusRefreshTimer_.start(
                    static_cast<int>(std::max<qint64>(1, remaining)));
                return;
            }
            sourceDiskStatusRefreshTimer_.stop();

            std::vector<SourceDiskStatusRequest> requests;
            requests.reserve(frozenComparison_->sources().size());
            for (const domain::ComparisonSource& source : frozenComparison_->sources()) {
                const QString path =
                    QString::fromStdWString(source.descriptor.normalizedPath.wstring());
                const auto& identity = source.descriptor.sourceIdentity;
                requests.push_back(SourceDiskStatusRequest{
                    .key = QDir::cleanPath(path).toCaseFolded(),
                    .path = path,
                    .expectedBytes = identity.has_value() ? identity->byteSize : 0U,
                    .expectedModifiedMilliseconds =
                        identity.has_value() ? identity->modifiedUtcMilliseconds : 0,
                    .hasExpectedIdentity = identity.has_value(),
                });
            }

            sourceDiskStatusCheckPending_ = true;
            sourceDiskStatusTimer_.restart();
            const std::uint64_t generation = ++sourceDiskStatusGeneration_;
            const std::shared_ptr<SourceDiskStatusMailbox> mailbox = sourceDiskStatusMailbox_;
            if (dependencies_.scheduleBackgroundTask) {
                auto state = std::make_shared<SourceDiskStatusTaskState>(
                    mailbox,
                    dependencies_.sourceFileMetadataProbe,
                    generation,
                    std::move(requests));
                // The injected scheduler owns its std::function copy. Clang's analyzer cannot
                // model that type-erased ownership transfer and reports the shared state as a
                // leak; component tests exercise queued, failed, and released task lifetimes.
                // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
                Dependencies::BackgroundTask task = [state = std::move(state)]() noexcept {
                    state->run();
                };
                dependencies_.scheduleBackgroundTask(std::move(task));
            } else {
                auto state = std::make_unique<SourceDiskStatusTaskState>(
                    mailbox,
                    dependencies_.sourceFileMetadataProbe,
                    generation,
                    std::move(requests));
                QThreadPool::globalInstance()->start(
                    [state = std::move(state)]() noexcept { state->run(); });
            }
            sourceDiskStatusPollTimer_.start();
        } catch (...) {
            sourceDiskStatusCheckPending_ = false;
            sourceDiskStatusPollTimer_.stop();
            if (frozenComparison_ && !stopped_) {
                sourceDiskStatusRefreshTimer_.start(
                    static_cast<int>(kSourceDiskStatusRefreshMilliseconds));
            }
        }
    }

    void consumeSourceDiskStatusCompletion() noexcept {
        const std::shared_ptr<const SourceDiskStatusCompletion> completion =
            sourceDiskStatusMailbox_->tryTake();
        if (!completion || completion->generation != sourceDiskStatusGeneration_) {
            return;
        }
        sourceDiskStatusCheckPending_ = false;
        sourceDiskStatusPollTimer_.stop();
        if (stopped_) {
            return;
        }
        if (!completion->results.has_value()) {
            scheduleSourceDiskStatusRefresh();
            return;
        }
        changedOnDiskByPath_.clear();
        for (const SourceDiskStatusResult& result : *completion->results) {
            changedOnDiskByPath_.insert(result.key, result.changedOnDisk);
        }
        publishProjection();
    }

    void refresh() noexcept {
        if (stopped_ || !onOwnerThread()) {
            return;
        }

        try {
            std::optional<application::CommandTerminal> completedForeground;
            bool clearCandidateErrors = false;
            const auto completedCommands = dependencies_.takeCompletedCommands();
            for (const application::CommandTerminal& terminal : completedCommands) {
                if (pendingCommand_.has_value() && terminal.context == *pendingCommand_) {
                    completedForeground = terminal;
                    clearCandidateErrors = pendingCommandClearsCandidateErrors_;
                    pendingCommand_.reset();
                    pendingCommandClearsCandidateErrors_ = false;
                }
                if (pendingNavigationCommand_.has_value() &&
                    terminal.context == *pendingNavigationCommand_) {
                    pendingNavigationCommand_.reset();
                }
                if (pendingTransportCommand_.has_value() &&
                    terminal.context == *pendingTransportCommand_) {
                    pendingTransportCommand_.reset();
                }
            }

            std::shared_ptr<const application::SessionSnapshot> snapshot = dependencies_.snapshot();
            if (!snapshot || !snapshot->isConsistent()) {
                failClosed();
                return;
            }
            snapshot_ = std::move(snapshot);
            if (snapshot_->validatedComparison != frozenComparison_) {
                // Invalidate even on a loading snapshot with no comparison. A later
                // comparison may reuse the address of the one we release here.
                sourceInfoCache_ = {};
                frozenComparison_ = snapshot_->validatedComparison;
                frozenIdentitiesByPath_.clear();
                changedOnDiskByPath_.clear();
                ++sourceDiskStatusGeneration_;
                sourceDiskStatusCheckPending_ = false;
                sourceDiskStatusPollTimer_.stop();
                sourceDiskStatusRefreshTimer_.stop();
                sourceDiskStatusTimer_.invalidate();
                if (frozenComparison_) {
                    for (const domain::ComparisonSource& source : frozenComparison_->sources()) {
                        const QString path =
                            QString::fromStdWString(source.descriptor.normalizedPath.wstring());
                        const QString key = QDir::cleanPath(path).toCaseFolded();
                        const auto& identity = source.descriptor.sourceIdentity;
                        if (identity.has_value()) {
                            frozenIdentitiesByPath_.insert(
                                key,
                                composeSourceIdentity(path,
                                                      static_cast<std::int64_t>(identity->byteSize),
                                                      identity->modifiedUtcMilliseconds));
                        } else {
                            frozenIdentitiesByPath_.insert(key, key);
                        }
                    }
                }
            }
            if (completedForeground.has_value() && clearCandidateErrors &&
                completedForeground->outcome == application::CommandOutcome::Succeeded) {
                candidateSourceAErrorKey_.clear();
                candidateSourceBErrorKey_.clear();
                candidateSourceCErrorKey_.clear();
            }
            publishProjection();
            // A session change, boundary or lost readiness must end an active jog even when no
            // pacing tick fires: the machine cancels itself when the direction can no longer
            // step (poll is a no-op while Idle).
            if (jog_.phase() != JogStateMachine::Phase::Idle) {
                jog_.poll(jogClockNow());
                if (jog_.phase() == JogStateMachine::Phase::Idle) {
                    jogPacingTimer_.stop();
                }
                syncJogProjection();
            }
            Q_EMIT owner_.snapshotRefreshed();
            for (const application::CommandTerminal& terminal : completedCommands) {
                Q_EMIT owner_.commandFinished(
                    terminal.context.commandId.value(),
                    terminal.context.sessionEpoch.value(),
                    static_cast<int>(terminal.outcome),
                    terminal.error ? QString::fromStdString(terminal.error->userMessageKey)
                                   : QString{});
            }
            if (completedForeground.has_value()) {
                const QString errorKey =
                    completedForeground->error.has_value()
                        ? QString::fromStdString(completedForeground->error->userMessageKey)
                        : QString{};
                Q_EMIT owner_.foregroundCommandFinished(
                    completedForeground->context.commandId.value(),
                    static_cast<int>(completedForeground->outcome),
                    errorKey);
            }
        } catch (...) {
            failClosed();
        }
    }

    void failClosed() noexcept {
        stopped_ = true;
        projectionTimer_.stop();
        telemetryTimer_.stop();
        jog_.cancel();
        jogPacingTimer_.stop();
        sourceDiskStatusPollTimer_.stop();
        sourceDiskStatusRefreshTimer_.stop();
        ++sourceDiskStatusGeneration_;
        sourceDiskStatusCheckPending_ = false;
        pendingCommand_.reset();
        pendingNavigationCommand_.reset();
        pendingTransportCommand_.reset();
        publishProjection();
    }

    // Rebuilds the comparison-derived projection cache. Inputs are the validated comparison
    // identity plus the per-source decoder backend states; a cache hit skips this entirely.
    void rebuildSourceInfoCache(const domain::ValidatedComparisonSet& comparison,
                                const std::vector<DecoderBackendState>& decoderBackends) {
        SourceInfoCache cache;
        cache.backends = decoderBackends;
        if (comparison.canonicalRate().has_value()) {
            cache.oneSecondStepFrames =
                std::clamp(qRound(comparison.canonicalRate()->displayFps()), 1, 1000);
        }
        // C-01: canonicalSourceIndex is the timeline master, not the Reference role.
        cache.canonicalSourceIndex = static_cast<int>(comparison.canonicalSourceId());
        if (comparison.referenceSourceId().has_value()) {
            cache.referenceSourceIndex = static_cast<int>(*comparison.referenceSourceId());
            cache.hasExplicitReference = true;
        } else {
            // Canonical fallback for existing referenceSourceIndex readers; the
            // explicit-GT fact stays false so GT-anchored actions can refuse.
            cache.referenceSourceIndex = cache.canonicalSourceIndex;
            cache.hasExplicitReference = false;
        }
        const domain::MediaDescriptor& canonical = comparison.canonicalDescriptor();
        cache.timingMode = timingModeName(canonical.timingConfidence);
        if (canonical.frameRate.has_value()) {
            cache.rationalFrameRate = QStringLiteral("%1/%2")
                                          .arg(canonical.frameRate->numerator())
                                          .arg(canonical.frameRate->denominator());
            cache.dropFrameTimecodeAvailable = supportsDropFrame(*canonical.frameRate);
        }
        for (const domain::ComparisonSource& source : comparison.sources()) {
            const QString sourcePath =
                QString::fromStdWString(source.descriptor.normalizedPath.wstring());
            cache.sourceUrls.push_back(QUrl::fromLocalFile(sourcePath));
            const QString filename = QFileInfo{sourcePath}.fileName();
            if (source.id == 0U) {
                cache.sourceAFilename = filename;
            } else if (source.id == 1U) {
                cache.sourceBFilename = filename;
            } else if (source.id == 2U) {
                cache.sourceCFilename = filename;
            }
            const domain::MediaDescriptor& descriptor = source.descriptor;
            const auto backend = std::find_if(decoderBackends.begin(),
                                              decoderBackends.end(),
                                              [&source](const DecoderBackendState& state) {
                                                  return state.sourceId == source.id;
                                              });
            const QString decodeBackend =
                backend == decoderBackends.end()
                    ? QStringLiteral("Initializing")
                    : (backend->d3d11Va ? QStringLiteral("D3D11VA") : QStringLiteral("Software"));
            const QString decodeFallbackReason =
                backend != decoderBackends.end() ? QString::fromStdString(backend->fallbackReason)
                                                 : QString{};
            const QString rate = descriptor.frameRate.has_value()
                                     ? QStringLiteral("%1/%2 fps")
                                           .arg(descriptor.frameRate->numerator())
                                           .arg(descriptor.frameRate->denominator())
                                     : QStringLiteral("VFR");
            cache.sourceMediaInfo.push_back(QVariantMap{
                {QStringLiteral("label"), sourceName(source.id)},
                {QStringLiteral("filename"), filename},
                {QStringLiteral("width"), descriptor.extent.width},
                {QStringLiteral("height"), descriptor.extent.height},
                {QStringLiteral("rotationDegrees"), descriptor.rotationDegrees},
                {QStringLiteral("sampleAspectNumerator"), descriptor.sampleAspectRatio.numerator},
                {QStringLiteral("sampleAspectDenominator"),
                 descriptor.sampleAspectRatio.denominator},
                {QStringLiteral("frameRate"), rate},
                {QStringLiteral("frameCount"), descriptor.frameCount.value},
                {QStringLiteral("timingMode"), timingModeName(descriptor.timingConfidence)},
                {QStringLiteral("codec"), QString::fromStdString(descriptor.codecId)},
                {QStringLiteral("pixelFormat"), QString::fromStdString(descriptor.pixelFormatId)},
                {QStringLiteral("bitDepth"), descriptor.bitDepth},
                {QStringLiteral("colorMatrix"), colorMatrixName(descriptor.colorMetadata.matrix)},
                {QStringLiteral("colorRange"), colorRangeName(descriptor.colorMetadata.range)},
                {QStringLiteral("decodeBackend"), decodeBackend},
                {QStringLiteral("decodeFallbackReason"), decodeFallbackReason},
                // D08: project timeline master and reference independently.
                {QStringLiteral("isTimelineMaster"), source.id == comparison.canonicalSourceId()},
                {QStringLiteral("isReference"), source.role == domain::ComparisonRole::kReference},
                {QStringLiteral("role"),
                 source.id == comparison.canonicalSourceId() &&
                         source.role == domain::ComparisonRole::kReference
                     ? QStringLiteral("TimelineMaster+Reference")
                     : (source.id == comparison.canonicalSourceId()
                            ? QStringLiteral("TimelineMaster")
                            : (source.role == domain::ComparisonRole::kReference
                                   ? QStringLiteral("Reference")
                                   : QStringLiteral("Prediction")))},
            });
        }
        cache.valid = true;
        sourceInfoCache_ = std::move(cache);
    }

    // Rebuilds the alignment-derived projection cache (statuses, timeline markers and
    // compatibility findings). The value-compared inputs are bounded UI-facing summaries, so
    // the cache check stays cheap while steady playback skips up to 256 marker maps per frame.
    void rebuildAlignmentViewCache(const application::SessionSnapshot& snapshot) {
        AlignmentViewCache cache;
        cache.estimates = snapshot.alignmentEstimates;
        cache.summaries = snapshot.sequenceAlignments;
        cache.anchors = snapshot.manualAlignmentAnchors;
        cache.findings = snapshot.compatibilityFindings;
        cache.automaticAlignmentPending = snapshot.automaticAlignmentPending;
        QVariantList& markers = cache.markers;
        QStringList estimateParts;
        for (const application::GlobalOffsetEstimate& estimate : snapshot.alignmentEstimates) {
            const QString currentSourceName = sourceName(estimate.sourceId);
            const QString signedOffset =
                QStringLiteral("%1%2")
                    .arg(estimate.bestOffset >= 0 ? QStringLiteral("+") : QString{})
                    .arg(estimate.bestOffset);
            const int confidence = qRound(estimate.confidence * 100.0F);
            if (estimate.autoApplicable) {
                const QString mode = snapshot.automaticAlignmentPending
                                         ? QStringLiteral("待确认偏移")
                                         : QStringLiteral("自动偏移");
                estimateParts.push_back(QStringLiteral("%1：%2 %3 帧（置信度 %4%）")
                                            .arg(currentSourceName, mode, signedOffset)
                                            .arg(confidence));
            } else {
                estimateParts.push_back(
                    QStringLiteral("%1：建议偏移 %2 帧（置信度 %3%，需人工复核）")
                        .arg(currentSourceName, signedOffset)
                        .arg(confidence));
            }
        }
        cache.estimateStatus = estimateParts.join(u'\n');
        QStringList sequenceParts;
        QVariantList additionalAnomalyMarkers;
        QVariantList lowConfidenceTimelineMarkers;
        for (const application::SequenceAlignmentSummary& result : snapshot.sequenceAlignments) {
            const QString currentSourceName = sourceName(result.sourceId);
            QStringList anomalyParts;
            const auto anomalyCount = std::max(result.anomalyCount, result.anomalies.size());
            cache.markerOverflowCount += anomalyCount - result.anomalies.size();
            for (const application::SequenceAlignmentAnomaly& anomaly : result.anomalies) {
                QString kind;
                QString label;
                switch (anomaly.kind) {
                case application::SequenceAlignmentAnomalyKind::TargetFrameMissing:
                    kind = QStringLiteral("missing");
                    label = QStringLiteral("缺失");
                    break;
                case application::SequenceAlignmentAnomalyKind::TargetFrameExtra:
                    kind = QStringLiteral("extra");
                    label = QStringLiteral("多余");
                    break;
                case application::SequenceAlignmentAnomalyKind::TargetFrameDuplicate:
                    kind = QStringLiteral("duplicate");
                    label = QStringLiteral("重复");
                    break;
                }
                const std::optional<domain::FrameId> position = anomaly.canonicalFrameId.has_value()
                                                                    ? anomaly.canonicalFrameId
                                                                    : anomaly.sourceFrameId;
                const bool inSummary = anomalyParts.size() < kAnomalySummaryLimit;
                if (position.has_value()) {
                    // Keep room for the other sources' summaries, review segments and user anchors.
                    appendTimelineMarker(inSummary ? markers : additionalAnomalyMarkers,
                                         cache.markerOverflowCount,
                                         *position,
                                         kind,
                                         currentSourceName);
                }
                if (inSummary) {
                    anomalyParts.push_back(
                        position.has_value()
                            ? QStringLiteral("第 %1 帧%2").arg(position->value() + 1).arg(label)
                            : label);
                }
            }
            const QString mode = snapshot.automaticAlignmentPending
                                     ? QStringLiteral("序列映射待确认")
                                     : (result.autoApplicable ? QStringLiteral("已按序列映射")
                                                              : QStringLiteral("建议按序列映射"));
            qsizetype reviewSegments = 0;
            qsizetype rejectedSegments = 0;
            for (const application::SequenceAlignmentSegment& segment : result.segments) {
                if (segment.state == application::AlignmentSegmentState::Accepted) {
                    continue;
                }
                const bool rejected = segment.state == application::AlignmentSegmentState::Rejected;
                if (rejected) {
                    ++rejectedSegments;
                } else {
                    ++reviewSegments;
                }
                appendTimelineMarker(markers,
                                     cache.markerOverflowCount,
                                     segment.firstCanonicalFrame,
                                     rejected ? QStringLiteral("rejected-segment")
                                              : QStringLiteral("review-segment"),
                                     currentSourceName,
                                     qRound(segment.p10Confidence * 100.0F));
            }
            QString segmentStatus;
            if (reviewSegments > 0 || rejectedSegments > 0) {
                segmentStatus = QStringLiteral("，%1 个区间待复核，%2 个区间已拒绝")
                                    .arg(reviewSegments)
                                    .arg(rejectedSegments);
            }
            QString anomalyStatus = anomalyCount == 0U ? QStringLiteral("无局部异常")
                                                       : anomalyParts.join(QStringLiteral("、"));
            if (anomalyCount > static_cast<std::size_t>(anomalyParts.size())) {
                if (!anomalyStatus.isEmpty()) {
                    anomalyStatus += QStringLiteral("，");
                }
                anomalyStatus += QStringLiteral("共 %1 处异常").arg(anomalyCount);
            }
            sequenceParts.push_back(QStringLiteral("%1：%2，置信度 %3%，%4%5")
                                        .arg(currentSourceName, mode)
                                        .arg(qRound(result.confidence * 100.0F))
                                        .arg(anomalyStatus, segmentStatus));
            for (const application::SequenceAlignmentLowConfidenceRun& run :
                 result.lowConfidenceRuns) {
                appendTimelineMarker(lowConfidenceTimelineMarkers,
                                     cache.markerOverflowCount,
                                     run.firstCanonicalFrame,
                                     QStringLiteral("low-confidence"),
                                     currentSourceName,
                                     qRound(run.minimumConfidence * 100.0F));
            }
        }
        cache.sequenceStatus = sequenceParts.join(u'\n');
        QStringList anchorParts;
        for (const application::SourceAlignmentAnchors& sourceAnchors :
             snapshot.manualAlignmentAnchors) {
            const QString currentSourceName = sourceName(sourceAnchors.sourceId);
            QStringList pairs;
            for (const application::ManualAlignmentAnchor& anchor : sourceAnchors.anchors) {
                pairs.push_back(QStringLiteral("%1↔%2")
                                    .arg(anchor.canonicalFrameId.value() + 1)
                                    .arg(anchor.sourceFrameId.value() + 1));
                appendTimelineMarker(markers,
                                     cache.markerOverflowCount,
                                     anchor.canonicalFrameId,
                                     QStringLiteral("anchor"),
                                     currentSourceName);
            }
            anchorParts.push_back(QStringLiteral("%1：手动锚点 %2")
                                      .arg(currentSourceName, pairs.join(QStringLiteral("、"))));
        }
        cache.anchorStatus = anchorParts.join(u'\n');
        cache.manualAnchorActive = !snapshot.manualAlignmentAnchors.empty();
        for (const auto* deferred : {&additionalAnomalyMarkers, &lowConfidenceTimelineMarkers}) {
            const auto room = kMaximumAlignmentTimelineMarkers - markers.size();
            const auto count = std::min(room, deferred->size());
            cache.markerOverflowCount += static_cast<qulonglong>(deferred->size() - count);
            markers.append(deferred->first(count));
        }
        for (const application::CompatibilityFindingView& finding :
             snapshot.compatibilityFindings) {
            QVariantList sourceIds;
            sourceIds.reserve(static_cast<qsizetype>(finding.sources.size()));
            for (const domain::SourceId sourceId : finding.sources) {
                sourceIds.push_back(QVariant::fromValue<qulonglong>(sourceId));
            }
            const std::string_view stableCode = domain::stableId(finding.code);
            cache.compatibilityFindings.push_back(QVariantMap{
                {QStringLiteral("severity"), static_cast<int>(finding.severity)},
                {QStringLiteral("code"),
                 QString::fromLatin1(stableCode.data(), static_cast<qsizetype>(stableCode.size()))},
                {QStringLiteral("sources"), sourceIds},
            });
        }
        cache.valid = true;
        alignmentViewCache_ = std::move(cache);
    }

    // View assembly allocates Qt strings; callers are noexcept and Qt terminates on OOM.
    void publishProjection() noexcept { // NOLINT(bugprone-exception-escape)
        ReviewView next;
        next.sourceAErrorKey = candidateSourceAErrorKey_;
        next.sourceBErrorKey = candidateSourceBErrorKey_;
        next.sourceCErrorKey = candidateSourceCErrorKey_;
        if (snapshot_) {
            next.displayState = mapDisplayState(snapshot_->sessionState);
            next.graphicsReady = snapshot_->graphicsReady && !stopped_;
            next.currentFrame = snapshot_->displayedFrame.has_value()
                                    ? static_cast<qint64>(snapshot_->displayedFrame->value())
                                    : -1;
            next.totalFrames = static_cast<qulonglong>(snapshot_->canonicalFrameCount);
            if (snapshot_->validatedComparison) {
                const std::vector<DecoderBackendState> decoderBackends = decoderBackendStates();
                if (!sourceInfoCache_.valid || sourceInfoCache_.backends != decoderBackends) {
                    rebuildSourceInfoCache(*snapshot_->validatedComparison, decoderBackends);
                }
                // A cache hit hands the view implicitly shared copies of the stored lists, so
                // steady playback skips all per-source QVariantMap construction below.
                next.canonicalSourceIndex = sourceInfoCache_.canonicalSourceIndex;
                next.referenceSourceIndex = sourceInfoCache_.referenceSourceIndex;
                next.hasExplicitReference = sourceInfoCache_.hasExplicitReference;
                next.timingMode = sourceInfoCache_.timingMode;
                next.rationalFrameRate = sourceInfoCache_.rationalFrameRate;
                next.dropFrameTimecodeAvailable = sourceInfoCache_.dropFrameTimecodeAvailable;
                next.oneSecondStepFrames = sourceInfoCache_.oneSecondStepFrames;
                next.sourceAFilename = sourceInfoCache_.sourceAFilename;
                next.sourceBFilename = sourceInfoCache_.sourceBFilename;
                next.sourceCFilename = sourceInfoCache_.sourceCFilename;
                next.sourceUrls = sourceInfoCache_.sourceUrls;
                next.sourceMediaInfo = sourceInfoCache_.sourceMediaInfo;
            }
            if (next.currentFrame >= 0) {
                next.currentTimecode = timecodeForFrame(next.currentFrame, false);
                if (snapshot_->canonicalTimeline.has_value()) {
                    auto converted = domain::canonicalFrameStartTime(
                        *snapshot_->canonicalTimeline,
                        domain::FrameId{static_cast<std::int64_t>(next.currentFrame)});
                    if (converted) {
                        next.currentMediaTime = converted.value().microseconds();
                    }
                }
            }
            next.playing = snapshot_->playbackState == domain::PlaybackState::kPlaying ||
                           snapshot_->playbackState == domain::PlaybackState::kBuffering;
            next.playbackRate = snapshot_->playbackSpeed;
            next.playbackRangeIn = snapshot_->playbackRangeIn.has_value()
                                       ? static_cast<qint64>(snapshot_->playbackRangeIn->value())
                                       : -1;
            next.playbackRangeOut = snapshot_->playbackRangeOut.has_value()
                                        ? static_cast<qint64>(snapshot_->playbackRangeOut->value())
                                        : -1;
            next.playbackRangeLoop = snapshot_->playbackRangeLoop;
            next.playbackRangeLoopActive = snapshot_->playbackRangeLoopActive;
            next.playbackRangePingPong = snapshot_->playbackRangePingPong;
            next.alignmentRequired = snapshot_->alignmentRequired;
            next.automaticAlignmentPending = snapshot_->automaticAlignmentPending;
            next.canConfirmAutomaticAlignment = snapshot_->canConfirmAutomaticAlignment;
            next.canUndoAutomaticAlignment = snapshot_->canUndoAutomaticAlignment;
            next.alignmentAnalysisRunning = snapshot_->alignmentAnalysisJobId.has_value();
            if (next.alignmentAnalysisRunning) {
                const qulonglong completed = snapshot_->alignmentAnalysisCompletedUnits;
                const qulonglong total = snapshot_->alignmentAnalysisWork.totalUnits;
                next.alignmentAnalysisProgress =
                    total == 0U ? 0.0 : static_cast<qreal>(completed) / static_cast<qreal>(total);
                if (total == 0U || !snapshot_->alignmentAnalysisPhase.has_value()) {
                    next.alignmentAnalysisStatus = QStringLiteral("正在准备对齐分析…");
                } else {
                    const QString phase =
                        *snapshot_->alignmentAnalysisPhase ==
                                application::AlignmentAnalysisPhase::CollectingSignatures
                            ? QStringLiteral("正在采集帧特征")
                            : QStringLiteral("正在计算对齐");
                    next.alignmentAnalysisStatus = QStringLiteral("%1 %2%").arg(phase).arg(
                        qRound(next.alignmentAnalysisProgress * 100.0));
                }
            }

            QStringList mappingParts;
            for (const application::PresentedSourceState& source : snapshot_->presentedSources) {
                const bool missing = source.matchKind == application::FrameMatchKind::Missing;
                if (source.sourceId == 0U) {
                    next.sourceAMissing = missing;
                } else if (source.sourceId == 1U) {
                    next.sourceBMissing = missing;
                } else if (source.sourceId == 2U) {
                    next.sourceCMissing = missing;
                }
                const QString detail = frameMappingDetail(source, next.currentFrame);
                if (!detail.isEmpty()) {
                    mappingParts.push_back(detail);
                }
                if (source.matchKind == application::FrameMatchKind::AutoAligned) {
                    next.autoAlignmentActive = true;
                }
            }
            next.frameMappingStatus = mappingParts.join(u'\n');
            if (!alignmentViewCache_.valid ||
                alignmentViewCache_.estimates != snapshot_->alignmentEstimates ||
                alignmentViewCache_.summaries != snapshot_->sequenceAlignments ||
                alignmentViewCache_.anchors != snapshot_->manualAlignmentAnchors ||
                alignmentViewCache_.findings != snapshot_->compatibilityFindings ||
                alignmentViewCache_.automaticAlignmentPending !=
                    snapshot_->automaticAlignmentPending) {
                rebuildAlignmentViewCache(*snapshot_);
            }
            next.alignmentEstimateStatus = alignmentViewCache_.estimateStatus;
            next.sequenceAlignmentStatus = alignmentViewCache_.sequenceStatus;
            next.manualAnchorStatus = alignmentViewCache_.anchorStatus;
            next.manualAnchorActive = alignmentViewCache_.manualAnchorActive;
            next.alignmentTimelineMarkers = alignmentViewCache_.markers;
            next.alignmentTimelineMarkerOverflowCount = alignmentViewCache_.markerOverflowCount;
            next.compatibilityFindings = alignmentViewCache_.compatibilityFindings;

            if (snapshot_->lastError.has_value()) {
                const QString key = QString::fromStdString(snapshot_->lastError->userMessageKey);
                next.lastErrorTechnicalDetail =
                    QString::fromStdString(snapshot_->lastError->technicalDetail);
                const std::optional<domain::SourceId> errorSource = snapshot_->lastError->source;
                if (errorSource.has_value() && *errorSource == 0U) {
                    if (next.sourceAErrorKey.isEmpty()) {
                        next.sourceAErrorKey = key;
                    }
                } else if (errorSource.has_value() && *errorSource == 1U) {
                    if (next.sourceBErrorKey.isEmpty()) {
                        next.sourceBErrorKey = key;
                    }
                } else if (errorSource.has_value() && *errorSource == 2U) {
                    if (next.sourceCErrorKey.isEmpty()) {
                        next.sourceCErrorKey = key;
                    }
                } else {
                    next.pairErrorKey = key;
                }
            }
        }

        scheduleSourceDiskStatusRefresh();

        std::vector<SourceListRow> sourceRows;
        if (snapshot_) {
            sourceRows.reserve(snapshot_->sources.size());
            // Same-named sources stay distinguishable by appending each parent folder to
            // the filename; unique names keep the compact filename-only label.
            std::vector<QString> rowFilenames;
            rowFilenames.reserve(snapshot_->sources.size());
            for (const application::SessionSourceView& source : snapshot_->sources) {
                rowFilenames.push_back(QString::fromStdString(source.displayName));
            }
            for (const application::SessionSourceView& source : snapshot_->sources) {
                const auto presented =
                    std::find_if(snapshot_->presentedSources.begin(),
                                 snapshot_->presentedSources.end(),
                                 [&source](const application::PresentedSourceState& value) {
                                     return value.sourceId == source.sourceId;
                                 });
                QString errorKey;
                if (source.sourceId == 0U) {
                    errorKey = next.sourceAErrorKey;
                } else if (source.sourceId == 1U) {
                    errorKey = next.sourceBErrorKey;
                } else if (source.sourceId == 2U) {
                    errorKey = next.sourceCErrorKey;
                }
                SourceListRow row{
                    .sourceId = source.sourceId,
                    .role = static_cast<int>(source.role),
                    .filename = QString::fromStdString(source.displayName),
                    .errorKey = std::move(errorKey),
                };
                if (snapshot_->validatedComparison) {
                    const auto sourceDescriptor =
                        std::find_if(snapshot_->validatedComparison->sources().begin(),
                                     snapshot_->validatedComparison->sources().end(),
                                     [&source](const domain::ComparisonSource& value) {
                                         return value.id == source.sourceId;
                                     });
                    if (sourceDescriptor != snapshot_->validatedComparison->sources().end()) {
                        const QString path = QString::fromStdWString(
                            sourceDescriptor->descriptor.normalizedPath.wstring());
                        const QString frozenKey = QDir::cleanPath(path).toCaseFolded();
                        const auto frozenIt = frozenIdentitiesByPath_.constFind(frozenKey);
                        if (frozenIt != frozenIdentitiesByPath_.cend()) {
                            row.sourceIdentity = *frozenIt;
                        } else {
                            // A validated descriptor normally has a frozen identity. Keep the
                            // projection filesystem-free when an incomplete adapter omits it.
                            row.sourceIdentity = QDir::cleanPath(path).toCaseFolded();
                        }
                        row.fullPath = path;
                        const auto changedOnDisk = changedOnDiskByPath_.constFind(frozenKey);
                        if (changedOnDisk != changedOnDiskByPath_.cend()) {
                            row.changedOnDisk = *changedOnDisk;
                            next.anySourceChangedOnDisk =
                                next.anySourceChangedOnDisk || row.changedOnDisk;
                        }
                    }
                    const QString displayName = QString::fromStdString(source.displayName);
                    const std::size_t duplicateCount = std::count_if(
                        rowFilenames.cbegin(),
                        rowFilenames.cend(),
                        [&displayName](const QString& value) {
                            return value.compare(displayName, Qt::CaseInsensitive) == 0;
                        });
                    if (duplicateCount > 1U) {
                        const QFileInfo info{row.fullPath};
                        row.parentLabel = info.dir().dirName();
                    }
                }
                if (presented != snapshot_->presentedSources.end()) {
                    row.currentSourceFrame =
                        presented->sourceFrameId.has_value()
                            ? std::optional<qint64>{presented->sourceFrameId->value()}
                            : std::nullopt;
                    row.matchKind = static_cast<int>(presented->matchKind);
                    row.confidence = presented->alignmentConfidence;
                    row.missing = !presented->sourceFrameId.has_value();
                    row.missingReason = presented->missingReason.has_value()
                                            ? static_cast<int>(*presented->missingReason)
                                            : -1;
                    if (presented->matchKind == application::FrameMatchKind::GlobalOffset &&
                        presented->sourceFrameId.has_value() && next.currentFrame >= 0) {
                        row.manualOffset = presented->sourceFrameId->value() - next.currentFrame;
                    }
                }
                sourceRows.push_back(std::move(row));
            }
            // Per-slot hover/label extras: keep slot order (A/B/C) stable regardless of
            // which sources survived validation.
            next.sourceParentLabels.clear();
            next.sourceFullPaths.clear();
            for (const SourceListRow& row : sourceRows) {
                next.sourceParentLabels.push_back(row.parentLabel);
                next.sourceFullPaths.push_back(row.fullPath);
            }
        }
        for (std::size_t first = 0U; first < sourceRows.size(); ++first) {
            for (std::size_t second = first + 1U; second < sourceRows.size(); ++second) {
                const auto presentedFor = [this](const domain::SourceId sourceId)
                    -> const application::PresentedSourceState* {
                    if (!snapshot_) {
                        return nullptr;
                    }
                    const auto it =
                        std::find_if(snapshot_->presentedSources.begin(),
                                     snapshot_->presentedSources.end(),
                                     [sourceId](const application::PresentedSourceState& source) {
                                         return source.sourceId == sourceId;
                                     });
                    return it == snapshot_->presentedSources.end() ? nullptr : &*it;
                };
                const auto* const firstPresented = presentedFor(sourceRows[first].sourceId);
                const auto* const secondPresented = presentedFor(sourceRows[second].sourceId);
                const int preferenceValue = first == 0U && second == 1U ? 0 : (first == 0U ? 1 : 2);
                const application::ComparisonExactnessDimensions dimensions =
                    snapshot_
                        ? application::comparisonExactnessDimensions(
                              *snapshot_, sourceRows[first].sourceId, sourceRows[second].sourceId)
                        : application::ComparisonExactnessDimensions{};
                const bool hasReference =
                    std::any_of(sourceRows.begin(), sourceRows.end(), [](const SourceListRow& r) {
                        return r.role == static_cast<int>(domain::ComparisonRole::kReference);
                    });
                const bool firstIsRef =
                    sourceRows[first].role == static_cast<int>(domain::ComparisonRole::kReference);
                const bool secondIsRef =
                    sourceRows[second].role == static_cast<int>(domain::ComparisonRole::kReference);
                const bool isCandidateOnly = hasReference && !firstIsRef && !secondIsRef;
                const bool isReferenceDiff = firstIsRef || secondIsRef;
                const QString baseLabel =
                    QStringLiteral("%1 ↔ %2").arg(sourceName(sourceRows[first].sourceId),
                                                  sourceName(sourceRows[second].sourceId));
                // V02: the pair selector must name the two real files, not the A/B/C session
                // letters - the letters are slot labels, not file identity. Same-name sources
                // keep the parent-folder disambiguation the source chips already use.
                const auto rowDisplayName = [](const SourceListRow& row) {
                    return row.parentLabel.isEmpty()
                               ? row.filename
                               : QStringLiteral("%1 (%2)").arg(row.filename, row.parentLabel);
                };
                const QString firstName = rowDisplayName(sourceRows[first]);
                const QString secondName = rowDisplayName(sourceRows[second]);
                const QString pairLabel = QStringLiteral("%1 ↔ %2").arg(firstName, secondName);
                const QString displayLabel =
                    isCandidateOnly ? QStringLiteral("%1 (候选差异)").arg(baseLabel) : baseLabel;
                const QString roleDescription =
                    isCandidateOnly ? QStringLiteral("候选差异，不代表质量优劣")
                                    : (isReferenceDiff ? QStringLiteral("参考对比") : QString());
                next.differenceEdges.push_back(QVariantMap{
                    {QStringLiteral("label"), baseLabel},
                    {QStringLiteral("pairLabel"), pairLabel},
                    {QStringLiteral("firstSourceName"), firstName},
                    {QStringLiteral("secondSourceName"), secondName},
                    {QStringLiteral("displayLabel"), displayLabel},
                    {QStringLiteral("isCandidateOnlyDifference"), isCandidateOnly},
                    {QStringLiteral("isReferenceDifference"), isReferenceDiff},
                    {QStringLiteral("roleDescription"), roleDescription},
                    {QStringLiteral("preferenceValue"), preferenceValue},
                    {QStringLiteral("firstSourceId"),
                     QVariant::fromValue<qulonglong>(sourceRows[first].sourceId)},
                    {QStringLiteral("secondSourceId"),
                     QVariant::fromValue<qulonglong>(sourceRows[second].sourceId)},
                    {QStringLiteral("exactness"),
                     static_cast<int>(
                         snapshot_ ? application::comparisonExactness(*snapshot_,
                                                                      sourceRows[first].sourceId,
                                                                      sourceRows[second].sourceId)
                                   : application::ComparisonExactness::Unavailable)},
                    // T6: every inexactness dimension is projected independently so the
                    // view can present them side by side instead of only the top enum.
                    {QStringLiteral("dimensionsAvailable"), dimensions.available ? 1 : 0},
                    {QStringLiteral("temporalExact"), dimensions.temporalExact ? 1 : 0},
                    {QStringLiteral("spatialExact"), dimensions.spatialExact ? 1 : 0},
                    {QStringLiteral("pixelExact"), dimensions.pixelExact ? 1 : 0},
                    {QStringLiteral("firstSourceFrame"),
                     sourceRows[first].currentSourceFrame.value_or(-1)},
                    {QStringLiteral("secondSourceFrame"),
                     sourceRows[second].currentSourceFrame.value_or(-1)},
                    {QStringLiteral("firstPresentationTimeUs"),
                     firstPresented && firstPresented->sourceFrameId.has_value()
                         ? firstPresented->presentationTime.microseconds()
                         : 0},
                    {QStringLiteral("secondPresentationTimeUs"),
                     secondPresented && secondPresented->sourceFrameId.has_value()
                         ? secondPresented->presentationTime.microseconds()
                         : 0},
                    {QStringLiteral("inexactReason"),
                     QString::fromStdString(dimensions.inexactReason)},
                    {QStringLiteral("primarySlot"), static_cast<int>(first)},
                    {QStringLiteral("secondarySlot"), static_cast<int>(second)},
                    {QStringLiteral("aligned"), dimensions.available ? 1 : 0},
                    {QStringLiteral("primaryFrame"),
                     sourceRows[first].currentSourceFrame.value_or(-1)},
                    {QStringLiteral("secondaryFrame"),
                     sourceRows[second].currentSourceFrame.value_or(-1)},
                    {QStringLiteral("primaryPtsMs"),
                     firstPresented && firstPresented->sourceFrameId.has_value()
                         ? static_cast<double>(firstPresented->presentationTime.microseconds()) /
                               1000.0
                         : 0.0},
                    {QStringLiteral("secondaryPtsMs"),
                     secondPresented && secondPresented->sourceFrameId.has_value()
                         ? static_cast<double>(secondPresented->presentationTime.microseconds()) /
                               1000.0
                         : 0.0},
                    {QStringLiteral("deltaMs"),
                     (secondPresented && secondPresented->sourceFrameId.has_value()
                          ? static_cast<double>(secondPresented->presentationTime.microseconds()) /
                                1000.0
                          : 0.0) -
                         (firstPresented && firstPresented->sourceFrameId.has_value()
                              ? static_cast<double>(
                                    firstPresented->presentationTime.microseconds()) /
                                    1000.0
                              : 0.0)},
                });
            }
        }
        // C-02/C-07: project session pair + continuity policy into the view model.
        if (snapshot_ && snapshot_->activeComparisonPair.has_value() &&
            snapshot_->validatedComparison) {
            const auto ordinal = domain::comparisonPairEdgeOrdinal(
                snapshot_->validatedComparison->sources(), *snapshot_->activeComparisonPair);
            if (ordinal.has_value()) {
                next.effectiveDifferenceEdge = static_cast<int>(*ordinal);
            }
        }
        if (next.effectiveDifferenceEdge >= 0 &&
            next.effectiveDifferenceEdge < static_cast<int>(next.differenceEdges.size())) {
            const QVariantMap edgeMap = next.differenceEdges[next.effectiveDifferenceEdge].toMap();
            next.currentInexactReason = edgeMap.value(QStringLiteral("inexactReason")).toString();
            next.activePairTimeInfo = edgeMap;
        } else {
            next.currentInexactReason.clear();
            next.activePairTimeInfo.clear();
        }
        if (snapshot_) {
            next.alignmentMode = static_cast<int>(snapshot_->alignmentMode);
            switch (snapshot_->alignmentMode) {
            case application::AlignmentMode::FrameIndex:
                next.alignmentModeName = QStringLiteral("按帧号 (1:1)");
                break;
            case application::AlignmentMode::Timestamp:
                next.alignmentModeName = QStringLiteral("按时间 (PTS)");
                break;
            case application::AlignmentMode::ManualAnchor:
                next.alignmentModeName = QStringLiteral("人工锚点");
                break;
            }
            next.playbackContinuityPolicy = static_cast<int>(snapshot_->playbackContinuityPolicy);
            next.playbackContinuityPolicyEffective =
                static_cast<int>(snapshot_->playbackContinuityPolicyEffective);
            next.playbackContinuityPolicyName = QString::fromLatin1(
                domain::playbackContinuityPolicyName(snapshot_->playbackContinuityPolicyEffective)
                    .data(),
                static_cast<qsizetype>(domain::playbackContinuityPolicyName(
                                           snapshot_->playbackContinuityPolicyEffective)
                                           .size()));
            next.playbackSkippedFrameSets =
                static_cast<qulonglong>(snapshot_->playbackSkippedFrameSets);
            next.playbackRunSkippedFrameSets =
                static_cast<qulonglong>(snapshot_->playbackRunSkippedFrameSets);
            next.playbackRunPresentedFrames =
                static_cast<qulonglong>(snapshot_->playbackRunPresentedFrames);
            next.playbackTargetRate = static_cast<qreal>(snapshot_->playbackTargetRate);
            next.playbackPresentationRate = static_cast<qreal>(snapshot_->playbackPresentationRate);
            next.playbackLagMicroseconds = static_cast<qint64>(snapshot_->playbackLagMicroseconds);
            next.playbackCatchingUp = snapshot_->playbackCatchingUp;
        }
        next.sourceCount = static_cast<int>(sourceRows.size());
        sourceModel_.setRows(std::move(sourceRows));

        next.busy = pendingCommand_.has_value() && !stopped_;
        next.framePending = !stopped_ && (pendingNavigationCommand_.has_value() ||
                                          (snapshot_ && snapshot_->requestedFrame.has_value() &&
                                           snapshot_->requestedFrame != snapshot_->displayedFrame));
        const bool transportPending = pendingTransportCommand_.has_value();
        const bool playbackDraining =
            snapshot_ && !next.playing && snapshot_->requestedFrame.has_value();
        const bool playbackBlocksCommands = next.playing || playbackDraining || transportPending;
        next.canOpen = next.graphicsReady && !next.busy && !playbackBlocksCommands;
        // Navigation stays available while playing or while an earlier navigation is in flight:
        // the coordinator pauses playback on the first frame step and coalesces rapid presses
        // onto the newest target (USERPLAN 3.1/6.2). Opens remain gated by transport activity.
        const bool canNavigate = next.graphicsReady && !next.busy &&
                                 next.displayState == ReviewDisplayState::Ready &&
                                 next.totalFrames != 0U;
        next.canFirst = canNavigate;
        next.canLast = canNavigate;
        next.canPrevious = canNavigate && next.currentFrame > 0;
        // Navigation is allowed up to the newest requested target, not only the last displayed
        // frame, so a burst of +1 presses that has been queued but not yet presented does not
        // repeatedly submit boundary commands once the displayed frame nears the end
        // (USERPLAN 3.1).
        // failClosed() reaches this projection with no snapshot ever assigned, so the target
        // lookup has to survive a null snapshot instead of dereferencing one.
        const std::optional<domain::FrameId> navigationTarget =
            snapshot_ ? (snapshot_->requestedFrame.has_value() ? snapshot_->requestedFrame
                                                               : snapshot_->displayedFrame)
                      : std::nullopt;
        const qint64 navigationBase = navigationTarget.has_value() ? navigationTarget->value() : -1;
        next.canNext = canNavigate && navigationBase >= 0 &&
                       static_cast<qulonglong>(navigationBase) + 1U < next.totalFrames;
        next.canPlay = next.graphicsReady && !next.busy && !playbackBlocksCommands &&
                       next.displayState == ReviewDisplayState::Ready && next.currentFrame >= 0 &&
                       next.totalFrames > 1U;
        next.canPause = !next.busy && !transportPending && next.playing;

        const bool changed = !(next == view_);
        const bool frameStateChanged = !next.sameFrameState(view_);
        // Playback telemetry rides its own throttled playbackTelemetryChanged notification; a
        // per-frame counter change must not widen a frame advance into the broad stateChanged
        // fan-out (which re-evaluates every controller binding, including timeline markers).
        const bool telemetryChanged =
            next.playbackSkippedFrameSets != view_.playbackSkippedFrameSets ||
            next.playbackRunSkippedFrameSets != view_.playbackRunSkippedFrameSets ||
            next.playbackRunPresentedFrames != view_.playbackRunPresentedFrames ||
            next.playbackTargetRate != view_.playbackTargetRate ||
            next.playbackPresentationRate != view_.playbackPresentationRate ||
            next.playbackLagMicroseconds != view_.playbackLagMicroseconds ||
            next.playbackCatchingUp != view_.playbackCatchingUp;
        // Broad state only when something outside the frame-scoped and telemetry groups
        // differs. The normalization must run for every changed projection: short-circuiting
        // it when no frame state changed would let a telemetry-only update (a rate estimate
        // moving on an unchanged frame) widen into stateChanged.
        const bool otherStateChanged = changed && [&] {
            ReviewView normalized = next;
            normalized.currentFrame = view_.currentFrame;
            normalized.sourceAMissing = view_.sourceAMissing;
            normalized.sourceBMissing = view_.sourceBMissing;
            normalized.sourceCMissing = view_.sourceCMissing;
            normalized.frameMappingStatus = view_.frameMappingStatus;
            normalized.autoAlignmentActive = view_.autoAlignmentActive;
            normalized.differenceEdges = view_.differenceEdges;
            // The selected edge also exposes its per-frame timing and exactness to QML.
            normalized.activePairTimeInfo = view_.activePairTimeInfo;
            normalized.currentInexactReason = view_.currentInexactReason;
            normalized.canPrevious = view_.canPrevious;
            normalized.canNext = view_.canNext;
            // Timecode/media time are derived from the frame
            // position and canonical timeline, so they are
            // frame-scoped state: their change must not widen a
            // frame-only advance into a broad notification.
            normalized.currentTimecode = view_.currentTimecode;
            normalized.currentMediaTime = view_.currentMediaTime;
            // Playback telemetry has the same frame-scoped
            // treatment for the same reason: it notifies through
            // playbackTelemetryChanged instead.
            normalized.playbackSkippedFrameSets = view_.playbackSkippedFrameSets;
            normalized.playbackRunSkippedFrameSets = view_.playbackRunSkippedFrameSets;
            normalized.playbackRunPresentedFrames = view_.playbackRunPresentedFrames;
            normalized.playbackTargetRate = view_.playbackTargetRate;
            normalized.playbackPresentationRate = view_.playbackPresentationRate;
            normalized.playbackLagMicroseconds = view_.playbackLagMicroseconds;
            normalized.playbackCatchingUp = view_.playbackCatchingUp;
            return !(normalized == view_);
        }();
        if (changed) {
            view_ = std::move(next);
        }
        if (otherStateChanged) {
            Q_EMIT owner_.stateChanged();
        }
        if (frameStateChanged) {
            Q_EMIT owner_.frameStateChanged();
        }
        if (telemetryChanged) {
            maybeEmitPlaybackTelemetry();
        }
    }

    // Throttles playbackTelemetryChanged while playing. Immediate exceptions: any update
    // while paused or stepping, a new skipped FrameSet in the current run, the catch-up state
    // starting, and lag entering the 200 ms band the status rail reports (C-07/V-01).
    void maybeEmitPlaybackTelemetry() noexcept {
        const qint64 now = telemetryClock_.elapsed();
        const bool anomaly =
            view_.playbackRunSkippedFrameSets > lastEmittedRunSkippedFrameSets_ ||
            (view_.playbackCatchingUp && !lastEmittedCatchingUp_) ||
            (qAbs(view_.playbackLagMicroseconds) >= kPlaybackTelemetryLagThresholdMicroseconds &&
             qAbs(lastEmittedLagMicroseconds_) < kPlaybackTelemetryLagThresholdMicroseconds);
        if (!view_.playing || anomaly || now >= telemetryNextEmitAllowedMs_) {
            emitPlaybackTelemetry(now);
            return;
        }
        if (!telemetryTimer_.isActive()) {
            telemetryTimer_.start(static_cast<int>(telemetryNextEmitAllowedMs_ - now));
        }
    }

    void emitPlaybackTelemetry(const qint64 now) noexcept {
        telemetryTimer_.stop();
        telemetryNextEmitAllowedMs_ = now + kPlaybackTelemetryNotifyIntervalMs;
        lastEmittedRunSkippedFrameSets_ = view_.playbackRunSkippedFrameSets;
        lastEmittedCatchingUp_ = view_.playbackCatchingUp;
        lastEmittedLagMicroseconds_ = view_.playbackLagMicroseconds;
        Q_EMIT owner_.playbackTelemetryChanged();
    }

    [[nodiscard]] std::optional<application::CommandContext> allocateCommandContext() noexcept {
        if (!snapshot_ || commandIdsExhausted_) {
            return std::nullopt;
        }
        const std::uint64_t commandId = nextCommandId_;
        if (nextCommandId_ == (std::numeric_limits<std::uint64_t>::max)()) {
            commandIdsExhausted_ = true;
        } else {
            ++nextCommandId_;
        }
        return application::CommandContext{
            .sessionId = snapshot_->sessionId,
            .sessionEpoch = snapshot_->sessionEpoch,
            .commandId = domain::CommandId{commandId},
        };
    }

    [[nodiscard]] bool dispatch(application::PlaybackCommand command) noexcept {
        const application::CommandContext context = application::commandContext(command);
        const bool clearsCandidateErrors =
            std::holds_alternative<application::OpenComparisonCommand>(command) ||
            std::holds_alternative<application::CloseSessionCommand>(command);
        application::PortSubmitResult result = application::PortSubmitResult::Closed;
        try {
            result = dependencies_.submit(std::move(command));
        } catch (...) {
            failClosed();
            return false;
        }
        if (result != application::PortSubmitResult::Accepted) {
            return false;
        }
        pendingCommand_ = context;
        pendingCommandClearsCandidateErrors_ = clearsCandidateErrors;
        lastSubmittedCommandId_ = context.commandId.value();
        publishProjection();
        return true;
    }

    template <typename Enabled, typename Factory>
    [[nodiscard]] bool dispatchNavigation(Enabled enabled, Factory factory) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_) {
            return false;
        }

        if (!enabled(view_)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        application::PlaybackCommand command = factory(*context);
        application::PortSubmitResult result = application::PortSubmitResult::Closed;
        try {
            result = dependencies_.submit(std::move(command));
        } catch (...) {
            failClosed();
            return false;
        }
        if (result != application::PortSubmitResult::Accepted) {
            return false;
        }
        pendingNavigationCommand_ = *context;
        lastSubmittedCommandId_ = context->commandId.value();
        publishProjection();
        return true;
    }

    template <typename Enabled, typename Factory>
    [[nodiscard]] bool dispatchStateChange(Enabled enabled, Factory factory) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || !enabled(view_)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        return dispatch(factory(*context));
    }

    template <typename Enabled, typename Factory>
    [[nodiscard]] bool dispatchBackgroundAnalysis(Enabled enabled, Factory factory) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || !enabled(view_)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        try {
            return dependencies_.submit(factory(*context)) ==
                   application::PortSubmitResult::Accepted;
        } catch (...) {
            failClosed();
            return false;
        }
    }

    template <typename Enabled, typename Factory>
    [[nodiscard]] bool dispatchTransport(Enabled enabled, Factory factory) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_ || !enabled(view_)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }

        application::PlaybackCommand command = factory(*context);
        application::PortSubmitResult result = application::PortSubmitResult::Closed;
        try {
            result = dependencies_.submit(std::move(command));
        } catch (...) {
            failClosed();
            return false;
        }
        if (result != application::PortSubmitResult::Accepted) {
            return false;
        }
        pendingTransportCommand_ = *context;
        publishProjection();
        return true;
    }

public:
    [[nodiscard]] std::chrono::steady_clock::time_point jogClockNow() const noexcept {
        if (dependencies_.steadyClock) {
            return dependencies_.steadyClock();
        }
        return std::chrono::steady_clock::now();
    }

    void syncJogProjection() {
        const bool jogging = jog_.phase() == JogStateMachine::Phase::Jogging;
        const bool active = jog_.phase() != JogStateMachine::Phase::Idle;
        const int direction = static_cast<int>(jog_.direction());
        const double rate = jog_.rate();
        const int stepFrames = static_cast<int>(jog_.stepFrames());
        if (jogging == joggingProjected_ && active == jogActiveProjected_ &&
            direction == jogDirectionProjected_ && rate == jogRateProjected_ &&
            stepFrames == jogStepFramesProjected_) {
            return;
        }
        joggingProjected_ = jogging;
        jogActiveProjected_ = active;
        jogDirectionProjected_ = direction;
        jogRateProjected_ = rate;
        jogStepFramesProjected_ = stepFrames;
        Q_EMIT owner_.jogStateChanged();
    }

    // E04: stops feeding the jog without touching in-flight coordinator work. The interactive
    // step stream drains its bounded current+prepared tail and ends paused on its own.
    void jogEnd() {
        if (jog_.phase() == JogStateMachine::Phase::Idle) {
            return;
        }
        jog_.release();
        jogPacingTimer_.stop();
        syncJogProjection();
    }

    [[nodiscard]] bool jogPress(const std::int64_t direction) {
        if (!onOwnerThread() || stopped_) {
            return false;
        }
        refresh();
        if (stopped_) {
            return false;
        }
        const bool accepted = jog_.press(direction, jogClockNow());
        if (accepted && !jogPacingTimer_.isActive()) {
            jogPacingTimer_.start();
        }
        syncJogProjection();
        return accepted;
    }

    // ---- JogStateMachine::Host ---------------------------------------------------------------

    [[nodiscard]] bool submitJogStep(const std::int64_t delta) override {
        // Same path as a manual step tap, minus the refresh: the pacing loop refreshes once per
        // poll, so each accepted step here stays a cheap dispatch against a fresh view.
        if (!onOwnerThread() || stopped_ || delta == 0) {
            return false;
        }
        if (!(delta < 0 ? view_.canPrevious : view_.canNext)) {
            return false;
        }
        const std::optional<application::CommandContext> context = allocateCommandContext();
        if (!context.has_value()) {
            failClosed();
            return false;
        }
        application::PlaybackCommand command{application::StepFramesCommand{
            .context = *context,
            .delta = delta,
        }};
        application::PortSubmitResult result = application::PortSubmitResult::Closed;
        try {
            result = dependencies_.submit(std::move(command));
        } catch (...) {
            failClosed();
            return false;
        }
        if (result != application::PortSubmitResult::Accepted) {
            return false;
        }
        pendingNavigationCommand_ = *context;
        lastSubmittedCommandId_ = context->commandId.value();
        publishProjection();
        return true;
    }

    [[nodiscard]] std::int64_t jogDisplayedFrame() const override {
        return view_.currentFrame;
    }

    [[nodiscard]] std::int64_t jogFrameCount() const override {
        return static_cast<std::int64_t>(view_.totalFrames);
    }

    [[nodiscard]] int jogFramesPerSecond() const override {
        return std::max(1, view_.oneSecondStepFrames);
    }

    [[nodiscard]] bool canJogToward(const std::int64_t delta) const override {
        return delta < 0 ? view_.canPrevious : view_.canNext;
    }

    ReviewController& owner_;
    Dependencies dependencies_;
    SourceListModel sourceModel_;
    JogStateMachine jog_;
    QTimer projectionTimer_;
    QTimer telemetryTimer_;
    QElapsedTimer telemetryClock_;
    qint64 telemetryNextEmitAllowedMs_ = 0;
    qulonglong lastEmittedRunSkippedFrameSets_ = 0U;
    bool lastEmittedCatchingUp_ = false;
    qint64 lastEmittedLagMicroseconds_ = 0;
    SourceInfoCache sourceInfoCache_;
    AlignmentViewCache alignmentViewCache_;
    QTimer jogPacingTimer_;
    QTimer sourceDiskStatusPollTimer_;
    QTimer sourceDiskStatusRefreshTimer_;
    bool joggingProjected_ = false;
    bool jogActiveProjected_ = false;
    int jogDirectionProjected_ = 0;
    // Last notified walk rate. The rate is a clamped projection like the phase flags, so a
    // rate-only change (idle session, combo selection) must still emit jogStateChanged — and a
    // re-set of the already-clamped value must not.
    double jogRateProjected_ = 1.0;
    // Last notified effective step; the acceleration crossing changes it without touching the
    // rate, and only this comparison makes that crossing notify the HUD.
    int jogStepFramesProjected_ = 1;
    std::shared_ptr<const application::SessionSnapshot> snapshot_;
    QString candidateSourceAErrorKey_;
    QString candidateSourceBErrorKey_;
    QString candidateSourceCErrorKey_;
    std::optional<application::CommandContext> pendingCommand_;
    int desiredContinuityPolicy_ = 2;
    bool pendingCommandClearsCandidateErrors_ = false;
    std::optional<application::CommandContext> pendingNavigationCommand_;
    std::optional<application::CommandContext> pendingTransportCommand_;
    std::uint64_t nextCommandId_ = 1U;
    bool commandIdsExhausted_ = false;
    std::uint64_t lastSubmittedCommandId_ = 0U;
    bool stopped_ = false;
    ReviewView view_;
    std::shared_ptr<const domain::ValidatedComparisonSet> frozenComparison_;
    QHash<QString, QString> frozenIdentitiesByPath_;
    QHash<QString, bool> changedOnDiskByPath_;
    QElapsedTimer sourceDiskStatusTimer_;
    std::uint64_t sourceDiskStatusGeneration_ = 0U;
    bool sourceDiskStatusCheckPending_ = false;
    std::shared_ptr<SourceDiskStatusMailbox> sourceDiskStatusMailbox_ =
        std::make_shared<SourceDiskStatusMailbox>();
};

ReviewController::ReviewController(Dependencies dependencies, QObject* const parent)
    : QObject(parent), impl_(std::make_unique<Impl>(*this, std::move(dependencies))) {}

ReviewController::~ReviewController() = default;

QString ReviewController::sourceAFilename() const {
    return impl_->view().sourceAFilename;
}

QString ReviewController::sourceBFilename() const {
    return impl_->view().sourceBFilename;
}

QString ReviewController::sourceCFilename() const {
    return impl_->view().sourceCFilename;
}

QVariantList ReviewController::sourceUrls() const {
    return impl_->view().sourceUrls;
}

QStringList ReviewController::sourceParentLabels() const {
    return impl_->view().sourceParentLabels;
}

QStringList ReviewController::sourceFullPaths() const {
    return impl_->view().sourceFullPaths;
}

QVariantList ReviewController::activeSources() const {
    return impl_->view().sourceUrls;
}

QAbstractItemModel* ReviewController::sources() const noexcept {
    return impl_->sources();
}

int ReviewController::sourceCount() const noexcept {
    return impl_->sources()->rowCount();
}

bool ReviewController::anySourceChangedOnDisk() const noexcept {
    return impl_->view().anySourceChangedOnDisk;
}

int ReviewController::canonicalSourceIndex() const noexcept {
    return impl_->view().canonicalSourceIndex;
}

int ReviewController::referenceSourceIndex() const noexcept {
    return impl_->view().referenceSourceIndex;
}

bool ReviewController::hasExplicitReference() const noexcept {
    return impl_->view().hasExplicitReference;
}

QString ReviewController::playbackContinuityPolicyName() const {
    return impl_->view().playbackContinuityPolicyName;
}

int ReviewController::playbackContinuityPolicy() const noexcept {
    return impl_->view().playbackContinuityPolicy;
}

int ReviewController::playbackContinuityPolicyEffective() const noexcept {
    return impl_->view().playbackContinuityPolicyEffective;
}

qulonglong ReviewController::playbackSkippedFrameSets() const noexcept {
    return impl_->view().playbackSkippedFrameSets;
}

qulonglong ReviewController::playbackRunSkippedFrameSets() const noexcept {
    return impl_->view().playbackRunSkippedFrameSets;
}

qulonglong ReviewController::playbackRunPresentedFrames() const noexcept {
    return impl_->view().playbackRunPresentedFrames;
}

qreal ReviewController::playbackTargetRate() const noexcept {
    return impl_->view().playbackTargetRate;
}

qreal ReviewController::playbackPresentationRate() const noexcept {
    return impl_->view().playbackPresentationRate;
}

qint64 ReviewController::playbackLagMicroseconds() const noexcept {
    return impl_->view().playbackLagMicroseconds;
}

bool ReviewController::playbackCatchingUp() const noexcept {
    return impl_->view().playbackCatchingUp;
}

int ReviewController::effectiveDifferenceEdge() const noexcept {
    return impl_->view().effectiveDifferenceEdge;
}

ReviewController::ReviewDisplayState ReviewController::displayState() const noexcept {
    return impl_->view().displayState;
}

bool ReviewController::busy() const noexcept {
    return impl_->view().busy;
}

bool ReviewController::framePending() const noexcept {
    return impl_->view().framePending;
}

bool ReviewController::playing() const noexcept {
    return impl_->view().playing;
}

qreal ReviewController::playbackRate() const noexcept {
    return impl_->view().playbackRate;
}

qint64 ReviewController::playbackRangeIn() const noexcept {
    return impl_->view().playbackRangeIn;
}

qint64 ReviewController::playbackRangeOut() const noexcept {
    return impl_->view().playbackRangeOut;
}

bool ReviewController::playbackRangeLoop() const noexcept {
    return impl_->view().playbackRangeLoop;
}

bool ReviewController::playbackRangeLoopActive() const noexcept {
    return impl_->view().playbackRangeLoopActive;
}
bool ReviewController::playbackRangePingPong() const noexcept {
    return impl_->view().playbackRangePingPong;
}

bool ReviewController::togglePlaybackRangePingPong() {
    return impl_->togglePlaybackRangePingPong();
}

bool ReviewController::graphicsReady() const noexcept {
    return impl_->view().graphicsReady;
}

qint64 ReviewController::currentFrame() const noexcept {
    return impl_->view().currentFrame;
}

std::shared_ptr<const application::SessionSnapshot>
ReviewController::currentSnapshot() const noexcept {
    return impl_->currentSnapshot();
}

qulonglong ReviewController::totalFrames() const noexcept {
    return impl_->view().totalFrames;
}

int ReviewController::oneSecondStepFrames() const noexcept {
    return impl_->view().oneSecondStepFrames;
}

qint64 ReviewController::currentMediaTime() const noexcept {
    return impl_->view().currentMediaTime;
}

QString ReviewController::currentTimecode() const {
    return impl_->view().currentTimecode;
}

QString ReviewController::rationalFrameRate() const {
    return impl_->view().rationalFrameRate;
}

QString ReviewController::timingMode() const {
    return impl_->view().timingMode;
}

bool ReviewController::dropFrameTimecodeAvailable() const noexcept {
    return impl_->view().dropFrameTimecodeAvailable;
}

QVariantList ReviewController::sourceMediaInfo() const {
    return impl_->view().sourceMediaInfo;
}

QString ReviewController::sourceAErrorKey() const {
    return impl_->view().sourceAErrorKey;
}

QString ReviewController::sourceBErrorKey() const {
    return impl_->view().sourceBErrorKey;
}

QString ReviewController::sourceCErrorKey() const {
    return impl_->view().sourceCErrorKey;
}

bool ReviewController::sourceAMissing() const noexcept {
    return impl_->view().sourceAMissing;
}

bool ReviewController::sourceBMissing() const noexcept {
    return impl_->view().sourceBMissing;
}

bool ReviewController::sourceCMissing() const noexcept {
    return impl_->view().sourceCMissing;
}

QString ReviewController::pairErrorKey() const {
    return impl_->view().pairErrorKey;
}

QString ReviewController::lastErrorTechnicalDetail() const {
    return impl_->view().lastErrorTechnicalDetail;
}

QString ReviewController::frameMappingStatus() const {
    return impl_->view().frameMappingStatus;
}

QString ReviewController::alignmentEstimateStatus() const {
    return impl_->view().alignmentEstimateStatus;
}

QString ReviewController::sequenceAlignmentStatus() const {
    return impl_->view().sequenceAlignmentStatus;
}

bool ReviewController::alignmentAnalysisRunning() const noexcept {
    return impl_->view().alignmentAnalysisRunning;
}

qreal ReviewController::alignmentAnalysisProgress() const noexcept {
    return impl_->view().alignmentAnalysisProgress;
}

QString ReviewController::alignmentAnalysisStatus() const {
    return impl_->view().alignmentAnalysisStatus;
}

QString ReviewController::manualAnchorStatus() const {
    return impl_->view().manualAnchorStatus;
}

QVariantList ReviewController::alignmentTimelineMarkers() const {
    return impl_->view().alignmentTimelineMarkers;
}

qulonglong ReviewController::alignmentTimelineMarkerOverflowCount() const noexcept {
    return impl_->view().alignmentTimelineMarkerOverflowCount;
}

bool ReviewController::manualAnchorActive() const noexcept {
    return impl_->view().manualAnchorActive;
}

bool ReviewController::autoAlignmentActive() const noexcept {
    return impl_->view().autoAlignmentActive;
}

bool ReviewController::alignmentRequired() const noexcept {
    return impl_->view().alignmentRequired;
}

bool ReviewController::automaticAlignmentPending() const noexcept {
    return impl_->view().automaticAlignmentPending;
}

bool ReviewController::canConfirmAutomaticAlignment() const noexcept {
    return impl_->view().canConfirmAutomaticAlignment;
}

bool ReviewController::canUndoAutomaticAlignment() const noexcept {
    return impl_->view().canUndoAutomaticAlignment;
}

QVariantList ReviewController::compatibilityFindings() const {
    return impl_->view().compatibilityFindings;
}

QVariantList ReviewController::differenceEdges() const {
    return impl_->view().differenceEdges;
}

int ReviewController::alignmentMode() const noexcept {
    return impl_->view().alignmentMode;
}

QString ReviewController::alignmentModeName() const {
    return impl_->view().alignmentModeName;
}

QString ReviewController::currentInexactReason() const {
    return impl_->view().currentInexactReason;
}

QVariantMap ReviewController::activePairTimeInfo() const {
    return impl_->view().activePairTimeInfo;
}

bool ReviewController::canOpen() const noexcept {
    return impl_->view().canOpen;
}

bool ReviewController::canFirst() const noexcept {
    return impl_->view().canFirst;
}

bool ReviewController::canPrevious() const noexcept {
    return impl_->view().canPrevious;
}

bool ReviewController::canNext() const noexcept {
    return impl_->view().canNext;
}

bool ReviewController::canLast() const noexcept {
    return impl_->view().canLast;
}

bool ReviewController::canPlay() const noexcept {
    return impl_->view().canPlay;
}

bool ReviewController::canPause() const noexcept {
    return impl_->view().canPause;
}

qulonglong ReviewController::lastSubmittedCommandId() const noexcept {
    return impl_->lastSubmittedCommandId();
}

bool ReviewController::openComparison(const QUrl& first, const QUrl& second) {
    return impl_->openComparison(first, second);
}

bool ReviewController::openSources(const QVariantList& urls, const int referenceSourceIndex) {
    return impl_->openSources(
        urls, referenceSourceIndex, false, application::OpenReviewIntent::NewReview);
}

bool ReviewController::reopenSources(const QVariantList& urls, const int referenceSourceIndex) {
    return impl_->openSources(
        urls, referenceSourceIndex, true, application::OpenReviewIntent::ReplaceSources);
}

bool ReviewController::reopenSourcesWithoutMapping(const QVariantList& urls,
                                                   const int referenceSourceIndex) {
    return impl_->openSources(
        urls, referenceSourceIndex, false, application::OpenReviewIntent::ReplaceSources);
}

bool ReviewController::changeReference(const int sourceIndex) {
    return impl_->changeReference(sourceIndex);
}

bool ReviewController::openComparisonSet(const QUrl& first,
                                         const QUrl& second,
                                         const QUrl& third,
                                         const int referenceSourceIndex) {
    return impl_->openComparisonSet(first, second, third, referenceSourceIndex);
}

bool ReviewController::closeSources() {
    return impl_->closeSources();
}

void ReviewController::clearCandidateSourceErrors() noexcept {
    impl_->clearCandidateSourceErrors();
}

QVariantMap ReviewController::handleDroppedUrls(const QVariantList& urls) const {
    if (urls.isEmpty()) {
        return rejectedDrop(QStringLiteral("drop-empty"));
    }

    if (urls.size() > 3) {
        const bool allImages = std::all_of(urls.cbegin(), urls.cend(), [](const QVariant& value) {
            return isStillImageFile(value.toUrl());
        });
        return rejectedDrop(allImages ? QStringLiteral("drop-too-many-images")
                                      : QStringLiteral("drop-too-many"));
    }

    QVariantList normalizedUrls;
    normalizedUrls.reserve(urls.size());
    QSet<QString> uniquePaths;
    bool allImages = true;
    bool anyImages = false;

    for (const QVariant& value : urls) {
        const LocalFileValidation validated = validateLocalFile(value.toUrl());
        if (!validated.candidate.has_value()) {
            return rejectedDrop(validated.errorKey == QStringLiteral("source-missing")
                                    ? QStringLiteral("drop-missing")
                                    : QStringLiteral("drop-invalid-local"),
                                value.toString());
        }

        const LocalFileCandidate& candidate = *validated.candidate;
        const QString canonicalPath = QString::fromStdWString(candidate.path.wstring());
        const QString comparisonPath = canonicalPath.toCaseFolded();
        if (uniquePaths.contains(comparisonPath)) {
            return rejectedDrop(QStringLiteral("drop-duplicate"), candidate.filename);
        }
        uniquePaths.insert(comparisonPath);
        const QUrl normalizedUrl = QUrl::fromLocalFile(canonicalPath);
        const bool image = isStillImageFile(normalizedUrl);
        allImages = allImages && image;
        anyImages = anyImages || image;
        normalizedUrls.push_back(normalizedUrl);
    }

    if (allImages && urls.size() > 2) {
        return rejectedDrop(QStringLiteral("drop-too-many-images"));
    }
    if (anyImages && !allImages) {
        return rejectedDrop(QStringLiteral("drop-mixed-media"));
    }

    return QVariantMap{
        {QStringLiteral("accepted"), true},
        {QStringLiteral("kind"), allImages ? QStringLiteral("images") : QStringLiteral("videos")},
        {QStringLiteral("urls"), normalizedUrls},
    };
}

bool ReviewController::isFolderPath(const QUrl& url) const {
    if (!url.isLocalFile()) {
        return false;
    }
    const QFileInfo info{url.toLocalFile()};
    return info.isDir();
}

bool ReviewController::first() {
    return impl_->first();
}

bool ReviewController::previous() {
    return impl_->previous();
}

bool ReviewController::next() {
    return impl_->next();
}

bool ReviewController::last() {
    return impl_->last();
}

bool ReviewController::stepFrames(const qint64 delta) {
    return impl_->stepFrames(delta);
}

qulonglong ReviewController::sessionEpoch() const noexcept {
    const auto snapshot = currentSnapshot();
    return snapshot ? snapshot->sessionEpoch.value() : 0U;
}

bool ReviewController::seekFrame(const qint64 frame) {
    return impl_->seekFrame(frame);
}

QString ReviewController::timecodeForFrame(const qint64 frame, const bool dropFrame) const {
    return impl_->timecodeForFrame(frame, dropFrame);
}

qint64 ReviewController::mediaTimeForFrame(const qint64 frame) const {
    return impl_->mediaTimeForFrame(frame);
}

qint64 ReviewController::frameForMediaTime(const qint64 microseconds) const {
    return impl_->frameForMediaTime(microseconds);
}

bool ReviewController::applyAlignmentOffsets(const qint64 sourceAFrames,
                                             const qint64 sourceBFrames,
                                             const qint64 sourceCFrames) {
    return impl_->applyAlignmentOffsets(sourceAFrames, sourceBFrames, sourceCFrames);
}

bool ReviewController::applySourceOffsets(const QVariantList& offsets) {
    return impl_->applySourceOffsets(offsets);
}

bool ReviewController::estimateAlignment() {
    return impl_->estimateAlignment();
}

bool ReviewController::analyzeSequenceAlignment() {
    return impl_->analyzeSequenceAlignment();
}

bool ReviewController::cancelAlignmentAnalysis() {
    return impl_->cancelAlignmentAnalysis();
}

bool ReviewController::confirmAutomaticAlignment() {
    return impl_->confirmAutomaticAlignment();
}

bool ReviewController::undoAutomaticAlignment() {
    return impl_->undoAutomaticAlignment();
}

bool ReviewController::setManualAlignmentAnchor(const int sourceIndex,
                                                const qint64 canonicalFrame,
                                                const qint64 sourceFrame) {
    return impl_->setManualAlignmentAnchor(sourceIndex, canonicalFrame, sourceFrame);
}

bool ReviewController::clearManualAlignmentAnchors() {
    return impl_->clearManualAlignmentAnchors();
}

bool ReviewController::setAlignmentMode(const int mode) {
    return impl_->setAlignmentMode(mode);
}

bool ReviewController::play() {
    return impl_->play();
}

bool ReviewController::pause() {
    return impl_->pause();
}

bool ReviewController::setPlaybackRate(const qreal rate) {
    return impl_->setPlaybackRate(rate);
}

bool ReviewController::setPlaybackRange(const qint64 inFrame,
                                        const qint64 outFrame,
                                        const bool loop) {
    return impl_->setPlaybackRange(inFrame, outFrame, loop);
}

bool ReviewController::playRange(const qint64 inFrame, const qint64 outFrame) {
    return impl_->playRange(inFrame, outFrame);
}

bool ReviewController::stopRangeLoop() {
    return impl_->stopRangeLoop();
}

bool ReviewController::setPlaybackContinuityPolicy(const int policyCode) {
    return impl_->setPlaybackContinuityPolicy(policyCode);
}

bool ReviewController::applyComparisonPairFromEdge(const int preferenceValue,
                                                   const int pairPolicyCode) {
    return impl_->applyComparisonPairFromEdge(preferenceValue, pairPolicyCode);
}

bool ReviewController::applyDefaultPairPolicy(const int policyCode) {
    return impl_->applyDefaultPairPolicy(policyCode);
}

bool ReviewController::togglePlayback() {
    return impl_->togglePlayback();
}

bool ReviewController::jogging() const noexcept {
    return impl_->joggingProjected();
}

bool ReviewController::jogActive() const noexcept {
    return impl_->jogActiveProjected();
}

int ReviewController::jogDirection() const noexcept {
    return impl_->jogDirectionProjected();
}

qreal ReviewController::jogRate() const noexcept {
    return impl_->jogRate();
}

int ReviewController::jogStepFrames() const noexcept {
    return impl_->jogStepFramesProjected();
}

bool ReviewController::jogPress(const qint64 direction) {
    return impl_->jogPress(direction);
}

void ReviewController::jogRelease() {
    impl_->jogEnd();
}

void ReviewController::jogCancel() {
    impl_->jogEnd();
}

void ReviewController::setJogRate(const qreal rate) {
    impl_->setJogRate(rate);
}

void ReviewController::refreshProjection() noexcept {
    impl_->refreshProjection();
}

QString ReviewController::frozenSourceIdentity(const QUrl& source) const {
    return impl_->frozenSourceIdentity(source);
}

QString ReviewController::currentSourceIdentity() const {
    const auto view = impl_->view();
    if (view.sourceUrls.isEmpty()) {
        return {};
    }
    const int index = view.canonicalSourceIndex;
    if (index < 0 || index >= view.sourceUrls.size()) {
        return {};
    }
    return impl_->frozenSourceIdentity(view.sourceUrls.at(index).toUrl());
}

void ReviewController::stop() noexcept {
    if (thread() != QThread::currentThread()) {
        static_cast<void>(QMetaObject::invokeMethod(this, "stop", Qt::QueuedConnection));
        return;
    }
    impl_->stop();
}

bool ReviewController::waitForSourceDiskStatusIdle(
    const std::chrono::milliseconds timeout) noexcept {
    return impl_->waitForSourceDiskStatusIdle(timeout);
}

} // namespace dvs::ui
