#pragma once

#include "dvs/application/Alignment.h"
#include "dvs/application/InterpolationProtocolImport.h"
#include "dvs/application/SessionSnapshot.h"
#include "dvs/domain/ComparisonValidator.h"
#include "dvs/domain/InterpolationProtocol.h"
#include "dvs/ui/ClipExportController.h"
#include "dvs/ui/ColorClipboardController.h"
#include "dvs/ui/ComparisonExportController.h"
#include "dvs/ui/ComparisonSurface.h"
#include "dvs/ui/EditImageProvider.h"
#include "dvs/ui/FileAssociationController.h"
#include "dvs/ui/GraphicsBackend.h"
#include "dvs/ui/ImageEditController.h"
#include "dvs/ui/ImageFolderCursor.h"
#include "dvs/ui/ImageFolderPairModel.h"
#include "dvs/ui/ImageReviewController.h"
#include "dvs/ui/ImageTaskHost.h"
#include "dvs/ui/InterpolationProtocolController.h"
#include "dvs/ui/IssueLogController.h"
#include "dvs/ui/MainWindowDependencies.h"
#include "dvs/ui/QmlTypeRegistration.h"
#include "dvs/ui/ReviewController.h"
#include "dvs/ui/ReviewImageProvider.h"
#include "dvs/ui/ReviewPreferencesController.h"
#include "dvs/ui/ReviewSessionFacade.h"
#include "dvs/ui/ReviewShellController.h"
#include "dvs/ui/SourceIdentity.h"
#include "dvs/ui/SourceListModel.h"
#include "dvs/ui/VideoFolderModel.h"
#include "dvs/ui/VideoTaskHost.h"

#include <QAccessible>
#include <QClipboard>
#include <QColor>
#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QImage>
#include <QJSValue>
#include <QKeyEvent>
#include <QList>
#include <QMimeData>
#include <QMouseEvent>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQmlProperty>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QResource>
#include <QScreen>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>
#include <QTransform>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QtQml/qqml.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

void initializeMainQmlContractResources();

