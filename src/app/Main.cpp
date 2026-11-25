#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "dvs/application/PlaybackTrace.h"
#include "dvs/application/SessionSnapshot.h"
#include "dvs/media/ImageColorProfileProbe.h"
#include "dvs/media/StillImageDecoder.h"
#include "dvs/persistence/InterpolationProtocolRepository.h"
#include "dvs/platform/ProcessTelemetry.h"
#include "dvs/platform/TraceSink.h"
#include "dvs/shell/ExplorerCommandRegistration.h"
#include "dvs/ui/ComparisonSurface.h"
#include "dvs/ui/DesktopApplication.h"
#include "dvs/ui/GraphicsBackend.h"
#include "dvs/ui/ImageFolderPairModel.h"
#include "dvs/ui/ImageReviewController.h"
#include "dvs/ui/PairMetricsController.h"
#include "dvs/ui/PreviewThumbnailController.h"
#include "dvs/ui/ReviewController.h"
#include "dvs/ui/ReviewPreferencesController.h"
#include "dvs/ui/SourceListModel.h"
#include "dvs/ui/StartupMilestone.h"

#include "EvidenceIdentityJson.h"
#include "FileAssociationService.h"
#include "PlaybackTraceEnvironment.h"
#include "ReviewRuntime.h"
#include "StartupFailureReporter.h"
#include "StartupRequest.h"
#include "StartupRequestBroker.h"
#include "StartupRequestDispatch.h"
#include "evidence/EvidenceCommon.h"
#include "evidence/ImageFolderEvidence.h"
#include "evidence/PerformanceHarness.h"
#include "evidence/PopupPixelProbe.h"
#include "evidence/UpgradeSettingsSmoke.h"
#include "evidence/VideoEvidence.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringList>
#include <QTimer>
#include <QUrl>

#include <Windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

// The evidence harnesses' shared helpers live in evidence/EvidenceCommon.h now that the
// first harness has been extracted; the remaining ones keep their existing text.
using dvs::app::evidence::brightPixelRatio;
using dvs::app::evidence::hasReviewError;
using dvs::app::evidence::installPlaybackTrace;
using dvs::app::evidence::localFileUrl;
using dvs::app::evidence::SmokeSources;
using dvs::app::evidence::TailSummary;
using dvs::app::evidence::writeStandardError;

enum class SmokeStage : std::uint8_t {
    WaitingForGraphics,
    WaitingForFirstFrame,
    WaitingForNextFrame,
    WaitingForPreviousFrame,
    WaitingForLastFrame,
    WaitingForReturnToFirst,
    WaitingForPlaybackAdvance,
    WaitingForPlaybackPause,
    WaitingForPlaybackReturnToFirst,
    WaitingForFocusedComboShortcuts,
    WaitingForShortcutLast,
    WaitingForShortcutFirst,
    WaitingForShortcutNext,
    WaitingForShortcutPrevious,
    WaitingForLargeStepForward,
    WaitingForLargeStepBackward,
    WaitingForTimelineMiddle,
    WaitingForTimelineLast,
    WaitingForLocalizedError,
};

// What goes into the startup log when a request could not be opened. It names the sources, because
// "the request failed" on its own cannot be told apart from any other launch that failed, and the
// file is the part a user recognises.
[[nodiscard]] std::string describeStartupRequestFailure(const dvs::app::StartupRequest& request) {
    std::string detail = "The requested startup action could not be opened.";
    detail += " kind=";
    detail += request.kind == dvs::app::StartupRequest::Kind::Compare ? "compare" : "play-single";
    detail += " sources=";
    detail += std::to_string(request.sources.size());
    for (const std::filesystem::path& source : request.sources) {
        detail += " |";
        detail += source.string();
    }
    return detail;
}

[[nodiscard]] bool applyStartupRequest(const dvs::app::StartupRequest& request,
                                       dvs::ui::DesktopApplication& desktop) {
    switch (request.kind) {
    case dvs::app::StartupRequest::Kind::Empty:
        desktop.activateWindow();
        return true;
    case dvs::app::StartupRequest::Kind::PlaySingle:
    case dvs::app::StartupRequest::Kind::Compare: {
        QList<QUrl> sources;
        sources.reserve(static_cast<qsizetype>(request.sources.size()));
        for (const auto& source : request.sources) {
            sources.push_back(localFileUrl(source));
        }
        if (!desktop.enqueueStartupRequest(static_cast<int>(request.kind), sources)) {
            return false;
        }
        // Raised only once the session has taken the request: a request that is still waiting is
        // offered again, and bringing the window forward for every attempt would be a flicker the
        // user never asked for.
        desktop.activateWindow();
        return true;
    }
    }
    return false;
}