namespace dvs::ui {

[[nodiscard]] inline std::string componentErrors(const QQmlComponent& component) {
    QStringList messages;
    for (const QQmlError& error : component.errors()) {
        messages.push_back(error.toString());
    }
    return messages.join(QStringLiteral("\n")).toStdString();
}

inline void
sendKey(QWindow& window, const int key, const Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent press{QEvent::KeyPress, key, modifiers};
    QKeyEvent release{QEvent::KeyRelease, key, modifiers};
    QCoreApplication::sendEvent(&window, &press);
    QCoreApplication::sendEvent(&window, &release);
    QCoreApplication::processEvents();
}

inline void sendMousePress(QWindow& window,
                           const QPointF& localPos,
                           const Qt::MouseButton button = Qt::LeftButton) {
    const QPointF globalPos = window.mapToGlobal(localPos.toPoint());
    QMouseEvent press{
        QEvent::MouseButtonPress, localPos, globalPos, button, button, Qt::NoModifier};
    QCoreApplication::sendEvent(&window, &press);
}

inline void sendMouseRelease(QWindow& window,
                             const QPointF& localPos,
                             const Qt::MouseButton button = Qt::LeftButton) {
    const QPointF globalPos = window.mapToGlobal(localPos.toPoint());
    QMouseEvent release{
        QEvent::MouseButtonRelease, localPos, globalPos, button, Qt::NoButton, Qt::NoModifier};
    QCoreApplication::sendEvent(&window, &release);
    QCoreApplication::processEvents();
}

inline void sendMouseMove(QWindow& window, const QPointF& localPos) {
    const QPointF globalPos = window.mapToGlobal(localPos.toPoint());
    QMouseEvent move{
        QEvent::MouseMove, localPos, globalPos, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
    QCoreApplication::sendEvent(&window, &move);
}

// Key events go to the focused item, mirroring how Qt delivers real key presses. Falls
// back to the given item when nothing has focus (the offscreen/basic render loop does not
// always move focus the way a desktop session does).
inline void sendKeyToFocus(QObject* fallback, QEvent::Type type, int key) {
    QObject* receiver = QGuiApplication::focusObject();
    if (receiver == nullptr) {
        receiver = fallback;
    }
    QKeyEvent event{type, key, Qt::NoModifier};
    QCoreApplication::sendEvent(receiver, &event);
}

inline QQuickWindow* findPopupWindow(const QString& objectName) {
    for (QWindow* window : QGuiApplication::topLevelWindows()) {
        auto* quickWindow = qobject_cast<QQuickWindow*>(window);
        if (!quickWindow) {
            continue;
        }
        if (quickWindow->findChild<QObject*>(objectName)) {
            return quickWindow;
        }
        if (quickWindow->contentItem() &&
            quickWindow->contentItem()->findChild<QObject*>(objectName)) {
            return quickWindow;
        }
    }
    return nullptr;
}

// Failure diagnostics for isVisible() assertions: names every ancestor between the item and
// the window, so a failing expectation reports which container hid the subtree instead of a
// bare "Actual: false". (QML's `visible` reads the effective visibility - ancestors included -
// so a single per-node effective flag is all there is to report; that shared source is exactly
// why an ancestor must not gate its own visibility on a descendant's `visible`.)
[[nodiscard]] inline std::string visibleChainText(const QQuickItem* item) {
    std::string chain;
    for (const QQuickItem* node = item; node != nullptr; node = node->parentItem()) {
        chain += "\n    ";
        chain += node->objectName().isEmpty() ? "<anonymous>" : node->objectName().toStdString();
        chain += node->isVisible() ? ":visible" : ":HIDDEN";
    }
    return chain;
}

inline QQuickWindow* menuPopupWindow(QObject* menu) {
    QVariant contentItemVar = menu->property("contentItem");
    if (!contentItemVar.isValid()) {
        return nullptr;
    }
    auto* contentItem = contentItemVar.value<QQuickItem*>();
    if (!contentItem) {
        return nullptr;
    }
    return contentItem->window();
}

// The image editor keeps the three most-used tools on the row and folds mosaic/fill/clear/
// rect/arrow/text into the 「更多工具」 menu, so a test that wants one of those must open the
// menu the way a user would. Menu rows live in the popup's content object, which only exists
// once the menu opens, so this opens first and looks up second.
inline QQuickItem* openEditToolsItem(QObject* root, const QString& objectName) {
    auto* const menuButton =
        root->findChild<QQuickItem*>(QStringLiteral("imageEditMoreToolsButton"));
    if (!menuButton) {
        return nullptr;
    }
    QMetaObject::invokeMethod(menuButton, "clicked");
    return root->findChild<QQuickItem*>(objectName);
}

// Types a new value into an editable SpinBox. Assigning `value` straight from C++ only moves
// the control, because a SpinBox reports a user edit through valueModified; forcing that
// signal is the programmatic equivalent of committing an edit in the field.
[[nodiscard]] inline bool typeSpinBoxValue(QQuickItem* field, int value) {
    if (!field) {
        return false;
    }
    field->setProperty("value", value);
    return QMetaObject::invokeMethod(field, "valueModified");
}

// Types into an EdgeField the way a user does: focus the field's editor, select the current
// digits, replace them with text-carrying key events and commit with Return. The forced
// signal variant above proves the dialog wiring, not the path: the shipped defect (a typed
// edge wrote the SpinBox value directly, so valueModified never fired and the aspect-locked
// partner never followed) only reproduces through this real editing route.
[[nodiscard]] inline bool
typeEdgeFieldText(QQuickWindow* window, QQuickItem* field, const QString& text) {
    if (!window || !field) {
        return false;
    }
    auto* const input = field->property("contentItem").value<QQuickItem*>();
    if (!input) {
        return false;
    }
    QMetaObject::invokeMethod(input, "forceActiveFocus");
    QMetaObject::invokeMethod(input, "selectAll");
    for (const QChar& character : text) {
        QKeyEvent press{QEvent::KeyPress,
                        static_cast<int>(character.unicode()),
                        Qt::NoModifier,
                        QString{character}};
        QKeyEvent release{QEvent::KeyRelease,
                          static_cast<int>(character.unicode()),
                          Qt::NoModifier,
                          QString{character}};
        QCoreApplication::sendEvent(window, &press);
        QCoreApplication::sendEvent(window, &release);
    }
    QKeyEvent returnPress{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
    QKeyEvent returnRelease{QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier};
    QCoreApplication::sendEvent(window, &returnPress);
    QCoreApplication::sendEvent(window, &returnRelease);
    QCoreApplication::processEvents();
    return true;
}

// Hand-rolled 1x1 PNG bytes: the pair opener routes through the still-image decoder, so
// every file must be a real image. A literal byte array avoids depending on the
// imageformat plugins that minimal test deployments may not install.
[[nodiscard]] inline bool writeTestPng(const QString& path) {
    static const unsigned char kPngBytes[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00,
        0x00, 0x90, 0x77, 0x53, 0xDE, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41, 0x54, 0x08,
        0xD7, 0x63, 0xF8, 0xCF, 0xC0, 0x00, 0x00, 0x03, 0x01, 0x01, 0x00, 0x18, 0xDD, 0x8D,
        0xB0, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };
    QFile file{path};
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write(reinterpret_cast<const char*>(kPngBytes), sizeof(kPngBytes)) ==
           static_cast<qint64>(sizeof(kPngBytes));
}

// Main.qml declares its pilot services as required typed properties, so every load must
// supply them exactly like the production composition root does. Tests that exercise the
// image workspace pass their own instances through pilotWindowProperties(); the rest share
// one inert real pair through defaultPilotWindowProperties().
[[nodiscard]] inline QVariantMap pilotWindowProperties(ImageReviewController& imageReview,
                                                       ColorClipboardController& colorClipboard) {
    return mainWindowPilotProperties(imageReview, colorClipboard);
}

[[nodiscard]] inline QVariantMap defaultPilotWindowProperties() {
    static ImageReviewController imageReview;
    static ColorClipboardController colorClipboard;
    return pilotWindowProperties(imageReview, colorClipboard);
}

class ClosedSettingsRepository final : public application::ISettingsRepository {
public:
    [[nodiscard]] application::PortSubmitResult
    submit(const application::SettingsLoadRequest&,
           std::shared_ptr<application::IApplicationEventSink>) override {
        return application::PortSubmitResult::Closed;
    }

    [[nodiscard]] application::PortSubmitResult
    submit(const application::SettingsSaveRequest&,
           std::shared_ptr<application::IApplicationEventSink>) override {
        return application::PortSubmitResult::Closed;
    }

    void cancel(const application::RequestContext&) noexcept override {}
};

// C1 resume: completes a load carrying one pre-seeded resume entry, so a contract test can start
// from a document that already says "this file was last watched at frame N" without writing to the
// user's real settings.
class SeededResumeSettingsRepository final : public application::ISettingsRepository {
public:
    explicit SeededResumeSettingsRepository(std::map<std::string, std::string, std::less<>> values)
        : values_(std::move(values)) {}

    [[nodiscard]] application::PortSubmitResult
    submit(const application::SettingsLoadRequest& request,
           std::shared_ptr<application::IApplicationEventSink> events) override {
        // The document rides on SettingsLoaded; the terminal only carries the outcome, same as the
        // real adapter posts it.
        application::SettingsSnapshot loaded;
        loaded.values = values_;
        static_cast<void>(
            events->postCritical(application::ApplicationEvent{application::SettingsLoaded{
                .context = request.context, .settings = std::move(loaded)}}));
        static_cast<void>(events->postCritical(application::ApplicationEvent{
            application::RequestTerminal{application::RequestSucceeded{
                .context = application::EventContext{request.context}}}}));
        return application::PortSubmitResult::Accepted;
    }

    [[nodiscard]] application::PortSubmitResult
    submit(const application::SettingsSaveRequest&,
           std::shared_ptr<application::IApplicationEventSink>) override {
        return application::PortSubmitResult::Accepted;
    }

    void cancel(const application::RequestContext&) noexcept override {}

private:
    std::map<std::string, std::string, std::less<>> values_;
};

// Records the demux/remux work the GUI asked for and finishes instantly, so a contract test can
// assert the request that crossed the QML boundary without decoding or writing anything. Both
// entry points are called from the controller's worker thread, hence the mutex around the record.
class RecordingClipExporter final : public application::IClipExporter {
public:
    [[nodiscard]] std::vector<std::int64_t>
    keyframeTimes(const std::filesystem::path& sourcePath,
                  const std::atomic_bool& cancelRequested) override {
        const std::lock_guard guard{mutex};
        queriedSources.push_back(sourcePath);
        if (cancelRequested.load()) {
            return {};
        }
        return keyframes;
    }

    [[nodiscard]] application::ClipExportReport
    perform(const application::ClipExportJob& job,
            const std::atomic_bool& cancelRequested) override {
        const std::lock_guard guard{mutex};
        jobs.push_back(job);
        application::ClipExportReport report{};
        report.requestId = job.requestId;
        report.outcome = cancelRequested.load() ? application::ClipExportOutcome::kCanceled
                                                : application::ClipExportOutcome::kCompleted;
        report.packetsWritten = 5;
        report.firstPresentationMicroseconds = job.plan.startMicroseconds;
        report.lastPresentationMicroseconds = job.plan.endMicroseconds.value_or(0);
        report.endOfStreamReached = !job.plan.endMicroseconds.has_value();
        report.stoppedAtRequestedEnd = job.plan.endMicroseconds.has_value();
        report.requestedFrameCount = job.plan.requestedFrameCount;
        report.startShiftMicroseconds = job.plan.startShiftMicroseconds;
        return report;
    }

    [[nodiscard]] std::vector<application::ClipExportJob> performedJobs() const {
        const std::lock_guard guard{mutex};
        return jobs;
    }

    [[nodiscard]] std::vector<std::filesystem::path> queriedSourcePaths() const {
        const std::lock_guard guard{mutex};
        return queriedSources;
    }

    // Single GOP starting at time zero: the aligned plan must pre-roll back to it, which is the
    // behaviour the dialog documents to the user.
    std::vector<std::int64_t> keyframes{0};

private:
    mutable std::mutex mutex;
    std::vector<std::filesystem::path> queriedSources;
    std::vector<application::ClipExportJob> jobs;
};

// Installs a validated video comparison on a snapshot. Clip export resolves its source through the
// validated set (canonical source id, descriptor path, canonical rate), so a snapshot whose
// `sources` are bare SessionSourceView entries can never export anything - the same reason the
// real composition root publishes the validated set with every projection.
[[nodiscard]] inline bool
installValidatedVideoSet(const std::shared_ptr<application::SessionSnapshot>& snapshot,
                         const std::vector<std::filesystem::path>& paths,
                         const domain::RationalRate& rate,
                         const std::int64_t frameCount,
                         const std::int64_t durationMicroseconds,
                         const std::size_t referenceSlot = 0U) {
    std::vector<domain::ComparisonSource> sources;
    for (std::size_t index = 0U; index < paths.size(); ++index) {
        const QFileInfo info{QString::fromStdWString(paths[index].wstring())};
        sources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(index),
            .role = index == referenceSlot ? domain::ComparisonRole::kReference
                                           : domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = paths[index],
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate,
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = frameCount,
                            .origin = domain::FrameCountOrigin::kReported,
                        },
                    .duration = domain::MediaTime{durationMicroseconds},
                    .codecId = "h264",
                    .pixelFormatId = "nv12",
                    .bitDepth = 8U,
                    .decodeCapabilities =
                        domain::DecodeCapabilities{
                            .softwareDecode = true,
                            .d3d11VaDecode = true,
                        },
                    .timingConfidence = domain::TimingConfidence::kVerifiedCfr,
                    .sourceIdentity =
                        domain::SourceFileIdentity{
                            .byteSize = static_cast<std::uint64_t>(info.size()),
                            .modifiedUtcMilliseconds = info.lastModified().toMSecsSinceEpoch(),
                            .fingerprintSha256 = std::string(64U, '0'),
                        },
                },
            .displayName = std::string{"Source "} + static_cast<char>('A' + index),
        });
    }

    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    if (!validated) {
        return false;
    }
    snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    snapshot->canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot->validatedComparison->canonicalFrameCount());
    snapshot->canonicalTimeline = rate;
    snapshot->sources.clear();
    snapshot->presentedSources.clear();
    for (const auto& source : snapshot->validatedComparison->sources()) {
        snapshot->sources.push_back(application::SessionSourceView{
            .sourceId = source.id,
            .role = source.role,
            .displayName = source.displayName,
        });
        snapshot->presentedSources.push_back(application::PresentedSourceState{
            .sourceId = source.id,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        });
    }
    return true;
}

// Same validated install as installValidatedVideoSet, but every source keeps the Prediction
// role: the real "predictions compared without a GT reference" session whose
// referenceSourceIndex projects to -1.
[[nodiscard]] inline bool
installAllPredictionVideoSet(const std::shared_ptr<application::SessionSnapshot>& snapshot,
                             const std::vector<std::filesystem::path>& paths,
                             const domain::RationalRate& rate,
                             const std::int64_t frameCount,
                             const std::int64_t durationMicroseconds) {
    std::vector<domain::ComparisonSource> sources;
    for (std::size_t index = 0U; index < paths.size(); ++index) {
        const QFileInfo info{QString::fromStdWString(paths[index].wstring())};
        sources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(index),
            .role = domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = paths[index],
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate,
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = frameCount,
                            .origin = domain::FrameCountOrigin::kReported,
                        },
                    .duration = domain::MediaTime{durationMicroseconds},
                    .codecId = "h264",
                    .pixelFormatId = "nv12",
                    .bitDepth = 8U,
                    .decodeCapabilities =
                        domain::DecodeCapabilities{
                            .softwareDecode = true,
                            .d3d11VaDecode = true,
                        },
                    .timingConfidence = domain::TimingConfidence::kVerifiedCfr,
                    .sourceIdentity =
                        domain::SourceFileIdentity{
                            .byteSize = static_cast<std::uint64_t>(info.size()),
                            .modifiedUtcMilliseconds = info.lastModified().toMSecsSinceEpoch(),
                            .fingerprintSha256 = std::string(64U, '0'),
                        },
                },
            .displayName = std::string{"Source "} + static_cast<char>('A' + index),
        });
    }

    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    if (!validated) {
        return false;
    }
    snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    snapshot->canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot->validatedComparison->canonicalFrameCount());
    snapshot->canonicalTimeline = rate;
    snapshot->sources.clear();
    snapshot->presentedSources.clear();
    for (const auto& source : snapshot->validatedComparison->sources()) {
        snapshot->sources.push_back(application::SessionSourceView{
            .sourceId = source.id,
            .role = source.role,
            .displayName = source.displayName,
        });
        snapshot->presentedSources.push_back(application::PresentedSourceState{
            .sourceId = source.id,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        });
    }
    return true;
}