[[nodiscard]] int
runDesktop(int& argc,
           char** argv,
           const bool smokeMode,
           const std::optional<SmokeSources>& smokeSources = std::nullopt,
           const bool shutdownDuringOpen = false,
           const std::optional<std::filesystem::path>& stillImage = std::nullopt) {
    dvs::ui::markStartupMilestone("runDesktop-enter");
    dvs::ui::configureGraphicsBackend();
    dvs::ui::markStartupMilestone("graphics-backend");
    if (stillImage.has_value()) {
        std::ofstream early{
            std::filesystem::path{std::filesystem::temp_directory_path() / "dvs_still_open.log"}};
        early << "START " << stillImage->string() << '\n';
    }
    // P03 protocol import: the stateless repository is constructed here because only the
    // composition root may build persistence adapters. It is declared before the window so it
    // outlives every QML object that holds the controller which points at it.
    dvs::persistence::InterpolationProtocolRepository interpolationProtocolRepository;
    dvs::ui::DesktopApplication desktop{
        argc,
        argv,
        dvs::ui::DesktopApplicationOptions{
            .smokeMode = smokeMode,
            .preferSoftwareDevice = smokeMode,
        },
    };
    dvs::ui::markStartupMilestone("qguiapplication");
    std::unique_ptr<dvs::app::StartupRequestBroker> startupBroker;
    dvs::app::StartupRequest startupRequest;
    if (!smokeMode && !stillImage.has_value()) {
        const dvs::app::StartupRequestParseResult parsed =
            dvs::app::parseStartupRequest(QCoreApplication::arguments());
        if (!parsed) {
            return dvs::app::reportFatalStartup(parsed.error.toStdString(), false);
        }
        startupRequest = *parsed.request;
        startupBroker = std::make_unique<dvs::app::StartupRequestBroker>();
        const auto brokerResult = startupBroker->startOrForward(startupRequest);
        if (brokerResult == dvs::app::StartupRequestBroker::StartResult::Forwarded) {
            return EXIT_SUCCESS;
        }
        if (brokerResult == dvs::app::StartupRequestBroker::StartResult::Failed) {
            return dvs::app::reportFatalStartup(
                "The CompareStation startup request broker could not be initialized.", false);
        }
    }
    dvs::ui::markStartupMilestone("broker");
    std::unique_ptr<dvs::app::ReviewRuntime> runtime = dvs::app::ReviewRuntime::create();
    dvs::ui::markStartupMilestone("runtime-create");
    if (!runtime || runtime->controller() == nullptr || runtime->preferences() == nullptr) {
        std::cerr << "DVS_UI_LOAD_FAILED\n";
        return dvs::app::reportFatalStartup("DVS_UI_LOAD_FAILED", smokeMode);
    }
    desktop.setIssueRecordRepository(runtime->issueRecordRepository());
    desktop.setClipExporter(runtime->clipExporter());
    desktop.setSampleExporter(runtime->sampleExporter());
    desktop.setInterpolationProtocolRepository(&interpolationProtocolRepository);
    // I03 default-app registration: the shell adapter is constructed here for the same reason -
    // only the composition root may build concrete adapters - and writes nothing until the user
    // acts in the settings dialog.
    desktop.setFileAssociationService(
        std::make_shared<dvs::app::FileAssociationService>(DVS_PROJECT_VERSION));
    if (!desktop.load(
            *runtime->controller(),
            *runtime->preferences(),
            [&runtime](dvs::ui::ComparisonSurface& surface) {
                return runtime->attachSurface(surface);
            },
            runtime->pairMetrics(),
            runtime->previewThumbnails())) {
        std::cerr << "DVS_UI_LOAD_FAILED\n";
        if (runtime) {
            runtime->prepareForSceneGraphRelease();
        }
        desktop.releaseSceneGraph();
        if (runtime && !runtime->shutdownAfterSceneGraphRelease()) {
            std::cerr << "DVS_RUNTIME_SHUTDOWN_TIMEOUT\n" << std::flush;
            static_cast<void>(dvs::app::reportFatalStartup(
                "DVS_UI_LOAD_FAILED; DVS_RUNTIME_SHUTDOWN_TIMEOUT", smokeMode));
            std::_Exit(EXIT_FAILURE);
        }
        return dvs::app::reportFatalStartup("DVS_UI_LOAD_FAILED", smokeMode);
    }
    dvs::ui::markStartupMilestone("qml-load-returned");
    // The package has no installer, so the per-user Explorer entry is created here. This runs only
    // for a real session - every smoke and test mode sets smokeMode - and it repairs the keys when
    // the unpacked directory moved, which is the failure that used to leave the menu entry silently
    // missing. A refused registry write must never stop a start.
    //
    // Measured at ~18 ms of synchronous registry work on the GUI thread, sitting between the first
    // presented frame and the event loop - i.e. straight inside the window-appearance budget. It is
    // now a worker: the work itself is unchanged (same call, same repair rule, failure still only
    // logged), it is simply no longer serialised in front of `exec`. The thread is joined when
    // runDesktop returns, so a session can never exit while a registration write is in flight.
    // The milestone stays on the main path and now measures the spawn, not the work.
    std::jthread shellRegistration;
    if (!smokeMode) {
        shellRegistration = std::jthread([] {
            const dvs::shell::ExplorerRegistrationResult registration =
                dvs::shell::ensureRunningInstallationRegistered(DVS_PROJECT_VERSION);
            if (registration.state == dvs::shell::ExplorerRegistrationState::Failed) {
                writeStandardError("DVS_SHELL_REGISTRATION_FAILED " + registration.error + "\n");
            }
        });
        dvs::ui::markStartupMilestone("shell-registration");
    }
    // The request that came with the launch is answered here, and a request that a running instance
    // forwards later is answered by the same dispatcher. Offering it once, at this fixed point, was
    // a race the user lost whenever the review session had not adopted its graphics device yet: the
    // session refuses an open until it can, and the refusal ended the process. The dispatcher keeps
    // offering instead, and a request the session really cannot take is reported without closing
    // the window the user is already looking at.
    std::unique_ptr<dvs::app::StartupRequestDispatcher> startupDispatcher;
    if (!smokeMode && !stillImage.has_value()) {
        startupDispatcher = std::make_unique<dvs::app::StartupRequestDispatcher>(
            [&desktop](const dvs::app::StartupRequest& request) {
                return applyStartupRequest(request, desktop);
            },
            [controller = runtime->controller()] { return controller->canOpen(); },
            [](const dvs::app::StartupRequest& request) {
                dvs::app::logStartupProblem(describeStartupRequestFailure(request));
            });
        if (startupDispatcher->submit(startupRequest)) {
            dvs::ui::markStartupMilestone("startup-request");
        } else {
            writeStandardError("DVS_STARTUP_REQUEST_DROPPED\n");
        }
    }
    if (stillImage.has_value()) {
        std::ofstream log{
            std::filesystem::path{std::filesystem::temp_directory_path() / "dvs_still_open.log"},
            std::ios::app};
        log << "AFTER_LOAD\n";
        const bool opened = desktop.openStillImageForAutomation(localFileUrl(*stillImage));
        log << (opened ? "OK\n" : "FAILED\n") << stillImage->string() << '\n';
        writeStandardError(opened ? "DVS_STILL_OPEN_OK\n" : "DVS_STILL_OPEN_FAILED\n");
        if (!opened) {
            std::cerr << "still=" << stillImage->string() << '\n' << std::flush;
        }
        const int exitCode = opened ? EXIT_SUCCESS : EXIT_FAILURE;
        QTimer::singleShot(opened ? 300 : 0, QCoreApplication::instance(), [&desktop, exitCode] {
            desktop.exit(exitCode);
        });
    }
    if (startupBroker) {
        if (startupDispatcher) {
            // A forwarded request goes through the same queue as the one this process started
            // with. Answering it here is what stops the process that forwarded it from reporting a
            // failure when this instance is briefly busy: it is accepted, and applied when the
            // session can take it.
            startupBroker->setRequestHandler(
                [dispatcher = startupDispatcher.get()](const dvs::app::StartupRequest& request) {
                    return dispatcher->submit(request);
                });
        } else {
            startupBroker->setRequestHandler([&desktop](const dvs::app::StartupRequest& request) {
                return applyStartupRequest(request, desktop);
            });
        }
    }
    QTimer smokePoll;
    QTimer smokeTimeout;
    SmokeStage smokeStage = SmokeStage::WaitingForGraphics;
    bool smokeCompleted = false;
    if (smokeMode) {
        smokePoll.setInterval(5);
        QObject::connect(&smokePoll, &QTimer::timeout, runtime->controller(), [&] {
            dvs::ui::ReviewController& controller = *runtime->controller();
            if (smokeStage != SmokeStage::WaitingForLocalizedError && hasReviewError(controller) &&
                !controller.busy()) {
                std::cerr << "DVS_UI_SMOKE_MEDIA_ERROR"
                          << " stage=" << static_cast<int>(smokeStage)
                          << " sourceA=" << controller.sourceAErrorKey().toStdString()
                          << " sourceB=" << controller.sourceBErrorKey().toStdString()
                          << " sourceC=" << controller.sourceCErrorKey().toStdString()
                          << " comparison=" << controller.pairErrorKey().toStdString()
                          << " detail=" << controller.lastErrorTechnicalDetail().toStdString()
                          << '\n';
                desktop.exit(EXIT_FAILURE);
                return;
            }

            switch (smokeStage) {
            case SmokeStage::WaitingForGraphics: {
                if (!controller.graphicsReady()) {
                    return;
                }
                if (!smokeSources.has_value()) {
                    smokeCompleted = true;
                    desktop.exit(EXIT_SUCCESS);
                    return;
                }
                QList<QUrl> sources{localFileUrl(smokeSources->first)};
                if (smokeSources->second.has_value()) {
                    sources.push_back(localFileUrl(*smokeSources->second));
                }
                if (smokeSources->third.has_value()) {
                    sources.push_back(localFileUrl(*smokeSources->third));
                }
                const bool openAccepted = desktop.openSourcesForAutomation(sources);
                if (!openAccepted) {
                    std::cerr << "DVS_UI_SMOKE_OPEN_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForFirstFrame;
                if (shutdownDuringOpen) {
                    if (!controller.busy()) {
                        std::cerr << "DVS_UI_SHUTDOWN_SMOKE_OPEN_NOT_PENDING\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeCompleted = true;
                    desktop.exit(EXIT_SUCCESS);
                }
                return;
            }
            case SmokeStage::WaitingForFirstFrame:
                if (controller.busy() || controller.currentFrame() != 0) {
                    return;
                }
                if (!desktop.clickControlForAutomation("nextButton")) {
                    std::cerr << "DVS_UI_SMOKE_NEXT_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForNextFrame;
                return;
            case SmokeStage::WaitingForNextFrame:
                if (controller.busy() || controller.currentFrame() != 1) {
                    return;
                }
                if (!desktop.clickControlForAutomation("previousButton")) {
                    std::cerr << "DVS_UI_SMOKE_PREVIOUS_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForPreviousFrame;
                return;
            case SmokeStage::WaitingForPreviousFrame:
                if (controller.busy() || controller.currentFrame() != 0) {
                    return;
                }
                if (!desktop.clickControlForAutomation("lastButton")) {
                    std::cerr << "DVS_UI_SMOKE_LAST_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForLastFrame;
                return;
            case SmokeStage::WaitingForLastFrame:
                if (controller.busy() || controller.totalFrames() == 0U ||
                    controller.currentFrame() !=
                        static_cast<qint64>(controller.totalFrames() - 1U)) {
                    return;
                }
                if (!desktop.clickControlForAutomation("firstButton")) {
                    std::cerr << "DVS_UI_SMOKE_FIRST_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForReturnToFirst;
                return;
            case SmokeStage::WaitingForReturnToFirst:
                if (controller.busy() || controller.currentFrame() != 0) {
                    return;
                }
                if (!desktop.clickControlForAutomation("playbackButton")) {
                    std::cerr << "DVS_UI_SMOKE_PLAY_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForPlaybackAdvance;
                return;
            case SmokeStage::WaitingForPlaybackAdvance:
                if (controller.currentFrame() <= 0 || !controller.canPause()) {
                    return;
                }
                if (!desktop.focusControlForAutomation("mediaViewportFocusTarget") ||
                    !desktop.sendKeyForAutomation(Qt::Key_Space)) {
                    std::cerr << "DVS_UI_SMOKE_SHORTCUT_PAUSE_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForPlaybackPause;
                return;
            case SmokeStage::WaitingForPlaybackPause:
                if (controller.playing() || !controller.canFirst()) {
                    return;
                }
                if (!desktop.clickControlForAutomation("firstButton")) {
                    std::cerr << "DVS_UI_SMOKE_PLAYBACK_FIRST_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForPlaybackReturnToFirst;
                return;
            case SmokeStage::WaitingForPlaybackReturnToFirst:
                if (controller.busy() || controller.currentFrame() != 0) {
                    return;
                }
                if (!smokeSources->second.has_value()) {
                    if (!desktop.focusControlForAutomation("mediaViewportFocusTarget") ||
                        !desktop.sendKeyForAutomation(Qt::Key_End)) {
                        std::cerr << "DVS_UI_SMOKE_SINGLE_SHORTCUT_END_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForShortcutLast;
                    return;
                }
                if (!desktop.focusControlForAutomation("sideModeButton") ||
                    !desktop.sendKeyForAutomation(Qt::Key_Space) ||
                    !desktop.sendKeyForAutomation(Qt::Key_Up)) {
                    std::cerr << "DVS_UI_SMOKE_FOCUSED_COMBO_KEYS_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForFocusedComboShortcuts;
                return;
            case SmokeStage::WaitingForFocusedComboShortcuts:
                if (controller.playing() || controller.busy() || controller.currentFrame() != 0 ||
                    !controller.canPlay()) {
                    std::cerr << "DVS_UI_SMOKE_FOCUSED_COMBO_TRIGGERED_MEDIA_SHORTCUT\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                if (!desktop.sendKeyForAutomation(Qt::Key_Escape) ||
                    !desktop.focusControlForAutomation("mediaViewportFocusTarget") ||
                    !desktop.sendKeyForAutomation(Qt::Key_End)) {
                    std::cerr << "DVS_UI_SMOKE_SHORTCUT_END_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForShortcutLast;
                return;
            case SmokeStage::WaitingForShortcutLast:
                if (controller.busy() || controller.totalFrames() == 0U ||
                    controller.currentFrame() !=
                        static_cast<qint64>(controller.totalFrames() - 1U)) {
                    return;
                }
                if (!desktop.sendKeyForAutomation(Qt::Key_Home)) {
                    std::cerr << "DVS_UI_SMOKE_SHORTCUT_HOME_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForShortcutFirst;
                return;
            case SmokeStage::WaitingForShortcutFirst:
                if (controller.busy() || controller.currentFrame() != 0) {
                    return;
                }
                // A/D are exact previous/next in every shortcut preset. Arrow keys intentionally
                // change meaning in the Premiere preset, so they cannot make this smoke test
                // deterministic when it runs with the user's persisted preferences.
                if (!desktop.sendKeyForAutomation(Qt::Key_D)) {
                    std::cerr << "DVS_UI_SMOKE_SHORTCUT_NEXT_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForShortcutNext;
                return;
            case SmokeStage::WaitingForShortcutNext:
                if (controller.busy() || controller.currentFrame() != 1) {
                    return;
                }
                if (!desktop.sendKeyForAutomation(Qt::Key_A)) {
                    std::cerr << "DVS_UI_SMOKE_SHORTCUT_PREVIOUS_REJECTED\n";
                    desktop.exit(EXIT_FAILURE);
                    return;
                }
                smokeStage = SmokeStage::WaitingForShortcutPrevious;
                return;
            case SmokeStage::WaitingForShortcutPrevious:
                if (!controller.busy() && controller.currentFrame() == 0) {
                    if (!desktop.sendKeyForAutomation(Qt::Key_Right,
                                                      static_cast<int>(Qt::ShiftModifier))) {
                        std::cerr << "DVS_UI_SMOKE_SHORTCUT_SHIFT_RIGHT_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForLargeStepForward;
                }
                return;
            case SmokeStage::WaitingForLargeStepForward:
                if (!controller.busy() && controller.totalFrames() > 0U) {
                    const qint64 expected =
                        std::min<qint64>(static_cast<qint64>(controller.totalFrames() - 1U), 5);
                    if (controller.currentFrame() != expected) {
                        return;
                    }
                    if (!desktop.sendKeyForAutomation(Qt::Key_Left,
                                                      static_cast<int>(Qt::ShiftModifier))) {
                        std::cerr << "DVS_UI_SMOKE_SHORTCUT_SHIFT_LEFT_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForLargeStepBackward;
                }
                return;
            case SmokeStage::WaitingForLargeStepBackward:
                if (!controller.busy() && controller.currentFrame() == 0) {
                    if (!desktop.clickTimelineForAutomation(0.5)) {
                        std::cerr << "DVS_UI_SMOKE_TIMELINE_MIDDLE_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForTimelineMiddle;
                }
                return;
            case SmokeStage::WaitingForTimelineMiddle:
                if (!controller.busy() && controller.totalFrames() > 0U &&
                    controller.currentFrame() ==
                        static_cast<qint64>((controller.totalFrames() - 1U + 1U) / 2U)) {
                    if (!desktop.clickTimelineForAutomation(1.0)) {
                        std::cerr << "DVS_UI_SMOKE_TIMELINE_LAST_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForTimelineLast;
                }
                return;
            case SmokeStage::WaitingForTimelineLast:
                if (!controller.busy() && controller.totalFrames() > 0U &&
                    controller.currentFrame() ==
                        static_cast<qint64>(controller.totalFrames() - 1U)) {
                    if (!smokeSources->second.has_value()) {
                        smokeCompleted = true;
                        desktop.exit(EXIT_SUCCESS);
                        return;
                    }
                    std::filesystem::path missingSource = smokeSources->first;
                    missingSource += ".missing";
                    QList<QUrl> errorSources{localFileUrl(missingSource)};
                    if (smokeSources->second.has_value()) {
                        errorSources.push_back(localFileUrl(*smokeSources->second));
                    }
                    const bool errorOpenAccepted = desktop.openSourcesForAutomation(errorSources);
                    if (!errorOpenAccepted) {
                        std::cerr << "DVS_UI_SMOKE_ERROR_PATH_REJECTED\n";
                        desktop.exit(EXIT_FAILURE);
                        return;
                    }
                    smokeStage = SmokeStage::WaitingForLocalizedError;
                }
                return;
            case SmokeStage::WaitingForLocalizedError:
                if (controller.busy() || !hasReviewError(controller)) {
                    return;
                }
                if (const std::optional<std::string> detail =
                        desktop.objectStringPropertyForAutomation("frameErrorBannerDetail", "text");
                    !detail.has_value() || detail->find("source-missing") != std::string::npos ||
                    detail->find("所选源文件不存在或无法读取") == std::string::npos ||
                    desktop.objectStringPropertyForAutomation("frameErrorBanner", "visible") !=
                        std::optional<std::string>{"true"} ||
                    desktop.objectStringPropertyForAutomation("statusOverlay", "visible") !=
                        std::optional<std::string>{"false"}) {
                    std::cerr << "DVS_UI_SMOKE_ERROR_NOT_LOCALIZED\n";
                    desktop.exit(EXIT_FAILURE);
                } else {
                    smokeCompleted = true;
                    desktop.exit(EXIT_SUCCESS);
                }
                return;
            }
        });
        smokeTimeout.setSingleShot(true);
        smokeTimeout.setInterval(30'000);
        QObject::connect(&smokeTimeout,
                         &QTimer::timeout,
                         runtime->controller(),
                         [&desktop, &smokeStage, controller = runtime->controller()] {
                             std::cerr
                                 << "DVS_UI_SMOKE_TIMEOUT stage=" << static_cast<int>(smokeStage)
                                 << " frame=" << controller->currentFrame()
                                 << " busy=" << controller->busy()
                                 << " canNext=" << controller->canNext() << '\n';
                             desktop.exit(EXIT_FAILURE);
                         });
        smokePoll.start();
        smokeTimeout.start();
    }

    // Default-off Phase 0 trace. The sink is drained by the background runtime shutdown work.
    installPlaybackTrace(*runtime);

    dvs::ui::markStartupMilestone("exec");
    int result = desktop.exec();
    smokePoll.stop();
    smokeTimeout.stop();
    if (smokeMode && !smokeCompleted) {
        std::cerr << "DVS_UI_SMOKE_INCOMPLETE\n";
        result = EXIT_FAILURE;
    }
    // A waiting request has nowhere left to go once the event loop has ended, and the scene graph
    // it would be offered to is about to be released.
    if (startupDispatcher) {
        startupDispatcher->stop();
    }
    runtime->prepareForSceneGraphRelease();
    desktop.releaseSceneGraph();
    if (!runtime->shutdownAfterSceneGraphRelease()) {
        std::cerr << "DVS_RUNTIME_SHUTDOWN_TIMEOUT\n" << std::flush;
        static_cast<void>(dvs::app::reportFatalStartup("DVS_RUNTIME_SHUTDOWN_TIMEOUT", smokeMode));
        std::_Exit(EXIT_FAILURE);
    }
    return result;
}
} // namespace

// Releases the decoder-owned RGBA buffer that a QImage adopted through its cleanup callback.
// Used by the still-image loader so the display image shares the decoded storage instead of
// paying a second full-frame copy.
void releaseAdoptedRgbaBuffer(void* info) {
    delete static_cast<std::vector<std::uint8_t>*>(info);
}

int main(int argc, char* argv[]) {
    // Qt imageformat plugins may omit PNG/JPEG on this deploy; route still-image open
    // through FFmpeg so File → Open image… works for common formats.
    dvs::ui::ImageReviewController::setProcessStillImageLoader(
        // Matches the fixed StillImageLoader signature; the adjacent QImage pointers are
        // the interface itself, not a caller-side mistake.
        [](const QByteArray& bytes,
           QImage* image,
           QImage* nativeImage,
           dvs::ui::StillImageSourceInfo* info,
           std::string* error) {
            if (bytes.isEmpty() || image == nullptr) {
                if (error != nullptr) {
                    *error = "Empty image payload.";
                }
                return false;
            }
            dvs::media::StillImage still;
            if (!dvs::media::decodeStillImageBytes(
                    reinterpret_cast<const std::uint8_t*>(bytes.constData()),
                    static_cast<std::size_t>(bytes.size()),
                    &still,
                    error)) {
                return false;
            }
            if (still.width <= 0 || still.height <= 0 ||
                still.rgba.size() != static_cast<std::size_t>(still.width) *
                                         static_cast<std::size_t>(still.height) * 4U) {
                if (error != nullptr) {
                    *error = "Decoded image buffer is invalid.";
                }
                return false;
            }
            // The decoder buffer is adopted, not copied: QImage takes ownership of the
            // vector's storage and releases it through the cleanup callback, so a large
            // source no longer pays a second full-frame RGBA allocation while the decoded
            // one is still alive. The previous `decoded.copy()` doubled the transient peak
            // of every still-image open on the loader worker.
            auto* const owned = new std::vector<std::uint8_t>(std::move(still.rgba));
            const QImage decoded(owned->data(),
                                 still.width,
                                 still.height,
                                 static_cast<qsizetype>(still.width) * 4,
                                 QImage::Format_RGBA8888,
                                 &releaseAdoptedRgbaBuffer,
                                 owned);
            *image = decoded;
            // Original-depth sidecar for sources beyond 8 bits: RGBA64LE is byte-identical to
            // QImage::Format_RGBA64 on little-endian, and a constructed QImage never pads rows
            // for 8-byte-per-pixel formats, so a single copy fills it.
            if (nativeImage != nullptr &&
                still.rgba16.size() == static_cast<std::size_t>(still.width) *
                                           static_cast<std::size_t>(still.height) * 4U) {
                QImage native(still.width, still.height, QImage::Format_RGBA64);
                if (!native.isNull()) {
                    std::memcpy(native.bits(),
                                still.rgba16.data(),
                                still.rgba16.size() * sizeof(std::uint16_t));
                    *nativeImage = std::move(native);
                }
            }
            if (info != nullptr) {
                // The RGBA8 buffer is a display conversion; keep the source provenance so
                // the UI never implies the sampled values are the file's original codes.
                info->bitDepth = still.sourceBitDepth;
                info->channels = still.sourceChannels;
                info->hasAlpha = still.hasAlpha;
                info->straightAlpha = true;
                info->sourceFormat = QString::fromStdString(still.sourceFormat);
                info->colorRange = still.colorRange;
                info->displayConverted =
                    still.sourceBitDepth != 8 || still.sourceChannels != 4 ||
                    (!still.sourceFormat.empty() && still.sourceFormat != "rgba");
                // COLOR1: classify the embedded profile bytes and keep the declared colour
                // metadata. This records what the file said, not a colour-managed result.
                const QByteArray profileBytes =
                    still.iccProfile.empty()
                        ? QByteArray{}
                        : QByteArray(reinterpret_cast<const char*>(still.iccProfile.data()),
                                     static_cast<qsizetype>(still.iccProfile.size()));
                info->color = dvs::ui::classifyImageColorProfile(
                    profileBytes,
                    still.sourceChannels == 1 ? dvs::ui::ImageColorSourceLayout::Gray
                                              : dvs::ui::ImageColorSourceLayout::Rgb);
                info->color.declaredPrimaries = still.colorPrimaries;
                info->color.declaredTransfer = still.colorTransfer;
                info->color.declaredColorSpace = still.colorSpace;
                // COLOR4: parse the same bytes with the display engine. A structurally usable
                // profile that the engine cannot build is downgraded to "unsupported" so the UI
                // reports a fallback instead of silently showing decoded values as converted.
                if (info->color.profileStatus ==
                        dvs::ui::ImageColorProfileStatus::EmbeddedSupported &&
                    !profileBytes.isEmpty()) {
                    QColorSpace space = QColorSpace::fromIccProfile(profileBytes);
                    if (space.isValid()) {
                        info->colorSpace = std::move(space);
                    } else {
                        info->color.profileStatus =
                            dvs::ui::ImageColorProfileStatus::EmbeddedUnsupported;
                    }
                }
            }
            return !image->isNull();
        });
    dvs::ui::ImageReviewController::setProcessStillImageProbe(
        [](const QByteArray& bytes, QSize* size) {
            if (bytes.isEmpty() || size == nullptr) {
                return false;
            }
            int width = 0;
            int height = 0;
            std::string error;
            if (!dvs::media::probeStillImageBytes(
                    reinterpret_cast<const std::uint8_t*>(bytes.constData()),
                    static_cast<std::size_t>(bytes.size()),
                    &width,
                    &height,
                    &error)) {
                return false;
            }
            if (width <= 0 || height <= 0) {
                return false;
            }
            size->setWidth(width);
            size->setHeight(height);
            return true;
        });
    // The FFmpeg build in this tree disables zlib, so it has no PNG decoder and PNG files are
    // decoded by the Qt fallback. This container probe keeps the embedded ICC state available
    // on that path; it also covers a decoded container whose decoder did not attach the
    // profile as side data.
    dvs::ui::ImageReviewController::setProcessStillImageColorProbe([](const QByteArray& bytes,
                                                                      QByteArray* profileBytes,
                                                                      bool* profileDeclared,
                                                                      std::string* error) {
        if (bytes.isEmpty() || profileBytes == nullptr) {
            return false;
        }
        std::vector<std::uint8_t> profile;
        bool declared = false;
        const bool extracted = dvs::media::extractEmbeddedIccProfile(
            reinterpret_cast<const std::uint8_t*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size()),
            &profile,
            &declared,
            error);
        if (profileDeclared != nullptr) {
            *profileDeclared = declared;
        }
        if (!extracted) {
            return false;
        }
        *profileBytes = QByteArray(reinterpret_cast<const char*>(profile.data()),
                                   static_cast<qsizetype>(profile.size()));
        return true;
    });

    const bool smokeArgument = argc >= 2 && std::string_view{argv[1]}.starts_with("--ui-");
    try {
        if (argc == 3 && std::string_view{argv[1]} == "--open-still") {
            return runDesktop(
                argc, argv, false, std::nullopt, false, std::filesystem::path{argv[2]});
        }
        if (argc == 2 && std::string_view{argv[1]} == "--ui-stderr-smoke") {
            writeStandardError("DVS_GUI_STDERR_OK\n");
            return EXIT_SUCCESS;
        }
        if (argc == 2 && std::string_view{argv[1]} == "--ui-smoke") {
            return runDesktop(argc, argv, true);
        }
        if (argc == 3 && std::string_view{argv[1]} == "--ui-smoke") {
            return runDesktop(argc,
                              argv,
                              true,
                              SmokeSources{
                                  .first = std::filesystem::path{argv[2]},
                              });
        }
        if (argc == 4 && std::string_view{argv[1]} == "--ui-smoke") {
            return runDesktop(argc,
                              argv,
                              true,
                              SmokeSources{
                                  .first = std::filesystem::path{argv[2]},
                                  .second = std::filesystem::path{argv[3]},
                              });
        }
        if (argc == 5 && std::string_view{argv[1]} == "--ui-smoke") {
            return runDesktop(argc,
                              argv,
                              true,
                              SmokeSources{
                                  .first = std::filesystem::path{argv[2]},
                                  .second = std::filesystem::path{argv[3]},
                                  .third = std::filesystem::path{argv[4]},
                              });
        }
        if (argc >= 3 && argc <= 5 && std::string_view{argv[1]} == "--ui-popup-pixels") {
            SmokeSources popupSources{.first = std::filesystem::path{argv[2]}};
            if (argc >= 4) {
                popupSources.second = std::filesystem::path{argv[3]};
            }
            if (argc == 5) {
                popupSources.third = std::filesystem::path{argv[4]};
            }
            return dvs::app::evidence::runPopupPixelProbe(argc, argv, popupSources);
        }
        if (argc == 4 && std::string_view{argv[1]} == "--ui-upgrade-settings-smoke") {
            return dvs::app::evidence::runUpgradeSettingsSmoke(
                argc,
                argv,
                dvs::app::evidence::SmokeSources{
                    .first = std::filesystem::path{argv[2]},
                    .second = std::filesystem::path{argv[3]},
                });
        }
        if (argc >= 2 && std::string_view{argv[1]} == "--ui-performance") {
            const std::optional<dvs::app::evidence::PerformanceInvocation> invocation =
                dvs::app::evidence::parsePerformanceInvocation(argc, argv);
            if (!invocation.has_value()) {
                return dvs::app::reportFatalStartup(
                    "Usage: --ui-performance <one to three sources> --seconds <5-3600> "
                    "[--mode side|wipe|diff] [--review-load]. Comparison/review load requires two "
                    "sources.",
                    true);
            }
            return dvs::app::evidence::runPerformance(argc,
                                                      argv,
                                                      invocation->sources,
                                                      invocation->duration,
                                                      invocation->comparisonMode,
                                                      invocation->reviewLoad);
        }
        if (argc == 4 && std::string_view{argv[1]} == "--ui-image-folder") {
            const std::optional<dvs::app::evidence::ImageFolderInvocation> invocation =
                dvs::app::evidence::parseImageFolderInvocation(argc, argv);
            if (!invocation.has_value()) {
                return dvs::app::reportFatalStartup(
                    "Usage: --ui-image-folder <leftFolder> <rightFolder>", true);
            }
            return dvs::app::evidence::runImageFolderEvidence(argc, argv, *invocation);
        }
        if (argc >= 2 && std::string_view{argv[1]} == "--ui-video-evidence") {
            const std::optional<dvs::app::evidence::VideoEvidenceInvocation> invocation =
                dvs::app::evidence::parseVideoEvidenceInvocation(argc, argv);
            if (!invocation.has_value()) {
                return dvs::app::reportFatalStartup(
                    "Usage: --ui-video-evidence <outputDir> <source1> [source2] [source3]", true);
            }
            return dvs::app::evidence::runVideoEvidence(argc, argv, *invocation);
        }
        if (argc == 4 && std::string_view{argv[1]} == "--ui-shutdown-smoke") {
            return runDesktop(argc,
                              argv,
                              true,
                              SmokeSources{
                                  .first = std::filesystem::path{argv[2]},
                                  .second = std::filesystem::path{argv[3]},
                              },
                              true);
        }
        if (argc == 2 && std::string_view{argv[1]} == "--ui-fatal-startup-smoke") {
            return dvs::app::reportFatalStartup("DVS_UI_FATAL_STARTUP_SMOKE", true);
        }
        return runDesktop(argc, argv, false);
    } catch (const std::exception& exception) {
        return dvs::app::reportFatalStartup(exception.what(), smokeArgument);
    } catch (...) {
        return dvs::app::reportFatalStartup("Unknown fatal startup exception.", smokeArgument);
    }
}