// Marks a snapshot's session as identifying one GT (reference) slot. `referenceSourceIndex` is
// projected from the validated comparison, so a snapshot whose sources are bare
// SessionSourceView entries leaves the session without a GT identity - which is exactly the state
// where the reference peek must not be offered. Callers that exercise the peek need this.
// V02: Repeater delegates (the per-source focus buttons, the source chips) live in the item
// tree but not in the QObject children tree - the same reason collectChips() walks
// childItems() off the chip Row. Look them up by objectName through the scene graph.
[[nodiscard]] inline QQuickItem* findItemByName(QQuickItem* root, const QString& name) {
    if (root == nullptr) {
        return nullptr;
    }
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* const found = findItemByName(child, name)) {
            return found;
        }
    }
    return nullptr;
}

inline void identifyReferenceSlot(const std::shared_ptr<application::SessionSnapshot>& snapshot,
                                  const int referenceSlot) {
    const auto rate = domain::RationalRate::create(30, 1);
    if (!rate) {
        return;
    }
    std::vector<domain::ComparisonSource> sources;
    for (const auto& view : snapshot->sources) {
        const std::filesystem::path sourcePath = std::filesystem::path{
            L"probe-source-" + std::to_wstring(static_cast<unsigned>(view.sourceId)) + L".mp4"};
        sources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(view.sourceId),
            .role = static_cast<domain::SourceId>(view.sourceId) ==
                            static_cast<domain::SourceId>(referenceSlot)
                        ? domain::ComparisonRole::kReference
                        : domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = sourcePath,
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate.value(),
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = 100,
                            .origin = domain::FrameCountOrigin::kReported,
                        },
                    .duration = domain::MediaTime{3000000},
                    .codecId = "h264",
                    .pixelFormatId = "nv12",
                    .bitDepth = 8U,
                    .decodeCapabilities =
                        domain::DecodeCapabilities{
                            .softwareDecode = true,
                            .d3d11VaDecode = true,
                        },
                    .timingConfidence = domain::TimingConfidence::kVerifiedCfr,
                },
            .displayName = view.displayName,
        });
    }
    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    if (!validated) {
        return;
    }
    snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    snapshot->canonicalTimeline = rate.value();
    snapshot->canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot->validatedComparison->canonicalFrameCount());
}

// Repository double for P03 protocol contracts: hands back a fixed result per call.
class ContractProtocolRepository final : public application::IInterpolationProtocolRepository {
public:
    std::function<application::InterpolationProtocolIoResult()> behavior;

    [[nodiscard]] application::InterpolationProtocolIoResult
    load(const std::filesystem::path&) const override {
        return behavior ? behavior() : application::InterpolationProtocolIoResult{};
    }
};

// Issue-log persistence double: records what reached the port. The save contract is about the
// destination the operator chose (JSON only, never media), and the controller decides that before
// persistence, so the double never needs a document.
class ContractIssueRepository final : public application::IIssueRecordRepository {
public:
    [[nodiscard]] application::IssueRecordIoResult
    load(const std::filesystem::path&) const override {
        return {};
    }

    [[nodiscard]] bool save(const std::filesystem::path& path,
                            const std::vector<application::IssueRecord>& records,
                            std::string*) const override {
        lastSavePath = path;
        ++saveCalls;
        lastRecordCount = records.size();
        return true;
    }

    mutable std::filesystem::path lastSavePath;
    mutable int saveCalls = 0;
    mutable std::size_t lastRecordCount = 0;
};

// V04 nearby-frames strip: serves a fixed-size image for the stub's decoded frames so the
// card's same-ROI crop has real image dimensions to work with.
class SolidThumbnailProvider final : public QQuickImageProvider {
public:
    SolidThumbnailProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

    QImage requestImage(const QString&, QSize* size, const QSize&) override {
        QImage image{100, 50, QImage::Format_RGB32};
        image.fill(QColor{64, 96, 128});
        if (size != nullptr) {
            *size = image.size();
        }
        return image;
    }
};

// In-memory stand-in for the Windows file-association port. The dialog contract only needs the
// outcome of each action and a read-back status; recording the calls lets tests prove which
// button ran, and a settable failure exercises the dialog's error wording.
class ContractFileAssociationService final : public application::IFileAssociationService {
public:
    [[nodiscard]] application::FileAssociationOutcome registerAsOptionalApplication() override {
        ++registerCalls;
        return nextOutcome();
    }

    [[nodiscard]] application::FileAssociationOutcome openSystemDefaultAppsSettings() override {
        ++settingsCalls;
        return nextOutcome();
    }

    [[nodiscard]] application::FileAssociationStatus associationStatus() override {
        return status;
    }

    [[nodiscard]] application::FileAssociationOutcome repairRegistrationPaths() override {
        ++repairCalls;
        return nextOutcome();
    }

    [[nodiscard]] application::FileAssociationOutcome removeRegistration() override {
        ++removeCalls;
        return nextOutcome();
    }

    [[nodiscard]] application::FileAssociationOutcome nextOutcome() const {
        if (failNext) {
            return application::FileAssociationOutcome{false, nextError};
        }
        return application::FileAssociationOutcome{true, {}};
    }

    application::FileAssociationStatus status;
    bool failNext = false;
    std::string nextError;
    int registerCalls = 0;
    int settingsCalls = 0;
    int repairCalls = 0;
    int removeCalls = 0;
};
class BindingLoopCounter final {
public:
    BindingLoopCounter();
    ~BindingLoopCounter();
    BindingLoopCounter(const BindingLoopCounter&) = delete;
    BindingLoopCounter& operator=(const BindingLoopCounter&) = delete;
    BindingLoopCounter(BindingLoopCounter&&) = delete;
    BindingLoopCounter& operator=(BindingLoopCounter&&) = delete;

    [[nodiscard]] int count() const;
};

// The loop rule has to hold for every case in this binary, at whatever size the case happens to
// use, and it must not depend on an evidence file being written: this environment runs the handler
// for the whole suite and turns any loop into a teardown failure.
class BindingLoopEnvironment final : public ::testing::Environment {
public:
    void SetUp() override;
    void TearDown() override;

private:
    std::unique_ptr<BindingLoopCounter> counter_;
};

// Shared QML/controller harness for the workspace-routing contracts. It keeps the two-source
// video session, the still-image controller and the folder model alive for the whole test.

class WorkspaceHarness final {
public:
    WorkspaceHarness() {
        snapshot->graphicsReady = true;
        snapshot->sessionState = domain::SessionState::kReady;
        snapshot->playbackState = domain::PlaybackState::kPaused;
        snapshot->displayedFrame = domain::FrameId{41};
        snapshot->canonicalFrameCount = 100U;
        snapshot->sources = {
            application::SessionSourceView{
                .sourceId = 0U,
                .role = domain::ComparisonRole::kReference,
                .displayName = "A",
            },
            application::SessionSourceView{
                .sourceId = 1U,
                .role = domain::ComparisonRole::kPrediction,
                .displayName = "B",
            },
        };
        snapshot->presentedSources = {
            application::PresentedSourceState{
                .sourceId = 0U,
                .sourceFrameId = domain::FrameId{41},
                .matchKind = application::FrameMatchKind::ExactIndex,
            },
            application::PresentedSourceState{
                .sourceId = 1U,
                .sourceFrameId = domain::FrameId{41},
                .matchKind = application::FrameMatchKind::ExactIndex,
            },
        };
        controller = std::make_unique<ReviewController>(ReviewController::Dependencies{
            .submit =
                [this](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [this] { return snapshot; },
            .takeCompletedCommands =
                [this] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        });
        shell = std::make_unique<ReviewShellController>(*controller, preferences);
        facade = std::make_unique<ReviewSessionFacade>(*controller, preferences, *shell);
        folderPairs.setAsyncPairOpener(
            [this](const QUrl& primary, const QUrl& secondary, const int pairId, QString* error) {
                if (imageTasks) {
                    return imageTasks->requestOpenPairInActiveTask(
                        primary, secondary, pairId, error);
                }
                const int requestId = imageReview.requestOpenPair(primary, secondary, pairId);
                if (requestId <= 0 && error != nullptr) {
                    *error = imageReview.errorText();
                }
                return requestId;
            });
        folderPairs.setAsyncPairCancel([this](const int requestId) {
            if (imageTasks) {
                imageTasks->cancelOpenRequest(requestId);
                return;
            }
            imageReview.cancelOpenRequest(requestId);
        });
        folderPairs.setSingleSideOpener([this](const QUrl& url, const int row, QString* error) {
            if (imageTasks) {
                return imageTasks->requestOpenPrimaryInActiveTask(url, row, error);
            }
            const int requestId = imageReview.requestOpenPrimary(url, row);
            if (requestId <= 0 && error != nullptr) {
                *error = imageReview.errorText();
            }
            return requestId;
        });
    }

    [[nodiscard]] bool create() {
        const QString importPath =
            QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml"));
        engine.addImportPath(importPath);
        // The layout contracts are written against the 960 px design width, and the window clamps
        // itself to whatever screen it is on. Publishing a virtual screen keeps those contracts
        // measuring the design on any display instead of failing on a small or high-scale screen.
        engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenWidth"), 1440);
        engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenHeight"), 900);
        engine.rootContext()->setContextProperty(QStringLiteral("reviewController"),
                                                 controller.get());
        engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
        engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), shell.get());
        engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), facade.get());
        engine.rootContext()->setContextProperty(QStringLiteral("imageFolderPairs"), &folderPairs);
        engine.rootContext()->setContextProperty(QStringLiteral("imageFolderCursor"),
                                                 &imageFolderCursor);
        if (withVideoFolder) {
            videoFolder.attachPreferences(preferences);
            videoFolder.attachPlayback(*controller, *shell);
            engine.rootContext()->setContextProperty(QStringLiteral("videoFolder"), &videoFolder);
        }
        if (withVideoTasks) {
            // The composition root publishes the video task host exactly like imageTasks;
            // harnesses that predate it keep the legacy single-session open paths.
            videoTasks = std::make_unique<VideoTaskHost>();
            engine.rootContext()->setContextProperty(QStringLiteral("videoTasks"),
                                                     videoTasks.get());
        }
        if (withImageTasks) {
            imageTasks = std::make_unique<ImageTaskHost>(&imageReview);
            engine.rootContext()->setContextProperty(QStringLiteral("imageTasks"),
                                                     imageTasks.get());
            engine.addImageProvider(
                QStringLiteral("vcs-review"),
                new ReviewImageProvider(&imageReview,
                                        [host = imageTasks.get()](const QString& token) {
                                            return host->controllerForToken(token);
                                        }));
            QObject::connect(imageTasks.get(),
                             &ImageTaskHost::controllerOpenFinished,
                             &folderPairs,
                             [this](const int requestId,
                                    const int pairId,
                                    const bool success,
                                    const QString& error) {
                                 if (pairId >= 0) {
                                     folderPairs.completePairOpen(
                                         static_cast<quint64>(requestId), success, error);
                                     folderPairs.completeSingleSideOpen(
                                         static_cast<quint64>(requestId), success, error);
                                 }
                             });
        } else {
            engine.addImageProvider(QStringLiteral("vcs-review"),
                                    new ReviewImageProvider(&imageReview));
            QObject::connect(&imageReview,
                             &ImageReviewController::openFinished,
                             &folderPairs,
                             [this](const int requestId,
                                    const int pairId,
                                    const bool success,
                                    const QString& error) {
                                 if (pairId >= 0) {
                                     folderPairs.completePairOpen(
                                         static_cast<quint64>(requestId), success, error);
                                     folderPairs.completeSingleSideOpen(
                                         static_cast<quint64>(requestId), success, error);
                                 }
                             });
        }
        if (withImageEdit) {
            imageEdit.setSourceImageProvider([this](const int slot) {
                ImageReviewController* const active =
                    imageTasks ? imageTasks->activeController() : &imageReview;
                return active != nullptr ? active->rawImageForSlot(slot) : QImage{};
            });
            engine.rootContext()->setContextProperty(QStringLiteral("imageEdit"), &imageEdit);
            engine.addImageProvider(QStringLiteral("dvs-edit"), new EditImageProvider(&imageEdit));
        }
        if (withClipExport) {
            clipExport = std::make_unique<ClipExportController>(ClipExportController::Dependencies{
                .snapshot = [this] { return snapshot; },
                .exporter = clipExporter,
            });
            engine.rootContext()->setContextProperty(QStringLiteral("clipExport"),
                                                     clipExport.get());
        }
        if (withIssueLog) {
            issueLog.setReviewController(controller.get());
            issueLog.setPreferences(&preferences);
            issueLog.setFolderModel(&folderPairs);
            issueLog.setImageController(&imageReview);
            engine.rootContext()->setContextProperty(QStringLiteral("issueLog"), &issueLog);
        }
        if (withInterpolationProtocol) {
            interpolationProtocol.setReviewController(controller.get());
            engine.rootContext()->setContextProperty(QStringLiteral("interpolationProtocol"),
                                                     &interpolationProtocol);
        }
        if (withFileAssociation) {
            fileAssociation = std::make_unique<FileAssociationController>(fileAssociationService);
            engine.rootContext()->setContextProperty(QStringLiteral("fileAssociation"),
                                                     fileAssociation.get());
        }
        if (withPreviewThumbnails) {
            // V04 nearby-frames batch contract: a QML stub stands in for the composition
            // root's PreviewThumbnailController. It records requestBatch/cancelBatch calls
            // where the C++ side can read them and serves decodable image URLs through a
            // registered provider, so the card's crop and batch wiring run for real.
            QQmlComponent stubComponent{&engine};
            stubComponent.setData(QStringLiteral(R"qml(
import QtQuick
QtObject {
    property int generation: 3
    property var batchCalls: []
    property int cancelCount: 0
    property var framesReady: []
    function requestBatch(frames) {
        const copy = [];
        for (let i = 0; i < frames.length; ++i)
            copy.push(frames[i]);
        batchCalls = batchCalls.concat([copy]);
    }
    function cancelBatch() {
        cancelCount = cancelCount + 1;
    }
    function request(frame) {
    }
    function urlForFrame(frame) {
        return framesReady.indexOf(frame) >= 0 ? "image://nearby-strip-test/" + frame : "";
    }
    function hasThumbnail(frame) {
        return framesReady.indexOf(frame) >= 0;
    }
    function thumbnailSourceSize(frame) {
        return framesReady.indexOf(frame) >= 0 ? Qt.size(100, 50) : Qt.size(0, 0);
    }
}
)qml")
                                      .toUtf8(),
                                  QUrl{});
            previewThumbnailsStub.reset(stubComponent.create());
            if (previewThumbnailsStub == nullptr) {
                error = componentErrors(stubComponent);
                return false;
            }
            engine.addImageProvider(QStringLiteral("nearby-strip-test"),
                                    new SolidThumbnailProvider);
            engine.rootContext()->setContextProperty(QStringLiteral("previewThumbnails"),
                                                     previewThumbnailsStub.get());
        }
        QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
        if (component.status() != QQmlComponent::Ready) {
            error = componentErrors(component);
            return false;
        }
        root.reset(component.createWithInitialProperties(
            pilotWindowProperties(imageReview, colorClipboard)));
        if (!root) {
            error = componentErrors(component);
            return false;
        }
        window = qobject_cast<QQuickWindow*>(root.get());
        if (!window) {
            error = "Main.qml root is not a QQuickWindow";
            return false;
        }
        window->resize(1280, 800);
        settle();
        return true;
    }

    [[nodiscard]] bool commitWorkspace(const int media, const QString& identity) {
        QVariant result;
        return QMetaObject::invokeMethod(root.get(),
                                         "commitWorkspace",
                                         Q_RETURN_ARG(QVariant, result),
                                         Q_ARG(QVariant, QVariant{media}),
                                         Q_ARG(QVariant, QVariant{identity})) &&
               result.toBool();
    }

    [[nodiscard]] bool activateWorkspace(const int media) {
        QVariant result;
        return QMetaObject::invokeMethod(root.get(),
                                         "activateWorkspace",
                                         Q_RETURN_ARG(QVariant, result),
                                         Q_ARG(QVariant, QVariant{media})) &&
               result.toBool();
    }

    [[nodiscard]] bool beginWorkspaceOpen(const int media) {
        QVariant result;
        return QMetaObject::invokeMethod(root.get(),
                                         "beginWorkspaceOpen",
                                         Q_RETURN_ARG(QVariant, result),
                                         Q_ARG(QVariant, QVariant{media})) &&
               result.toBool();
    }

    [[nodiscard]] bool cancelWorkspaceOpen() {
        QVariant result;
        return QMetaObject::invokeMethod(
                   root.get(), "cancelWorkspaceOpen", Q_RETURN_ARG(QVariant, result)) &&
               result.toBool();
    }

    void settle(const int iterations = 5) {
        for (int iteration = 0; iteration < iterations; ++iteration) {
            QCoreApplication::processEvents();
        }
    }

    // settle() only drains the queue, so a 100-120 ms colour Behavior is still at its start
    // colour when grabWindow() runs; evidence captures wait the transitions out first.
    void settleAnimations(const int milliseconds = 250) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < milliseconds) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(5U);
        }
    }

    template <typename Predicate>
    [[nodiscard]] bool waitUntil(Predicate predicate, const int timeoutMilliseconds = 8000) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed() < timeoutMilliseconds) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
            QThread::msleep(1U);
        }
        return predicate();
    }

    std::shared_ptr<application::SessionSnapshot> snapshot =
        std::make_shared<application::SessionSnapshot>();
    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    std::unique_ptr<ReviewController> controller;
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    std::unique_ptr<ReviewShellController> shell;
    std::unique_ptr<ReviewSessionFacade> facade;
    ImageReviewController imageReview;
    std::unique_ptr<ImageTaskHost> imageTasks;
    bool withImageTasks = false;
    // Video task tabs (docs/plans/video-task-tabs-design.md): the host is opt-in so the
    // harnesses that predate it keep their exact single-session expectations.
    std::unique_ptr<VideoTaskHost> videoTasks;
    bool withVideoTasks = false;
    // The root's required clipboard service; the copy tests assert through the real
    // clipboard the adapter writes to.
    ColorClipboardController colorClipboard;
    ImageFolderPairModel folderPairs;
    // FLOW3: the harness exposes the same directory cursor the composition root installs, so
    // the arrow-key path is exercised against a real cursor rather than a mock.
    ImageFolderCursor imageFolderCursor;
    VideoFolderModel videoFolder;
    bool withVideoFolder = false;
    // Step-3 editing stays opt-in so harnesses that predate it keep their exact layout.
    ImageEditController imageEdit;
    bool withImageEdit = false;
    // Clip export is opt-in for the same reason, and for one more: with no exporter the context
    // property is absent, which is exactly the composition-root state the transport must survive.
    std::shared_ptr<RecordingClipExporter> clipExporter = std::make_shared<RecordingClipExporter>();
    std::unique_ptr<ClipExportController> clipExport;
    bool withClipExport = false;
    // The issue log is also opt-in: only the composition root publishes one, and its absence
    // is a state M-key and the panel must survive without errors. The repository below records
    // what reached persistence so the save contract (JSON destination, media refusal) can be
    // exercised through QML; it keeps no document, and nothing writes to disk.
    ContractIssueRepository issueRecordRepository;
    IssueLogController issueLog{&issueRecordRepository};
    bool withIssueLog = false;
    // P03 protocol navigation is opt-in for the same reason: only the composition root publishes
    // the controller, and its absence is a state the transport must survive with the protocol
    // row hidden.
    ContractProtocolRepository protocolRepository;
    InterpolationProtocolController interpolationProtocol{&protocolRepository};
    bool withInterpolationProtocol = false;
    // V04 nearby-frames strip contract: opt-in stub for the composition root's
    // "previewThumbnails" context object (see create()).
    std::unique_ptr<QObject> previewThumbnailsStub;
    bool withPreviewThumbnails = false;
    // I03 file-association dialog contract: opt-in for the same reason as the other optional
    // context objects - only the composition root publishes a real controller.
    std::shared_ptr<ContractFileAssociationService> fileAssociationService =
        std::make_shared<ContractFileAssociationService>();
    std::unique_ptr<FileAssociationController> fileAssociation;
    bool withFileAssociation = false;
    QQmlEngine engine;
    std::unique_ptr<QObject> root;
    QQuickWindow* window = nullptr;
    std::string error;
};

// Video task tabs: drives the open command the QML just submitted through the fake media
// backend - installs the validated set, succeeds the terminal, settles - the same steps the
// startup tests spell out inline. The terminal targets the LAST OpenComparisonCommand by
// identity, because every publish also triggers the preference replays (continuity, pair,
// range) that submit their own commands after the open. `referenceSlot` must match what the
// intent requested so the projected session facts agree with the recorded task key.
[[nodiscard]] inline bool succeedPendingVideoOpen(WorkspaceHarness& harness,
                                                  const std::vector<std::filesystem::path>& paths,
                                                  const std::size_t referenceSlot = 0U) {
    const auto rate = domain::RationalRate::create(30, 1);
    if (!rate.hasValue()) {
        return false;
    }
    const auto openCommand =
        std::find_if(harness.submitted.rbegin(),
                     harness.submitted.rend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::OpenComparisonCommand>(command);
                     });
    if (openCommand == harness.submitted.rend()) {
        return false;
    }
    if (!installValidatedVideoSet(
            harness.snapshot, paths, rate.value(), 100, 3'333'334, referenceSlot)) {
        return false;
    }
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(*openCommand),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    return true;
}

// P05 shared shape: a three-source session (A/B candidates, GT identified on slot 2) with the
// full controller/preferences/shell/facade stack the mode bar and the canvas-focus switch live
// in. identifyReferenceSlot() builds the validated comparison, which is what gives the shell
// frozen source identities to focus on.
class ThreeSourceFocusHarness final {
public:
    ThreeSourceFocusHarness() {
        snapshot->graphicsReady = true;
        snapshot->sessionState = domain::SessionState::kReady;
        snapshot->playbackState = domain::PlaybackState::kPaused;
        snapshot->displayedFrame = domain::FrameId{41};
        snapshot->canonicalFrameCount = 100U;
        snapshot->sources = {
            application::SessionSourceView{
                .sourceId = 0U,
                .role = domain::ComparisonRole::kPrediction,
                .displayName = "A",
            },
            application::SessionSourceView{
                .sourceId = 1U,
                .role = domain::ComparisonRole::kPrediction,
                .displayName = "B",
            },
            application::SessionSourceView{
                .sourceId = 2U,
                .role = domain::ComparisonRole::kReference,
                .displayName = "C",
            },
        };
        for (const auto& view : snapshot->sources) {
            snapshot->presentedSources.push_back(application::PresentedSourceState{
                .sourceId = view.sourceId,
                .sourceFrameId = domain::FrameId{41},
                .matchKind = application::FrameMatchKind::ExactIndex,
            });
        }
        identifyReferenceSlot(snapshot, 2);
        controller = std::make_unique<ReviewController>(ReviewController::Dependencies{
            .submit =
                [this](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [this] { return snapshot; },
            // Same fake-port completion WorkspaceHarness offers: a test that needs a
            // submitted command to land pushes a terminal here (the
            // TAlternatesTheActualThreeSourcePairWithRealKeys precedent), while tests that
            // never push keep the old always-empty behaviour.
            .takeCompletedCommands =
                [this] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        });
        shell = std::make_unique<ReviewShellController>(*controller, preferences);
        facade = std::make_unique<ReviewSessionFacade>(*controller, preferences, *shell);
    }

    [[nodiscard]] bool create() {
        const QString importPath =
            QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml"));
        engine.addImportPath(importPath);
        // The layout contracts are written against the 960 px design width, and the window clamps
        // itself to whatever screen it is on. Publishing a virtual screen keeps those contracts
        // measuring the design on any display instead of failing on a small or high-scale screen.
        engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenWidth"), 1440);
        engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenHeight"), 900);
        engine.rootContext()->setContextProperty(QStringLiteral("reviewController"),
                                                 controller.get());
        engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
        engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), shell.get());
        engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), facade.get());
        QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
        if (component.status() != QQmlComponent::Ready) {
            error = componentErrors(component);
            return false;
        }
        root.reset(component.createWithInitialProperties(defaultPilotWindowProperties()));
        if (!root) {
            error = componentErrors(component);
            return false;
        }
        window = qobject_cast<QQuickWindow*>(root.get());
        if (window == nullptr) {
            error = "Main.qml root is not a QQuickWindow";
            return false;
        }
        window->resize(1440, 900);
        window->show();
        for (int iteration = 0; iteration < 5; ++iteration) {
            QCoreApplication::processEvents();
        }
        return true;
    }

    // Same settling ladder WorkspaceHarness uses: settle() drains the queued events, while
    // settleAnimations() spends real wall-clock time so the platform window can deliver the
    // asynchronously-applied geometry (a resize is not reflected in window->height() until
    // the platform event lands - DPI-dependent, observed at 175% in the S4 gate run).
    void settle(const int iterations = 5) {
        for (int iteration = 0; iteration < iterations; ++iteration) {
            QCoreApplication::processEvents();
        }
    }

    void settleAnimations(const int milliseconds = 250) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < milliseconds) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(5U);
        }
    }

    std::shared_ptr<application::SessionSnapshot> snapshot =
        std::make_shared<application::SessionSnapshot>();
    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    std::unique_ptr<ReviewController> controller;
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    std::unique_ptr<ReviewShellController> shell;
    std::unique_ptr<ReviewSessionFacade> facade;
    QQmlEngine engine;
    std::unique_ptr<QObject> root;
    QQuickWindow* window = nullptr;
    std::string error;
};

// P05: installs the wiring a future Main.qml handler will own - the mode bar's
// fullCanvasFocusRequested signal forwarded into the shell action, with every crossing request
// recorded on the relay (calls / lastRequest / lastSlot) so tests can assert exactly what left
// the QML component.
[[nodiscard]] inline std::unique_ptr<QObject>
installFocusWiring(QQmlEngine& engine, QQuickItem* bar, ReviewShellController& shell) {
    QQmlComponent component{&engine};
    component.setData(QByteArrayLiteral("import QtQml\n"
                                        "QtObject {\n"
                                        "    property var source: null\n"
                                        "    property var session: null\n"
                                        "    property int calls: 0\n"
                                        "    property int lastRequest: -99\n"
                                        "    property int lastSlot: -99\n"
                                        "    function connectNow() {\n"
                                        "        source.fullCanvasFocusRequested.connect("
                                        "function(requestCode, sourceSlot) {\n"
                                        "            calls += 1;\n"
                                        "            lastRequest = requestCode;\n"
                                        "            lastSlot = sourceSlot;\n"
                                        "            session.requestCanvasFocus(requestCode, "
                                        "sourceSlot);\n"
                                        "        });\n"
                                        "    }\n"
                                        "}\n"),
                      QUrl{});
    if (component.status() != QQmlComponent::Ready) {
        return nullptr;
    }
    std::unique_ptr<QObject> relay{component.create()};
    if (relay == nullptr) {
        return nullptr;
    }
    relay->setProperty("source", QVariant::fromValue(bar));
    relay->setProperty("session", QVariant::fromValue(&shell));
    if (!QMetaObject::invokeMethod(relay.get(), "connectNow")) {
        return nullptr;
    }
    return relay;
}

} // namespace dvs::ui
