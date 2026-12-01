#include "evidence/PerformanceHarness.h"

#include "dvs/application/PlaybackTrace.h"
#include "dvs/application/SessionSnapshot.h"
#include "dvs/media/ImageColorProfileProbe.h"
#include "dvs/media/StillImageDecoder.h"
#include "dvs/persistence/InterpolationProtocolRepository.h"
#include "dvs/platform/ProcessTelemetry.h"
#include "dvs/platform/TraceSink.h"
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
#include "PlaybackTraceEnvironment.h"
#include "ReviewRuntime.h"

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
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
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

namespace dvs::app::evidence {
namespace {
struct PerformanceMetrics final {
    std::uint64_t presentedFrames = 0U;
    std::uint64_t droppedFrames = 0U;
    std::uint64_t sourceSplitObservations = 0U;
    std::size_t peakFrameBytes = 0U;
    std::size_t peakWorkingSetBytes = 0U;
    std::size_t baselineThreads = 0U;
    std::size_t peakThreads = 0U;
    std::size_t finalThreads = 0U;
    qint64 playbackResponseMilliseconds = -1;
    qint64 playCallMilliseconds = -1;
    qint64 playingNotificationMilliseconds = -1;
    qint64 openFirstFrameMilliseconds = -1;
    qint64 seekP50Milliseconds = -1;
    qint64 seekP95Milliseconds = -1;
    qint64 warmStepP50Milliseconds = -1;
    qint64 warmStepP95Milliseconds = -1;
    // Held-forward step gate (plan 1.6 M1.1). Latency percentiles are computed over the
    // committed-frame latency samples collected during Stage::HeldStepping.
    qint64 heldStepP50Milliseconds = -1;
    qint64 heldStepP95Milliseconds = -1;
    qint64 heldStepP99Milliseconds = -1;
    std::uint64_t heldStepPresentedFrames = 0U;
    std::uint64_t heldStepSequenceErrors = 0U;
    std::uint64_t heldStepGenerationDelta = 0U;
    std::uint64_t heldStepExactSeekDelta = 0U;
    std::uint64_t heldStepSequentialRequestCount = 0U;
    std::uint64_t heldStepCancelCount = 0U;
    std::uint64_t heldStepDecoderReopenCount = 0U;
    // Fraction of held-window decode operations that were sequential continuations (not exact
    // seeks). 1.0 means every decode continued from the previous frame; lower means the decoder
    // fell back to exact seeks. Computed in finalizeHeldStep from decoder backend status deltas.
    double heldStepSequentialRatio = 0.0;
    // JOG evidence (E04 acceptance / plan §8.4 JOG line). Six alternating hold legs at the default
    // 1x walk rate: the achieved presented frames per second per direction, the release-to-still
    // stop latency, and any stale motion after the walk had already settled. Forward and reverse
    // stay separate because reverse cold-GOP preparation reports its actual speed, not a nominal
    // one; sample counts make "0 samples" distinguishable from "0 ms".
    std::uint64_t jogLegs = 0U;
    int jogNominalFps = 0;
    std::uint64_t jogForwardFrames = 0U;
    std::uint64_t jogReverseFrames = 0U;
    qint64 jogForwardHoldMilliseconds = 0;
    qint64 jogReverseHoldMilliseconds = 0;
    double jogForwardFps = 0.0;
    double jogReverseFps = 0.0;
    std::uint64_t jogStopSamples = 0U;
    qint64 jogStopP50Milliseconds = -1;
    qint64 jogStopP95Milliseconds = -1;
    qint64 jogStopMaximumMilliseconds = -1;
    std::uint64_t jogStaleUpdates = 0U;
    qint64 analysisMilliseconds = -1;
    std::uint64_t analysisDecodedFrames = 0U;
    qint64 shutdownMilliseconds = -1;
    std::uint64_t comparisonSampledPixels = 0U;
    double comparisonBrightPixelRatio = 0.0;
    bool comparisonModeVerified = false;
    bool comparisonFrameRetained = false;
    // T0 evidence baseline (plan: correctness reproduction and playback evidence). These are
    // additive observations only; no playback behavior changes. "New content display interval"
    // is the GUI-thread elapsed time between successive committed canonical frames during the
    // Running window (post-warmup) — the metric behind "longest pause" and the P50/P95/P99
    // display cadence the plan requires instead of average FPS alone.
    std::vector<qint64> displayIntervalsMilliseconds;
    std::vector<qint64> uiLoopGapMicroseconds;
    qint64 displayIntervalP50Milliseconds = -1;
    qint64 displayIntervalP95Milliseconds = -1;
    qint64 displayIntervalP99Milliseconds = -1;
    qint64 displayIntervalMaximumMilliseconds = -1;
    qint64 displayIntervalMaximumFromFrame = -1;
    qint64 displayIntervalMaximumToFrame = -1;
    qint64 uiLoopGapP50Milliseconds = -1;
    qint64 uiLoopGapP95Milliseconds = -1;
    qint64 uiLoopGapP99Milliseconds = -1;
    qint64 uiLoopGapMaximumMilliseconds = -1;
};

[[nodiscard]] std::optional<std::chrono::seconds> parseDuration(const std::string_view text) {
    std::int64_t seconds = 0;
    const auto [position, error] = std::from_chars(text.data(), text.data() + text.size(), seconds);
    if (error != std::errc{} || position != text.data() + text.size() || seconds < 5 ||
        seconds > 3600) {
        return std::nullopt;
    }
    return std::chrono::seconds{seconds};
}

[[nodiscard]] std::optional<PerformanceComparisonMode>
parsePerformanceComparisonMode(const std::string_view text) {
    if (text == "side") {
        return PerformanceComparisonMode::Side;
    }
    if (text == "wipe") {
        return PerformanceComparisonMode::Wipe;
    }
    if (text == "diff") {
        return PerformanceComparisonMode::Difference;
    }
    return std::nullopt;
}

[[nodiscard]] std::string_view
performanceComparisonModeName(const PerformanceComparisonMode comparisonMode) noexcept {
    switch (comparisonMode) {
    case PerformanceComparisonMode::Side:
        return "side";
    case PerformanceComparisonMode::Wipe:
        return "wipe";
    case PerformanceComparisonMode::Difference:
        return "diff";
    }
    return "unknown";
}

[[nodiscard]] std::string_view
performanceModeControlName(const PerformanceComparisonMode comparisonMode) noexcept {
    switch (comparisonMode) {
    case PerformanceComparisonMode::Side:
        return "sideModeButton";
    case PerformanceComparisonMode::Wipe:
        return "wipeModeButton";
    case PerformanceComparisonMode::Difference:
        return "diffModeButton";
    }
    return {};
}

[[nodiscard]] dvs::ui::ComparisonSurface::ViewMode
performanceSurfaceMode(const PerformanceComparisonMode comparisonMode) noexcept {
    switch (comparisonMode) {
    case PerformanceComparisonMode::Side:
        return dvs::ui::ComparisonSurface::SideBySide;
    case PerformanceComparisonMode::Wipe:
        return dvs::ui::ComparisonSurface::Wipe;
    case PerformanceComparisonMode::Difference:
        return dvs::ui::ComparisonSurface::Difference;
    }
    return dvs::ui::ComparisonSurface::SideBySide;
}

} // namespace

[[nodiscard]] std::optional<PerformanceInvocation> parsePerformanceInvocation(const int argc,
                                                                              char** const argv) {
    if (argc < 5 || argv == nullptr || std::string_view{argv[1]} != "--ui-performance") {
        return std::nullopt;
    }
    std::vector<std::filesystem::path> sourcePaths;
    std::optional<std::chrono::seconds> duration;
    PerformanceComparisonMode comparisonMode = PerformanceComparisonMode::Side;
    bool reviewLoad = false;
    for (int index = 2; index < argc;) {
        const std::string_view argument{argv[index]};
        if (argument == "--review-load") {
            reviewLoad = true;
            ++index;
            continue;
        }
        if (argument == "--seconds") {
            if (duration.has_value() || index + 1 >= argc) {
                return std::nullopt;
            }
            duration = parseDuration(argv[index + 1]);
            if (!duration.has_value()) {
                return std::nullopt;
            }
            index += 2;
            continue;
        }
        if (argument == "--mode") {
            if (index + 1 >= argc) {
                return std::nullopt;
            }
            const std::optional<PerformanceComparisonMode> parsed =
                parsePerformanceComparisonMode(argv[index + 1]);
            if (!parsed.has_value()) {
                return std::nullopt;
            }
            comparisonMode = *parsed;
            index += 2;
            continue;
        }
        if (argument.starts_with("--") || sourcePaths.size() == 3U) {
            return std::nullopt;
        }
        sourcePaths.emplace_back(argv[index]);
        ++index;
    }
    if (sourcePaths.empty() || !duration.has_value() || (reviewLoad && sourcePaths.size() < 2U) ||
        (comparisonMode != PerformanceComparisonMode::Side && sourcePaths.size() < 2U)) {
        return std::nullopt;
    }
    SmokeSources sources{.first = std::move(sourcePaths.front())};
    if (sourcePaths.size() >= 2U) {
        sources.second = std::move(sourcePaths[1U]);
    }
    if (sourcePaths.size() == 3U) {
        sources.third = std::move(sourcePaths[2U]);
    }
    return PerformanceInvocation{
        .sources = std::move(sources),
        .duration = *duration,
        .comparisonMode = comparisonMode,
        .reviewLoad = reviewLoad,
    };
}

[[nodiscard]] int runPerformance(int& argc,
                                 char** argv,
                                 const SmokeSources& sources,
                                 const std::chrono::seconds duration,
                                 const PerformanceComparisonMode comparisonMode,
                                 const bool reviewLoad) {
    constexpr auto kWarmup = std::chrono::seconds{2};
    constexpr std::size_t kSeekSamples = 20U;
    constexpr std::size_t kSeekP95Index = (95U * kSeekSamples + 99U) / 100U - 1U;
    constexpr std::size_t kMaximumFrameBytes = std::size_t{256U} * 1024U * 1024U;
    dvs::ui::configureGraphicsBackend();
    dvs::ui::DesktopApplication desktop{
        argc,
        argv,
        dvs::ui::DesktopApplicationOptions{
            .smokeMode = false,
            .preferSoftwareDevice = false,
            .preferHighRefreshScreen = true,
            .performanceAutomation = true,
        },
    };
    // A gate run must never write the operator's real settings: opening the gate fixtures records
    // them into recent-media and resume history. DVS_PERFORMANCE_SETTINGS_FILE points the runtime
    // at a throwaway document; without it the default per-user location is used exactly as before.
    const QString settingsOverride = qEnvironmentVariable("DVS_PERFORMANCE_SETTINGS_FILE");
    std::unique_ptr<dvs::app::ReviewRuntime> runtime =
        settingsOverride.isEmpty() ? dvs::app::ReviewRuntime::create()
                                   : dvs::app::ReviewRuntime::createWithSettingsFile(
                                         std::filesystem::path{settingsOverride.toStdWString()});
    if (!runtime || runtime->controller() == nullptr || runtime->preferences() == nullptr ||
        !desktop.load(
            *runtime->controller(),
            *runtime->preferences(),
            [&runtime](dvs::ui::ComparisonSurface& surface) {
                return runtime->attachSurface(surface);
            },
            reviewLoad ? runtime->pairMetrics() : nullptr,
            reviewLoad ? runtime->previewThumbnails() : nullptr)) {
        writeStandardError("DVS_PERFORMANCE_UI_LOAD_FAILED\n");
        if (runtime) {
            runtime->prepareForSceneGraphRelease();
            desktop.releaseSceneGraph();
            if (!runtime->shutdownAfterSceneGraphRelease()) {
                writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
                std::_Exit(EXIT_FAILURE);
            }
        }
        return EXIT_FAILURE;
    }
    installPlaybackTrace(*runtime);
    enum class Stage : std::uint8_t {
        WaitingForGraphics,
        WaitingForFirstFrame,
        WaitingForComparisonMode,
        WaitingForComparisonPixels,
        WaitingForPlayback,
        Running,
        WaitingForPause,
        Seeking,
        WarmStepping,
        HeldStepping,
        JogHolding,
        SeekingForReverseStep,
        WaitingForReverseStep,
        Analyzing,
    };
    Stage stage = Stage::WaitingForGraphics;
    qint64 reviewPreviewRequests = 0;
    qint64 reviewPreviewResults = 0;
    qint64 reviewMetricSamples = 0;
    qint64 lastReviewRequestMs = -500;
    if (reviewLoad) {
        QObject::connect(runtime->previewThumbnails(),
                         &dvs::ui::PreviewThumbnailController::thumbnailReady,
                         runtime->controller(),
                         [&](qint64) {
                             if (stage == Stage::Running) {
                                 ++reviewPreviewResults;
                             }
                         });
        QObject::connect(runtime->pairMetrics(),
                         &dvs::ui::PairMetricsController::samplesChanged,
                         runtime->controller(),
                         [&] {
                             if (stage == Stage::Running) {
                                 reviewMetricSamples = std::max(
                                     reviewMetricSamples, runtime->pairMetrics()->sampleCount());
                             }
                         });
    }
    PerformanceMetrics metrics;
    QElapsedTimer responseTimer;
    QElapsedTimer openTimer;
    QElapsedTimer playbackTimer;
    QElapsedTimer seekTimer;
    QElapsedTimer warmStepTimer;
    QElapsedTimer analysisTimer;
    QElapsedTimer comparisonModeTimer;
    qint64 lastCountedFrame = -1;
    qint64 comparisonFrameBeforeSwitch = -1;
    // T0 evidence: monotonic playback-clock position (ms) of the last counted new-content
    // commit, and the heartbeat clock for UI event-loop gap observation during Running.
    qint64 lastCountedFrameTimeMilliseconds = -1;
    QElapsedTimer uiLoopHeartbeat;
    qint64 lastHeartbeatTimeMilliseconds = -1;
    std::vector<qint64> seekTargets;
    std::vector<qint64> seekMilliseconds;
    std::vector<qint64> firstReverseStepMilliseconds;
    std::vector<qint64> warmStepMilliseconds;
    std::vector<dvs::media::DecoderBackendStatus> playbackBackends;
    dvs::platform::GpuTransferStatistics playbackTransfer;
    // E03: the coordinator snapshot taken once the playback interval has paused, so the report
    // can state the finished run's speed-ratio/skip/late accounting rather than only live rates.
    std::shared_ptr<const dvs::application::SessionSnapshot> playbackAccounting;
    std::optional<dvs::ui::RenderAckRelayStatistics> playbackRelayBaseline;
    std::optional<dvs::ui::RenderAckRelayStatistics> playbackRelayEnd;
    qint64 playbackElapsedMilliseconds = 0;
    std::size_t seekIndex = 0U;
    qint64 reverseSeekTarget = -1;
    std::size_t warmStepIndex = 0U;
    qint64 warmStepTarget = -1;
    // Held-forward step gate (plan 1.6 M1.1). The cadence test submits up to 300 consecutive +1
    // steps at 25-35 Hz and records per committed frame: the latency, and whether the presented
    // FrameId is exactly +1 from the previous (sequence error if not). Provider statistics deltas
    // captured across the window yield the sequential-request, generation, exact-seek, cancel and
    // decoder-reopen counters. The saturation test (submit-when-bounded-lookahead-accepts) is
    // deferred: it requires per-submit lookahead-accept feedback the controller does not expose.
    // The sample count is a runtime value (set once the fixture length is known after the seek)
    // capped at the frames remaining past the middle seek target — otherwise a fixture shorter
    // than ~2 * 300 frames would run past its end and hard-fail as "held-step-rejected".
    static constexpr std::size_t kHeldStepSamplesMax = 300U;
    std::size_t heldStepSamples = kHeldStepSamplesMax;
    // 25-35 Hz input cadence with deterministic jitter (milliseconds between submits). 34 ms base
    // +/- 5 ms jitter keeps the interval in 29-39 ms (25.6-34.5 Hz), inside the 25-35 Hz band.
    static constexpr qint64 kHeldStepCadenceBaseMs = 34U;
    static constexpr qint64 kHeldStepCadenceJitterMs = 5U;
    // The final step's commit can race the projection notify (throttled to ~33 ms): the command
    // terminal clears `busy` before the polled currentFrame observes the last presented frame.
    // Finalization waits out that race, bounded so a genuinely missing presentation still fails
    // the exact submitted/presented gate instead of hanging the phase.
    static constexpr qint64 kHeldStepFinalGraceMs = 250U;
    std::vector<qint64> heldStepMilliseconds;
    std::deque<qint64> heldStepSubmitTimes;
    std::size_t heldStepIndex = 0U;
    // Submitted vs presented counts expose completion gaps the committed-frame poll cannot see
    // (a step rejected or absorbed without a commit would otherwise only depress the sample
    // count, letting a short window pass as a healthy one).
    std::uint64_t heldStepSubmittedFrames = 0U;
    qint64 heldStepLastPresentedFrame = -1;
    qint64 heldStepSeekTarget = -1;
    std::uint64_t heldStepSequenceErrors = 0U;
    bool heldStepSeekedToMiddle = false;
    bool heldStepPrimed = false;
    QElapsedTimer heldStepTimer;
    qint64 heldStepNextDeadlineMs = 0;
    std::optional<dvs::media::FrameProviderStatistics> heldStepProviderBaseline;
    std::optional<dvs::media::FrameProviderStatistics> heldStepProviderEnd;
    std::vector<dvs::media::DecoderBackendStatus> heldStepDecoderBaseline;
    std::vector<dvs::media::DecoderBackendStatus> heldStepDecoderEnd;
    // JOG evidence (E04 acceptance / plan §8.4). Hold the real jog input path for a bounded window
    // per leg, release, wait for the picture to settle, then watch for stale motion. Directions
    // alternate so the direction-change cancellation runs too; a leg only flips its planned
    // direction when a media boundary leaves no room, so both directions always get samples.
    static constexpr std::size_t kJogLegCount = 6U;
    static constexpr qint64 kJogHoldMilliseconds = 1000;
    // Continuous stillness required before the walk counts as stopped. The coordinator's
    // interactive stream drains its bounded current/prepared/queued tail after release, so the
    // settle condition also requires the navigation projection to be idle (framePending false).
    static constexpr qint64 kJogSettleMilliseconds = 150;
    // After the settle declaration, any further presented change is a stale update: the walk had
    // visibly stopped and in-flight work was already idle, so nothing legitimate can move it.
    static constexpr qint64 kJogStaleWatchMilliseconds = 250;
    enum class JogPhase : std::uint8_t {
        // Waiting to start the leg: the previous leg must have drained before this press.
        Press,
        // Holding the direction; presented changes are counted at their actual pace.
        Hold,
        // Released: waiting out the bounded drain until the picture is still and idle.
        Settle,
        // Watching a settled picture for stale motion before the next leg starts.
        Watch,
    };
    JogPhase jogPhase = JogPhase::Press;
    std::size_t jogLegIndex = 0U;
    int jogDirection = 1;
    QElapsedTimer jogTimer;
    // Phase-relative deadline: the hold end while walking, the watch end while watching.
    qint64 jogDeadlineMilliseconds = 0;
    qint64 jogReleaseMilliseconds = 0;
    qint64 jogLastChangeMilliseconds = 0;
    qint64 jogLastFrame = -1;
    std::vector<qint64> jogStopSamplesMilliseconds;
    std::uint64_t analysisSignatureBaseline = 0U;
    bool analysisObservedRunning = false;
    bool completed = false;
    bool failed = false;
    std::string failureReason;
    const std::size_t expectedSourceCount = 1U +
                                            static_cast<std::size_t>(sources.second.has_value()) +
                                            static_cast<std::size_t>(sources.third.has_value());
    const bool requiresComparisonPixels =
        expectedSourceCount > 1U && comparisonMode != PerformanceComparisonMode::Side;

    const auto fail = [&](std::string reason) {
        if (!failed) {
            failed = true;
            failureReason = std::move(reason);
            desktop.exit(EXIT_FAILURE);
        }
    };
    const auto presentedSourcesMatch = [&] {
        auto* const model = runtime->controller()->sources();
        const qint64 canonical = runtime->controller()->currentFrame();
        if (model == nullptr || canonical < 0 ||
            model->rowCount() != static_cast<int>(expectedSourceCount)) {
            return false;
        }
        for (int row = 0; row < model->rowCount(); ++row) {
            const QVariant sourceFrame =
                model->data(model->index(row, 0), dvs::ui::SourceListModel::CurrentSourceFrameRole);
            if (!sourceFrame.isValid() || sourceFrame.toLongLong() != canonical) {
                return false;
            }
        }
        return true;
    };
    const auto sampleFrame = [&] {
        if (stage != Stage::Running) {
            return;
        }
        const qint64 current = runtime->controller()->currentFrame();
        if (current < 0 || current == lastCountedFrame) {
            return;
        }
        if (playbackTimer.elapsed() < kWarmup.count() * 1000) {
            return;
        }
        if (lastCountedFrame >= 0 && current <= lastCountedFrame) {
            fail("canonical-frame-regressed");
            return;
        }
        const qint64 frameTime = playbackTimer.elapsed();
        if (lastCountedFrameTimeMilliseconds >= 0) {
            const auto interval = frameTime - lastCountedFrameTimeMilliseconds;
            metrics.displayIntervalsMilliseconds.push_back(interval);
            if (interval > metrics.displayIntervalMaximumMilliseconds) {
                metrics.displayIntervalMaximumMilliseconds = interval;
                metrics.displayIntervalMaximumFromFrame = lastCountedFrame;
                metrics.displayIntervalMaximumToFrame = current;
            }
        }
        lastCountedFrame = current;
        lastCountedFrameTimeMilliseconds = frameTime;
        if (!presentedSourcesMatch()) {
            ++metrics.sourceSplitObservations;
        }
    };
    // currentFrame and the projected source rows are coherent at frameStateChanged.
    // A transport poll can coalesce consecutive frames and move their observation time.
    QObject::connect(runtime->controller(),
                     &dvs::ui::ReviewController::frameStateChanged,
                     runtime->controller(),
                     sampleFrame);
    const auto startSeek = [&] {
        if (seekIndex >= seekTargets.size()) {
            return false;
        }
        seekTimer.start();
        return runtime->controller()->seekFrame(seekTargets[seekIndex]);
    };
    const auto startWarmStep = [&] {
        constexpr std::size_t kWarmStepSamples = 20U;
        if (warmStepIndex >= kWarmStepSamples) {
            return false;
        }
        const qint64 delta = (warmStepIndex % 2U) == 0U ? 1 : -1;
        warmStepTarget = runtime->controller()->currentFrame() + delta;
        warmStepTimer.start();
        return runtime->controller()->stepFrames(delta);
    };
    // Revisit the scattered positions after the existing gates so this probe cannot warm their
    // caches. A 100-frame fixture can put the first percentile at frame zero.
    const auto startReverseProbe = [&] {
        auto& controller = *runtime->controller();
        reverseSeekTarget = std::max<qint64>(1, seekTargets[firstReverseStepMilliseconds.size()]);
        if (controller.currentFrame() == reverseSeekTarget) {
            const auto middle = static_cast<qint64>(controller.totalFrames() / 2U);
            reverseSeekTarget = reverseSeekTarget == middle ? 1 : middle;
        }
        if (!controller.seekFrame(reverseSeekTarget)) {
            fail("reverse-step-seek-rejected");
            return;
        }
        stage = Stage::SeekingForReverseStep;
    };
    // Held-forward cadence: deterministic jitter around a 25-35 Hz input rate. Each call advances
    // the deadline by a fresh jittered interval; the first call arms the initial deadline.
    const auto heldStepCadenceMs = [&] {
        const qint64 jitter =
            static_cast<qint64>((heldStepIndex * 5U) % (2U * kHeldStepCadenceJitterMs + 1U)) -
            kHeldStepCadenceJitterMs;
        heldStepNextDeadlineMs = heldStepTimer.elapsed() + kHeldStepCadenceBaseMs + jitter;
    };
    // Compute held-step latency percentiles and provider-statistic deltas for the window.
    const auto finalizeHeldStep = [&] {
        if (!heldStepProviderBaseline.has_value() || !heldStepProviderEnd.has_value()) {
            fail("held-step-statistics-missing");
            return;
        }
        const auto& base = *heldStepProviderBaseline;
        const auto& end = *heldStepProviderEnd;
        metrics.heldStepSequentialRequestCount =
            end.sequentialRequestCount - base.sequentialRequestCount;
        metrics.heldStepCancelCount = end.cancelCount - base.cancelCount;
        metrics.heldStepDecoderReopenCount = end.decoderReopenCount - base.decoderReopenCount;
        metrics.heldStepGenerationDelta = end.generationDeltaCount - base.generationDeltaCount;
        const auto accumulateExactSeeks =
            [](const std::vector<dvs::media::DecoderBackendStatus>& statuses) {
                return std::accumulate(statuses.begin(),
                                       statuses.end(),
                                       std::uint64_t{0U},
                                       [](const std::uint64_t total, const auto& status) {
                                           return total + status.exactSeekCount;
                                       });
            };
        const std::uint64_t baseExactSeeks = accumulateExactSeeks(heldStepDecoderBaseline);
        const std::uint64_t endExactSeeks = accumulateExactSeeks(heldStepDecoderEnd);
        metrics.heldStepExactSeekDelta = endExactSeeks - baseExactSeeks;
        // Sequential continuations are decodes that did NOT exact-seek. The ratio is the share of
        // held-window decodes served by the sequential cursor, which is exactly the "sequential
        // continuation >= 95%" gate. A healthy held-forward run on a warmed pipeline is ~1.0.
        const auto accumulateDecodes =
            [](const std::vector<dvs::media::DecoderBackendStatus>& statuses) {
                return std::accumulate(statuses.begin(),
                                       statuses.end(),
                                       std::uint64_t{0U},
                                       [](const std::uint64_t total, const auto& status) {
                                           return total + status.completedDecodeCount;
                                       });
            };
        const std::uint64_t baseDecodes = accumulateDecodes(heldStepDecoderBaseline);
        const std::uint64_t endDecodes = accumulateDecodes(heldStepDecoderEnd);
        const std::uint64_t windowDecodes = endDecodes - baseDecodes;
        const std::uint64_t windowExactSeeks = endExactSeeks - baseExactSeeks;
        if (windowDecodes == 0U || windowExactSeeks >= windowDecodes) {
            metrics.heldStepSequentialRatio = 0.0;
        } else {
            metrics.heldStepSequentialRatio =
                static_cast<double>(windowDecodes - windowExactSeeks) /
                static_cast<double>(windowDecodes);
        }
        metrics.heldStepSequenceErrors = heldStepSequenceErrors;
        std::ranges::sort(heldStepMilliseconds);
        const std::size_t samples = heldStepMilliseconds.size();
        if (samples > 0U) {
            metrics.heldStepP50Milliseconds = heldStepMilliseconds[samples / 2U];
            metrics.heldStepP95Milliseconds =
                heldStepMilliseconds[static_cast<std::size_t>(samples * 95U / 100U)];
            metrics.heldStepP99Milliseconds =
                heldStepMilliseconds[static_cast<std::size_t>(samples * 99U / 100U)];
        }
    };
    // JOG evidence summary (nearest-rank percentiles, same convention as the held-step window).
    const auto finalizeJogStage = [&] {
        metrics.jogStopSamples = static_cast<std::uint64_t>(jogStopSamplesMilliseconds.size());
        if (metrics.jogForwardHoldMilliseconds > 0) {
            metrics.jogForwardFps = static_cast<double>(metrics.jogForwardFrames) * 1000.0 /
                                    static_cast<double>(metrics.jogForwardHoldMilliseconds);
        }
        if (metrics.jogReverseHoldMilliseconds > 0) {
            metrics.jogReverseFps = static_cast<double>(metrics.jogReverseFrames) * 1000.0 /
                                    static_cast<double>(metrics.jogReverseHoldMilliseconds);
        }
        std::ranges::sort(jogStopSamplesMilliseconds);
        const std::size_t stopSamples = jogStopSamplesMilliseconds.size();
        if (stopSamples > 0U) {
            metrics.jogStopP50Milliseconds = jogStopSamplesMilliseconds[stopSamples / 2U];
            metrics.jogStopP95Milliseconds =
                jogStopSamplesMilliseconds[static_cast<std::size_t>(stopSamples * 95U / 100U)];
            metrics.jogStopMaximumMilliseconds = jogStopSamplesMilliseconds.back();
        }
    };

    // T0 evidence: a 1 ms heartbeat observes UI event-loop gaps during the Running window.
    // A main-thread stall (synchronous decode, file I/O, scene-graph hitch) appears as a gap
    // far above the timer baseline. Reports percentiles and the maximum rather than relying on
    // average FPS. Runs only while playback is being measured so seek/analysis stages do not
    // contaminate the playback-window signal.
    QTimer uiLoopHeartbeatTimer;
    uiLoopHeartbeatTimer.setInterval(1);
    QObject::connect(&uiLoopHeartbeatTimer, &QTimer::timeout, runtime->controller(), [&] {
        const qint64 now = uiLoopHeartbeat.elapsed();
        if (lastHeartbeatTimeMilliseconds >= 0) {
            metrics.uiLoopGapMicroseconds.push_back((now - lastHeartbeatTimeMilliseconds) * 1000);
        }
        lastHeartbeatTimeMilliseconds = now;
    });

    QTimer poll;
    poll.setInterval(5);
    std::atomic<bool> warmThreadCountRequested{false};
    std::atomic<std::size_t> warmThreadCount{0U};
    const auto beginMeasuredPlayback = [&] {
        auto& controller = *runtime->controller();
        responseTimer.start();
        const bool accepted = controller.play();
        metrics.playCallMilliseconds = responseTimer.elapsed();
        if (accepted) {
            stage = Stage::WaitingForPlayback;
        } else {
            fail("play-rejected");
        }
    };
    // Measure the UI notification on the same clock as the poll. It can arrive inside play().
    const auto playingNotification = QObject::connect(
        runtime->controller(), &dvs::ui::ReviewController::stateChanged, &poll, [&] {
            if (responseTimer.isValid() && metrics.playingNotificationMilliseconds < 0 &&
                runtime->controller()->playing()) {
                metrics.playingNotificationMilliseconds = responseTimer.elapsed();
            }
        });
    QObject::connect(&poll, &QTimer::timeout, runtime->controller(), [&] {
        dvs::ui::ReviewController& controller = *runtime->controller();
        if (hasReviewError(controller) && !controller.busy()) {
            fail("media-error:" + controller.lastErrorTechnicalDetail().toStdString());
            return;
        }

        metrics.peakFrameBytes = std::max(metrics.peakFrameBytes, runtime->reservedFrameBytes());

        switch (stage) {
        case Stage::WaitingForGraphics: {
            if (!controller.graphicsReady()) {
                return;
            }
            QList<QUrl> automationSources{localFileUrl(sources.first)};
            if (sources.second.has_value()) {
                automationSources.push_back(localFileUrl(*sources.second));
            }
            if (sources.third.has_value()) {
                automationSources.push_back(localFileUrl(*sources.third));
            }
            const bool openAccepted = desktop.openSourcesForAutomation(automationSources);
            if (!openAccepted) {
                fail("open-rejected");
                return;
            }
            openTimer.start();
            stage = Stage::WaitingForFirstFrame;
            return;
        }
        case Stage::WaitingForFirstFrame:
            if (controller.busy() || controller.currentFrame() != 0) {
                return;
            }
            metrics.openFirstFrameMilliseconds = openTimer.elapsed();
            if (expectedSourceCount > 1U) {
                comparisonFrameBeforeSwitch = controller.currentFrame();
                // Do not let a persisted layout silently satisfy the requested-mode check.
                // Non-side profiles must make a real transition from the side-by-side view.
                if (comparisonMode != PerformanceComparisonMode::Side &&
                    !desktop.clickControlForAutomation("sideModeButton")) {
                    fail("comparison-baseline-click-rejected");
                    return;
                }
                if (!desktop.clickControlForAutomation(
                        performanceModeControlName(comparisonMode))) {
                    fail("comparison-mode-click-rejected");
                    return;
                }
                // Difference is a flavour menu, not a direct mode toggle. Exercise the real
                // user path and select pure difference before validating the surface and pixels.
                if (comparisonMode == PerformanceComparisonMode::Difference &&
                    !desktop.clickControlForAutomation("diffPureMenuItem")) {
                    fail("comparison-difference-choice-rejected");
                    return;
                }
                stage = Stage::WaitingForComparisonMode;
                return;
            }
            metrics.comparisonModeVerified = true;
            beginMeasuredPlayback();
            return;
        case Stage::WaitingForComparisonMode: {
            if (controller.busy() || comparisonFrameBeforeSwitch < 0 ||
                controller.currentFrame() != comparisonFrameBeforeSwitch) {
                fail("comparison-mode-lost-frame");
                return;
            }
            const std::optional<int> effectiveMode =
                desktop.objectIntPropertyForAutomation("dualVideoSurface", "viewMode");
            if (!effectiveMode.has_value()) {
                fail("comparison-mode-surface-missing");
                return;
            }
            if (*effectiveMode != static_cast<int>(performanceSurfaceMode(comparisonMode))) {
                return;
            }
            comparisonModeTimer.start();
            stage = Stage::WaitingForComparisonPixels;
            return;
        }
        case Stage::WaitingForComparisonPixels:
            // A scene-graph frame must be allowed to consume the selected mode before its pixels
            // are captured. The capture is intentionally performed through the visible surface.
            if (controller.busy() || comparisonFrameBeforeSwitch < 0 ||
                controller.currentFrame() != comparisonFrameBeforeSwitch) {
                fail("comparison-mode-lost-frame");
                return;
            }
            if (comparisonModeTimer.elapsed() < 100) {
                return;
            }
            if (requiresComparisonPixels) {
                const std::optional<QImage> image =
                    desktop.captureControlForAutomation("dualVideoSurface");
                if (!image.has_value()) {
                    fail("comparison-mode-capture-failed");
                    return;
                }
                metrics.comparisonBrightPixelRatio =
                    brightPixelRatio(*image, metrics.comparisonSampledPixels);
                metrics.comparisonModeVerified = metrics.comparisonSampledPixels > 0U &&
                                                 metrics.comparisonBrightPixelRatio >= 0.01;
                if (!metrics.comparisonModeVerified) {
                    fail("comparison-mode-black-output");
                    return;
                }
            } else {
                metrics.comparisonModeVerified = true;
            }
            metrics.comparisonFrameRetained = true;
            beginMeasuredPlayback();
            return;
        case Stage::WaitingForPlayback:
            if (!controller.playing()) {
                return;
            }
            metrics.playbackResponseMilliseconds = responseTimer.elapsed();
            QObject::disconnect(playingNotification);
            playbackTimer.start();
            uiLoopHeartbeat.start();
            lastHeartbeatTimeMilliseconds = -1;
            uiLoopHeartbeatTimer.start();
            stage = Stage::Running;
            if (reviewLoad) {
                runtime->pairMetrics()->setLaneEnabled(true);
            }
            return;
        case Stage::Running:
            if (reviewLoad && playbackTimer.elapsed() - lastReviewRequestMs >= 500) {
                lastReviewRequestMs = playbackTimer.elapsed();
                const qint64 count = static_cast<qint64>(controller.totalFrames());
                if (count > 0) {
                    runtime->previewThumbnails()->request((reviewPreviewRequests * 137) % count);
                    ++reviewPreviewRequests;
                }
            }
            if (!controller.playing() && playbackTimer.elapsed() < duration.count() * 1000) {
                fail("playback-ended-before-duration");
                return;
            }
            if (!playbackRelayBaseline.has_value() &&
                playbackTimer.elapsed() >= kWarmup.count() * 1000) {
                playbackRelayBaseline = runtime->renderRelayStatistics();
                // Menu selection, shader initialization and optional metrics workers belong to
                // warm-up. Compare thread growth against the same configured operating mode,
                // not the pre-selection side-by-side scene.
                warmThreadCountRequested.store(true);
            }
            if (playbackTimer.elapsed() < duration.count() * 1000) {
                return;
            }
            playbackElapsedMilliseconds = playbackTimer.elapsed();
            uiLoopHeartbeatTimer.stop();
            playbackRelayEnd = runtime->renderRelayStatistics();
            if (!controller.pause()) {
                fail("pause-rejected");
                return;
            }
            stage = Stage::WaitingForPause;
            return;
        case Stage::WaitingForPause:
            if (controller.playing()) {
                return;
            }
            playbackBackends = runtime->decoderBackendStatuses();
            playbackTransfer = runtime->transferStatistics();
            playbackAccounting = runtime->sessionSnapshot();
            if (controller.totalFrames() < 100U) {
                fail("insufficient-frames-for-seek-sampling");
                return;
            }
            seekTargets.reserve(kSeekSamples);
            for (std::size_t index = 0U; index < kSeekSamples; ++index) {
                const qulonglong percentile = ((index * 37U) % 97U) + 1U;
                const qulonglong frame = (controller.totalFrames() - 1U) * percentile / 100U;
                seekTargets.push_back(static_cast<qint64>(frame));
            }
            if (!startSeek()) {
                fail("seek-rejected");
                return;
            }
            stage = Stage::Seeking;
            return;
        case Stage::Seeking:
            if (controller.busy() || controller.currentFrame() != seekTargets[seekIndex]) {
                return;
            }
            seekMilliseconds.push_back(seekTimer.elapsed());
            ++seekIndex;
            if (seekIndex < seekTargets.size()) {
                if (!startSeek()) {
                    fail("seek-rejected");
                }
                return;
            }
            std::ranges::sort(seekMilliseconds);
            metrics.seekP50Milliseconds = seekMilliseconds[9U];
            metrics.seekP95Milliseconds = seekMilliseconds[kSeekP95Index];
            if (!startWarmStep()) {
                fail("warm-step-rejected");
                return;
            }
            stage = Stage::WarmStepping;
            return;
        case Stage::WarmStepping:
            if (controller.busy() || controller.currentFrame() != warmStepTarget) {
                return;
            }
            warmStepMilliseconds.push_back(warmStepTimer.elapsed());
            ++warmStepIndex;
            if (warmStepIndex < 20U) {
                if (!startWarmStep()) {
                    fail("warm-step-rejected");
                }
                return;
            }
            std::ranges::sort(warmStepMilliseconds);
            metrics.warmStepP50Milliseconds = warmStepMilliseconds[9U];
            metrics.warmStepP95Milliseconds = warmStepMilliseconds[18U];
            // Held-forward step gate (plan 1.6 M1.1): hold forward through 300 consecutive +1 steps
            // and measure latency + correctness before completing the run.
            heldStepSeekTarget = -1;
            heldStepSeekedToMiddle = false;
            stage = Stage::HeldStepping;
            return;
        case Stage::HeldStepping:
            if (!heldStepSeekedToMiddle) {
                if (heldStepSeekTarget < 0) {
                    // Seek to a safe middle frame so 300 forward steps cannot run past the end.
                    heldStepSeekTarget = static_cast<qint64>(controller.totalFrames() / 2U);
                    if (!controller.seekFrame(heldStepSeekTarget)) {
                        fail("held-step-seek-rejected");
                    }
                    return;
                }
                if (controller.busy() || controller.currentFrame() != heldStepSeekTarget) {
                    return;
                }
                if (!heldStepPrimed) {
                    // Starting a stream after the middle seek is a discontinuity and advances
                    // its generation once. Prime and present that first step before sampling
                    // the 300-step steady-state window, just as playback excludes warm-up.
                    heldStepPrimed = true;
                    ++heldStepSeekTarget;
                    if (!controller.stepFrames(1)) {
                        fail("held-step-prime-rejected");
                    }
                    return;
                }
                heldStepSeekedToMiddle = true;
                heldStepLastPresentedFrame = controller.currentFrame();
                // Cap the window to the frames remaining past the middle seek target so the run can
                // never step past the fixture end (which would hard-fail as "held-step-rejected" on
                // short fixtures). totalFrames() is authoritative only after the seek commits.
                heldStepSamples =
                    std::min(kHeldStepSamplesMax,
                             static_cast<std::size_t>(std::max<qulonglong>(
                                 0ULL,
                                 controller.totalFrames() -
                                     static_cast<qulonglong>(heldStepSeekTarget) - 1ULL)));
                heldStepTimer.start();
                heldStepCadenceMs();
                heldStepProviderBaseline = runtime->frameProviderStatistics();
                heldStepDecoderBaseline = runtime->decoderBackendStatuses();
                return;
            }
            // Scoped so its local declarations cannot be skipped by a later case label.
            {
                const qint64 presented = controller.currentFrame();
                if (presented != heldStepLastPresentedFrame) {
                    // Count missing intermediate FrameIds. A clean +1 advance is error-free; a jump
                    // of N frames means (N - 1) intermediate FrameIds were skipped. This maps
                    // directly to the "0 missing intermediate FrameIds" gate. A regression
                    // (presented <= last) is also a sequence error (and is separately caught by the
                    // canonical-regression gate).
                    if (presented > heldStepLastPresentedFrame) {
                        heldStepSequenceErrors +=
                            static_cast<std::uint64_t>(presented - heldStepLastPresentedFrame - 1);
                    } else {
                        ++heldStepSequenceErrors;
                    }
                    if (!heldStepSubmitTimes.empty()) {
                        heldStepMilliseconds.push_back(heldStepTimer.elapsed() -
                                                       heldStepSubmitTimes.front());
                        heldStepSubmitTimes.pop_front();
                    }
                    heldStepLastPresentedFrame = presented;
                    ++metrics.heldStepPresentedFrames;
                }
            } // end presented-frame detection scope
            if (heldStepIndex >= heldStepSamples) {
                if (controller.busy()) {
                    return;
                }
                // Wait out the projection-notify race for the final step's presented frame
                // (see kHeldStepFinalGraceMs). The presented-frame poll above runs on every
                // tick, so the grace only needs to cover the notify throttle plus scheduling.
                if (metrics.heldStepPresentedFrames < heldStepSubmittedFrames &&
                    heldStepTimer.elapsed() - heldStepNextDeadlineMs < kHeldStepFinalGraceMs) {
                    return;
                }
                heldStepProviderEnd = runtime->frameProviderStatistics();
                heldStepDecoderEnd = runtime->decoderBackendStatuses();
                finalizeHeldStep();
                // JOG evidence (E04 / plan §8.4): hold the real jog input path before the run
                // completes. Alternating directions from the held-step end position also exercise
                // the direction-change cancellation the plan requires.
                metrics.jogLegs = kJogLegCount;
                metrics.jogNominalFps = controller.oneSecondStepFrames();
                jogLegIndex = 0U;
                jogDirection = 1;
                jogPhase = JogPhase::Press;
                jogTimer.start();
                stage = Stage::JogHolding;
                return;
            }
            // Paced cadence: never submit while the controller is busy. dispatchNavigation rejects
            // stepFrames when busy (canNavigate requires !busy), so submitting unconditionally
            // would fail the run. The cadence deadline sets the minimum interval; the controller's
            // own pacing sets the effective rate when steps take longer than the cadence.
            if (!controller.busy() && heldStepTimer.elapsed() >= heldStepNextDeadlineMs) {
                heldStepSubmitTimes.push_back(heldStepTimer.elapsed());
                if (!controller.stepFrames(1)) {
                    fail("held-step-rejected");
                    return;
                }
                ++heldStepIndex;
                ++heldStepSubmittedFrames;
                heldStepCadenceMs();
            }
            return;
        case Stage::JogHolding: {
            const qint64 now = jogTimer.elapsed();
            const qint64 presented = controller.currentFrame();
            switch (jogPhase) {
            case JogPhase::Press: {
                // Wait for the previous leg's bounded drain so this press starts a real walk.
                // The step tail is navigation work: framePending() (the requested-target vs
                // displayed-frame projection) covers it, while busy() only covers opens and other
                // general commands.
                if (controller.busy() || controller.framePending()) {
                    return;
                }
                // Keep the alternating plan, but never press into a media boundary: flip when the
                // planned direction has no room. Both directions empty would be a single-frame
                // session, which the earlier ">= 100 frames" seek guard already rejects.
                if (jogDirection > 0 ? !controller.canNext() : !controller.canPrevious()) {
                    jogDirection = -jogDirection;
                }
                if (jogDirection > 0 ? !controller.canNext() : !controller.canPrevious()) {
                    fail("jog-stage-no-room");
                    return;
                }
                jogLastFrame = presented;
                jogLastChangeMilliseconds = now;
                if (!controller.jogPress(jogDirection)) {
                    fail("jog-press-rejected");
                    return;
                }
                jogDeadlineMilliseconds = now + kJogHoldMilliseconds;
                jogPhase = JogPhase::Hold;
                return;
            }
            case JogPhase::Hold: {
                if (presented != jogLastFrame) {
                    jogLastFrame = presented;
                    jogLastChangeMilliseconds = now;
                    if (jogDirection > 0) {
                        ++metrics.jogForwardFrames;
                    } else {
                        ++metrics.jogReverseFrames;
                    }
                }
                if (now < jogDeadlineMilliseconds) {
                    return;
                }
                controller.jogRelease();
                jogReleaseMilliseconds = now;
                const qint64 holdMilliseconds =
                    now - (jogDeadlineMilliseconds - kJogHoldMilliseconds);
                if (jogDirection > 0) {
                    metrics.jogForwardHoldMilliseconds += holdMilliseconds;
                } else {
                    metrics.jogReverseHoldMilliseconds += holdMilliseconds;
                }
                jogPhase = JogPhase::Settle;
                return;
            }
            case JogPhase::Settle: {
                if (presented != jogLastFrame) {
                    jogLastFrame = presented;
                    jogLastChangeMilliseconds = now;
                }
                // Stillness plus an idle pipeline declares the walk stopped. The released jog's
                // queued step tail keeps framePending() true while it drains, so a slow
                // presentation cannot be mistaken for stale motion; once both pending flags are
                // false, only news after the declaration can be attributed as stale below.
                if (controller.busy() || controller.framePending() ||
                    now - jogLastChangeMilliseconds < kJogSettleMilliseconds) {
                    return;
                }
                jogStopSamplesMilliseconds.push_back(
                    std::max<qint64>(0, jogLastChangeMilliseconds - jogReleaseMilliseconds));
                jogPhase = JogPhase::Watch;
                jogDeadlineMilliseconds = now + kJogStaleWatchMilliseconds;
                return;
            }
            case JogPhase::Watch: {
                if (presented != jogLastFrame) {
                    // The picture had visibly stopped and the pipeline was idle, so a further
                    // presented change is stale in-flight work still pushing the picture.
                    jogLastFrame = presented;
                    ++metrics.jogStaleUpdates;
                    fail("jog-stale-update");
                    return;
                }
                if (now < jogDeadlineMilliseconds) {
                    return;
                }
                ++jogLegIndex;
                if (jogLegIndex >= kJogLegCount) {
                    finalizeJogStage();
                    if (expectedSourceCount == 1U) {
                        startReverseProbe();
                        return;
                    }
                    analysisSignatureBaseline = runtime->decodedSignatureCount();
                    analysisTimer.start();
                    if (!controller.estimateAlignment()) {
                        fail("analysis-rejected");
                        return;
                    }
                    stage = Stage::Analyzing;
                    return;
                }
                jogDirection = -jogDirection;
                jogPhase = JogPhase::Press;
                return;
            }
            }
            return;
        }
        case Stage::SeekingForReverseStep:
            if (controller.busy() || controller.currentFrame() != reverseSeekTarget) {
                return;
            }
            seekTimer.start();
            if (!controller.stepFrames(-1)) {
                fail("first-reverse-step-rejected");
                return;
            }
            stage = Stage::WaitingForReverseStep;
            return;
        case Stage::WaitingForReverseStep:
            if (controller.busy() || controller.currentFrame() != reverseSeekTarget - 1) {
                return;
            }
            if (!presentedSourcesMatch()) {
                fail("first-reverse-step-source-mismatch");
                return;
            }
            firstReverseStepMilliseconds.push_back(seekTimer.elapsed());
            if (firstReverseStepMilliseconds.size() < seekTargets.size()) {
                startReverseProbe();
                return;
            }
            completed = true;
            desktop.exit(EXIT_SUCCESS);
            return;
        case Stage::Analyzing:
            if (controller.alignmentAnalysisRunning()) {
                analysisObservedRunning = true;
                return;
            }
            if (!analysisObservedRunning || controller.busy()) {
                return;
            }
            metrics.analysisMilliseconds = analysisTimer.elapsed();
            metrics.analysisDecodedFrames =
                runtime->decodedSignatureCount() - analysisSignatureBaseline;
            completed = true;
            desktop.exit(EXIT_SUCCESS);
            return;
        }
    });

    // Only a sample started after warm-up can describe the configured playback session.
    // Reuse the peak sampler so collecting the baseline cannot stall a measured GUI frame.
    const bool traceToFile = dvs::application::PlaybackTrace::instance().sinkInstalled();
    dvs::platform::ProcessTelemetrySampler telemetrySampler{[&] {
        const bool captureBaseline = warmThreadCountRequested.exchange(false);
        const auto sample = dvs::platform::sampleCurrentProcessTelemetry();
        if (captureBaseline) {
            warmThreadCount.store(sample.threadCount);
        }
        // A five-minute multi-source run exceeds the ring. Drain on the existing worker
        // while playback is active so the trace retains the frames nearest a late failure.
        if (traceToFile) {
            static_cast<void>(dvs::application::PlaybackTrace::instance().drainToSink());
        }
        return sample;
    }};

    QTimer timeout;
    timeout.setSingleShot(true);
    // Hang guard, not a performance budget: the measured duration plus the bounded measurement
    // stages, including the single-source reverse probes or multi-source alignment, plus shutdown.
    timeout.setInterval(static_cast<int>((duration + std::chrono::seconds{150}).count() * 1000));
    QObject::connect(
        &timeout, &QTimer::timeout, runtime->controller(), [&] { fail("performance-timeout"); });
    poll.start();
    timeout.start();
    int result = desktop.exec();
    poll.stop();
    timeout.stop();
    uiLoopHeartbeatTimer.stop();
    // An early EOF or presentation error skips the normal pause/seek transition.
    // Close the partial observation window while the same runtime and relay still own it.
    if (stage == Stage::Running && !playbackRelayEnd) {
        playbackElapsedMilliseconds = playbackTimer.elapsed();
        playbackRelayEnd = runtime->renderRelayStatistics();
    }
    if (stage == Stage::Running || stage == Stage::WaitingForPause) {
        playbackBackends = runtime->decoderBackendStatuses();
        playbackTransfer = runtime->transferStatistics();
    }
    // E03: the pause command publishes kPaused before the run's deferred teardown folds the last
    // steady segment (an in-flight frame still has to commit). Re-read the accounting now that
    // every benchmark stage has finished, so speed_ratio/steady_* describe the closed run instead
    // of a pre-teardown snapshot that can report "unknown"/0 segments.
    if (std::shared_ptr<const dvs::application::SessionSnapshot> latest =
            runtime->sessionSnapshot();
        latest != nullptr) {
        playbackAccounting = std::move(latest);
    }
    // Compare with the same sampler thread alive, before shutdown changes the process.
    metrics.finalThreads = dvs::platform::sampleCurrentProcessTelemetry().threadCount;
    const dvs::platform::ProcessTelemetry telemetryPeaks = telemetrySampler.stopAndTakePeaks();
    metrics.baselineThreads = warmThreadCount.load();
    metrics.peakWorkingSetBytes =
        std::max(metrics.peakWorkingSetBytes, telemetryPeaks.workingSetBytes);
    metrics.peakThreads =
        std::max({metrics.baselineThreads, metrics.finalThreads, telemetryPeaks.threadCount});

    const dvs::platform::GpuTransferStatistics transfer = runtime->transferStatistics();
    const dvs::ui::RenderAckRelayStatistics relay = runtime->renderRelayStatistics();
    const dvs::media::MediaProbeStatistics probe = runtime->mediaProbeStatistics();
    const dvs::media::FrameProviderStatistics provider = runtime->frameProviderStatistics();
    const std::vector<dvs::media::DecoderBackendStatus> backends =
        runtime->decoderBackendStatuses();
    if (playbackRelayBaseline.has_value() && playbackRelayEnd.has_value()) {
        metrics.presentedFrames = playbackRelayEnd->acknowledgementsPopped -
                                  playbackRelayBaseline->acknowledgementsPopped;
        metrics.droppedFrames =
            playbackRelayEnd->canonicalFrameGaps - playbackRelayBaseline->canonicalFrameGaps;
        if (!failed && playbackRelayEnd->canonicalFrameRegressions !=
                           playbackRelayBaseline->canonicalFrameRegressions) {
            failed = true;
            failureReason = "canonical-frame-regressed";
            result = EXIT_FAILURE;
        }
    } else {
        if (!failed) {
            failed = true;
            failureReason = "playback-ack-window-missing";
        }
        result = EXIT_FAILURE;
    }
    const std::uint64_t totalCounted = metrics.presentedFrames + metrics.droppedFrames;
    const double dropRatio = totalCounted == 0U ? 1.0
                                                : static_cast<double>(metrics.droppedFrames) /
                                                      static_cast<double>(totalCounted);
    const bool allHardware = backends.size() == expectedSourceCount &&
                             std::all_of(backends.begin(), backends.end(), [](const auto& status) {
                                 return status.backend == dvs::media::DecoderBackend::D3d11Va &&
                                        status.deviceGeneration.value() != 0U;
                             });
    const std::uint64_t completedDecodes =
        std::accumulate(playbackBackends.begin(),
                        playbackBackends.end(),
                        std::uint64_t{0U},
                        [](const std::uint64_t total, const auto& status) {
                            return total + status.completedDecodeCount;
                        });
    const std::uint64_t cacheHits = std::accumulate(
        playbackBackends.begin(),
        playbackBackends.end(),
        std::uint64_t{0U},
        [](const std::uint64_t total, const auto& status) { return total + status.cacheHitCount; });
    const std::uint64_t exactSeeks =
        std::accumulate(playbackBackends.begin(),
                        playbackBackends.end(),
                        std::uint64_t{0U},
                        [](const std::uint64_t total, const auto& status) {
                            return total + status.exactSeekCount;
                        });
    const std::uint64_t totalDecodeMicroseconds =
        std::accumulate(playbackBackends.begin(),
                        playbackBackends.end(),
                        std::uint64_t{0U},
                        [](const std::uint64_t total, const auto& status) {
                            return total + status.totalDecodeMicroseconds;
                        });
    const std::uint64_t maximumDecodeMicroseconds =
        std::accumulate(playbackBackends.begin(),
                        playbackBackends.end(),
                        std::uint64_t{0U},
                        [](const std::uint64_t maximum, const auto& status) {
                            return std::max(maximum, status.maximumDecodeMicroseconds);
                        });
    const double cacheHitRatio = completedDecodes == 0U ? 0.0
                                                        : static_cast<double>(cacheHits) /
                                                              static_cast<double>(completedDecodes);
    const double analysisFramesPerSecond =
        metrics.analysisMilliseconds <= 0
            ? 0.0
            : static_cast<double>(metrics.analysisDecodedFrames) * 1000.0 /
                  static_cast<double>(metrics.analysisMilliseconds);
    if (metrics.displayIntervalsMilliseconds.empty()) {
        writeStandardError("DVS_PERFORMANCE_NO_GUI_FRAME_INTERVALS\n");
        result = EXIT_FAILURE;
    }
    if (metrics.baselineThreads == 0U || metrics.finalThreads == 0U) {
        writeStandardError("DVS_PERFORMANCE_NO_THREAD_SAMPLE\n");
        result = EXIT_FAILURE;
    }
    if ((reviewLoad && (reviewPreviewResults == 0 || reviewMetricSamples == 0)) || !completed ||
        metrics.sourceSplitObservations != 0U || dropRatio > 0.005 ||
        metrics.playbackResponseMilliseconds < 0 || metrics.playbackResponseMilliseconds > 100 ||
        metrics.seekP95Milliseconds < 0 || metrics.seekP95Milliseconds > 500 ||
        (expectedSourceCount == 1U && firstReverseStepMilliseconds.size() != kSeekSamples) ||
        metrics.warmStepP95Milliseconds < 0 ||
        // Every held-window submission must produce a committed frame and a latency sample;
        // otherwise a run that silently absorbs steps would report a healthy pass.
        metrics.heldStepPresentedFrames != heldStepSubmittedFrames ||
        heldStepMilliseconds.size() != heldStepSubmittedFrames ||
        // Every JOG leg must have produced a stop sample and the forward walk must have advanced;
        // a missing sample means a leg never settled and a zero forward count means the walk
        // never moved. Stale post-settle motion already fails the run at detection.
        metrics.jogStopSamples != metrics.jogLegs || metrics.jogForwardFrames == 0U ||
        (expectedSourceCount > 1U && metrics.analysisDecodedFrames == 0U) ||
        metrics.peakFrameBytes > kMaximumFrameBytes || !allHardware ||
        metrics.finalThreads > metrics.baselineThreads + 2U || !metrics.comparisonModeVerified ||
        (expectedSourceCount > 1U && !metrics.comparisonFrameRetained) ||
        transfer.deviceLossReports != 0U) {
        result = EXIT_FAILURE;
    }

    QElapsedTimer shutdownTimer;
    shutdownTimer.start();
    runtime->prepareForSceneGraphRelease();
    desktop.releaseSceneGraph();
    const bool shutdownCompleted = runtime->shutdownAfterSceneGraphRelease();
    metrics.shutdownMilliseconds = shutdownTimer.elapsed();
    if (!shutdownCompleted || metrics.shutdownMilliseconds > 7000) {
        result = EXIT_FAILURE;
    }

    QJsonObject report;
    const auto addNumber = [&report](const QString& key, const auto value) {
        report.insert(key, static_cast<double>(value));
    };
    // T0 evidence: summarize the new-content display interval and UI loop gap distributions
    // (P50/P95/P99 + maximum) so the report carries tail latency and longest-pause evidence
    // instead of only average FPS.
    const auto summarizeTail = [](std::vector<qint64>& samples) {
        std::ranges::sort(samples);
        return TailSummary{
            .p50 = samples.empty() ? -1 : samples[samples.size() / 2U],
            .p95 = samples.empty() ? -1
                                   : samples[static_cast<std::size_t>(samples.size() * 95U / 100U)],
            .p99 = samples.empty() ? -1
                                   : samples[static_cast<std::size_t>(samples.size() * 99U / 100U)],
            .maximum = samples.empty() ? -1 : samples.back(),
        };
    };
    const TailSummary displayIntervals = summarizeTail(metrics.displayIntervalsMilliseconds);
    metrics.displayIntervalP50Milliseconds = displayIntervals.p50;
    metrics.displayIntervalP95Milliseconds = displayIntervals.p95;
    metrics.displayIntervalP99Milliseconds = displayIntervals.p99;
    const TailSummary uiLoopGaps = summarizeTail(metrics.uiLoopGapMicroseconds);
    metrics.uiLoopGapP50Milliseconds = uiLoopGaps.p50 < 0 ? -1 : uiLoopGaps.p50 / 1000;
    metrics.uiLoopGapP95Milliseconds = uiLoopGaps.p95 < 0 ? -1 : uiLoopGaps.p95 / 1000;
    metrics.uiLoopGapP99Milliseconds = uiLoopGaps.p99 < 0 ? -1 : uiLoopGaps.p99 / 1000;
    metrics.uiLoopGapMaximumMilliseconds = uiLoopGaps.maximum < 0 ? -1 : uiLoopGaps.maximum / 1000;
    addNumber(QStringLiteral("duration_seconds"), duration.count());
    addNumber(QStringLiteral("playback_elapsed_ms"), playbackElapsedMilliseconds);
    addNumber(QStringLiteral("screen_refresh_hz"), desktop.activeScreenRefreshRate());
    addNumber(QStringLiteral("presented_frames"), metrics.presentedFrames);
    addNumber(QStringLiteral("dropped_frames"), metrics.droppedFrames);
    report.insert(QStringLiteral("drop_ratio"),
                  totalCounted == 0U ? QJsonValue{QJsonValue::Null} : QJsonValue{dropRatio});
    addNumber(QStringLiteral("source_split_observations"), metrics.sourceSplitObservations);
    report.insert(QStringLiteral("display_interval_scope"),
                  QStringLiteral("gui_frame_notification"));
    addNumber(QStringLiteral("display_interval_p50_ms"), metrics.displayIntervalP50Milliseconds);
    addNumber(QStringLiteral("display_interval_p95_ms"), metrics.displayIntervalP95Milliseconds);
    addNumber(QStringLiteral("display_interval_p99_ms"), metrics.displayIntervalP99Milliseconds);
    addNumber(QStringLiteral("display_interval_max_ms"),
              metrics.displayIntervalMaximumMilliseconds);
    addNumber(QStringLiteral("display_interval_max_from_frame"),
              metrics.displayIntervalMaximumFromFrame);
    addNumber(QStringLiteral("display_interval_max_to_frame"),
              metrics.displayIntervalMaximumToFrame);
    addNumber(QStringLiteral("display_interval_count"),
              static_cast<double>(metrics.displayIntervalsMilliseconds.size()));
    addNumber(QStringLiteral("ui_loop_gap_p50_ms"), metrics.uiLoopGapP50Milliseconds);
    addNumber(QStringLiteral("ui_loop_gap_p95_ms"), metrics.uiLoopGapP95Milliseconds);
    addNumber(QStringLiteral("ui_loop_gap_p99_ms"), metrics.uiLoopGapP99Milliseconds);
    addNumber(QStringLiteral("ui_loop_gap_max_ms"), metrics.uiLoopGapMaximumMilliseconds);
    addNumber(QStringLiteral("ui_loop_gap_count"),
              static_cast<double>(metrics.uiLoopGapMicroseconds.size()));
    addNumber(QStringLiteral("open_first_frame_ms"), metrics.openFirstFrameMilliseconds);
    addNumber(QStringLiteral("playback_response_ms"), metrics.playbackResponseMilliseconds);
    addNumber(QStringLiteral("play_call_ms"), metrics.playCallMilliseconds);
    addNumber(QStringLiteral("playing_state_notification_ms"),
              metrics.playingNotificationMilliseconds);
    report.insert(QStringLiteral("review_load"), reviewLoad);
    addNumber(QStringLiteral("review_preview_requests"), reviewPreviewRequests);
    addNumber(QStringLiteral("review_preview_results"), reviewPreviewResults);
    addNumber(QStringLiteral("review_metric_samples"), reviewMetricSamples);
    addNumber(QStringLiteral("cold_seek_p50_ms"), metrics.seekP50Milliseconds);
    addNumber(QStringLiteral("seek_p95_ms"), metrics.seekP95Milliseconds);
    QJsonArray seekSamples;
    for (const qint64 sample : seekMilliseconds) {
        seekSamples.append(static_cast<double>(sample));
    }
    report.insert(QStringLiteral("seek_samples_ms"), seekSamples);
    QJsonArray reverseSamples;
    for (const qint64 sample : firstReverseStepMilliseconds) {
        reverseSamples.append(static_cast<double>(sample));
    }
    report.insert(QStringLiteral("first_reverse_step_samples_ms"), reverseSamples);
    std::ranges::sort(firstReverseStepMilliseconds);
    const qint64 firstReverseP95 = firstReverseStepMilliseconds.size() == kSeekSamples
                                       ? firstReverseStepMilliseconds[kSeekP95Index]
                                       : -1;
    addNumber(QStringLiteral("first_reverse_step_p95_ms"), firstReverseP95);
    addNumber(QStringLiteral("warm_step_p50_ms"), metrics.warmStepP50Milliseconds);
    addNumber(QStringLiteral("warm_step_p95_ms"), metrics.warmStepP95Milliseconds);
    addNumber(QStringLiteral("held_step_p50_ms"), metrics.heldStepP50Milliseconds);
    addNumber(QStringLiteral("held_step_p95_ms"), metrics.heldStepP95Milliseconds);
    addNumber(QStringLiteral("held_step_p99_ms"), metrics.heldStepP99Milliseconds);
    addNumber(QStringLiteral("held_step_presented_frames"), metrics.heldStepPresentedFrames);
    addNumber(QStringLiteral("held_step_submitted_frames"),
              static_cast<std::uint64_t>(heldStepSubmittedFrames));
    addNumber(QStringLiteral("held_step_sequence_errors"), metrics.heldStepSequenceErrors);
    addNumber(QStringLiteral("held_step_generation_delta"), metrics.heldStepGenerationDelta);
    addNumber(QStringLiteral("held_step_exact_seek_delta"), metrics.heldStepExactSeekDelta);
    addNumber(QStringLiteral("held_step_sequential_request_count"),
              metrics.heldStepSequentialRequestCount);
    addNumber(QStringLiteral("held_step_cancel_count"), metrics.heldStepCancelCount);
    addNumber(QStringLiteral("held_step_decoder_reopen_count"), metrics.heldStepDecoderReopenCount);
    addNumber(QStringLiteral("held_step_sequential_ratio"), metrics.heldStepSequentialRatio);
    // E04 JOG evidence (plan §8.4 JOG line). The achieved forward rate below the nominal source
    // fps names decode/presentation backpressure; reverse keeps its own number because a cold
    // reverse GOP legitimately walks slower. Stop latency is release -> last presented change;
    // stale updates count motion after the picture had already settled and gone idle.
    addNumber(QStringLiteral("jog_legs"), metrics.jogLegs);
    addNumber(QStringLiteral("jog_nominal_fps"), metrics.jogNominalFps);
    addNumber(QStringLiteral("jog_forward_frames"), metrics.jogForwardFrames);
    addNumber(QStringLiteral("jog_reverse_frames"), metrics.jogReverseFrames);
    addNumber(QStringLiteral("jog_forward_hold_ms"), metrics.jogForwardHoldMilliseconds);
    addNumber(QStringLiteral("jog_reverse_hold_ms"), metrics.jogReverseHoldMilliseconds);
    addNumber(QStringLiteral("jog_forward_fps"), metrics.jogForwardFps);
    addNumber(QStringLiteral("jog_reverse_fps"), metrics.jogReverseFps);
    addNumber(QStringLiteral("jog_stop_samples"), metrics.jogStopSamples);
    addNumber(QStringLiteral("jog_stop_p50_ms"), metrics.jogStopP50Milliseconds);
    addNumber(QStringLiteral("jog_stop_p95_ms"), metrics.jogStopP95Milliseconds);
    addNumber(QStringLiteral("jog_stop_max_ms"), metrics.jogStopMaximumMilliseconds);
    addNumber(QStringLiteral("jog_stale_updates"), metrics.jogStaleUpdates);
    addNumber(QStringLiteral("analysis_ms"), metrics.analysisMilliseconds);
    addNumber(QStringLiteral("analysis_decoded_frames"), metrics.analysisDecodedFrames);
    addNumber(QStringLiteral("analysis_frames_per_second"), analysisFramesPerSecond);
    const std::string_view comparisonModeName = performanceComparisonModeName(comparisonMode);
    report.insert(QStringLiteral("comparison_mode"),
                  QString::fromUtf8(comparisonModeName.data(),
                                    static_cast<qsizetype>(comparisonModeName.size())));
    addNumber(QStringLiteral("comparison_sampled_pixels"), metrics.comparisonSampledPixels);
    addNumber(QStringLiteral("comparison_bright_pixel_ratio"), metrics.comparisonBrightPixelRatio);
    report.insert(QStringLiteral("comparison_mode_verified"), metrics.comparisonModeVerified);
    report.insert(QStringLiteral("comparison_frame_retained"), metrics.comparisonFrameRetained);
    addNumber(QStringLiteral("shutdown_ms"), metrics.shutdownMilliseconds);
    addNumber(QStringLiteral("peak_frame_bytes"), metrics.peakFrameBytes);
    addNumber(QStringLiteral("peak_working_set_bytes"), metrics.peakWorkingSetBytes);
    addNumber(QStringLiteral("baseline_threads"), metrics.baselineThreads);
    addNumber(QStringLiteral("peak_threads"), metrics.peakThreads);
    addNumber(QStringLiteral("final_threads"), metrics.finalThreads);
    addNumber(QStringLiteral("submitted_sets"), playbackTransfer.submittedSets);
    addNumber(QStringLiteral("replaced_sets"), playbackTransfer.replacedSets);
    addNumber(QStringLiteral("published_sets"), playbackTransfer.publishedSets);
    addNumber(QStringLiteral("failed_sets"), transfer.failedSets);
    addNumber(QStringLiteral("cancelled_sets"), transfer.cancelledSets);
    addNumber(QStringLiteral("transfer_average_us"),
              playbackTransfer.completedTransfers == 0U
                  ? 0U
                  : playbackTransfer.totalTransferMicroseconds /
                        playbackTransfer.completedTransfers);
    addNumber(QStringLiteral("transfer_maximum_us"), playbackTransfer.maximumTransferMicroseconds);
    addNumber(QStringLiteral("zero_copy_sets"), playbackTransfer.zeroCopySets);
    addNumber(QStringLiteral("render_frame_notifications"), relay.frameNotifications);
    addNumber(QStringLiteral("render_ack_notifications"), relay.ackNotifications);
    addNumber(QStringLiteral("render_ack_backpressure"), relay.ackBackpressureNotifications);
    addNumber(QStringLiteral("render_acknowledgements"), relay.acknowledgementsPopped);
    addNumber(QStringLiteral("render_canonical_gaps"), relay.canonicalFrameGaps);
    addNumber(QStringLiteral("render_canonical_regressions"), relay.canonicalFrameRegressions);
    addNumber(QStringLiteral("render_update_requests"), relay.updateRequests);
    addNumber(QStringLiteral("render_queued_updates"), relay.queuedUpdates);
    addNumber(QStringLiteral("render_item_updates"), relay.itemUpdates);
    addNumber(QStringLiteral("render_frame_to_start_samples"), relay.frameToRenderSamples);
    addNumber(QStringLiteral("render_critical_posts_accepted"), relay.criticalPostsAccepted);
    addNumber(QStringLiteral("render_frame_to_start_average_us"),
              relay.frameToRenderSamples == 0U
                  ? 0U
                  : relay.totalFrameToRenderMicroseconds / relay.frameToRenderSamples);
    addNumber(QStringLiteral("render_start_to_ack_average_us"),
              relay.renderToAckSamples == 0U
                  ? 0U
                  : relay.totalRenderToAckMicroseconds / relay.renderToAckSamples);
    addNumber(QStringLiteral("render_frame_to_ack_average_us"),
              relay.frameToAckSamples == 0U
                  ? 0U
                  : relay.totalFrameToAckMicroseconds / relay.frameToAckSamples);
    addNumber(QStringLiteral("render_frame_to_ack_maximum_us"),
              relay.maximumFrameToAckMicroseconds);
    addNumber(QStringLiteral("device_loss_reports"), transfer.deviceLossReports);
    addNumber(QStringLiteral("decoder_calls"), completedDecodes);
    addNumber(QStringLiteral("decoder_cache_hits"), cacheHits);
    addNumber(QStringLiteral("decoder_cache_hit_ratio"), cacheHitRatio);
    addNumber(QStringLiteral("decoder_exact_seeks"), exactSeeks);
    addNumber(QStringLiteral("decoder_average_us"),
              completedDecodes == 0U ? 0U : totalDecodeMicroseconds / completedDecodes);
    addNumber(QStringLiteral("decoder_maximum_us"), maximumDecodeMicroseconds);
    addNumber(QStringLiteral("probe_index_count"), probe.completedProbes);
    addNumber(QStringLiteral("probe_index_average_us"),
              probe.completedProbes == 0U
                  ? 0U
                  : probe.totalProbeIndexMicroseconds / probe.completedProbes);
    addNumber(QStringLiteral("probe_index_maximum_us"), probe.maximumProbeIndexMicroseconds);
    addNumber(QStringLiteral("frameset_assembly_count"), provider.assembledFrameSets);
    addNumber(QStringLiteral("frameset_assembly_average_us"),
              provider.assembledFrameSets == 0U
                  ? 0U
                  : provider.totalAssemblyMicroseconds / provider.assembledFrameSets);
    addNumber(QStringLiteral("frameset_assembly_maximum_us"), provider.maximumAssemblyMicroseconds);
    addNumber(QStringLiteral("frameset_cache_hits"), provider.frameSetCacheHits);
    // E05 cache evidence: misses/evictions/occupancy turn the cache from a capacity claim into
    // measured behavior (per-source occupancy and the reverse window live in per_source_decode).
    addNumber(QStringLiteral("frameset_cache_misses"), provider.frameSetCacheMisses);
    addNumber(QStringLiteral("frameset_cache_evictions"), provider.frameSetCacheEvictions);
    addNumber(QStringLiteral("frameset_cache_entries"), provider.frameSetCacheEntries);
    addNumber(QStringLiteral("frameset_cache_bytes"), provider.frameSetCacheRetainedBytes);
    // Pair-metrics RGBA conversion staging, reported separately from the decoded-frame cache:
    // it is not a FrameBudget reservation and must not be counted against the 256 MiB decoded
    // frame allowance, so it gets its own key instead of hiding inside frameset_cache_bytes.
    addNumber(QStringLiteral("pair_metrics_scratch_bytes"),
              runtime != nullptr ? static_cast<double>(runtime->pairMetricsScratchBytes()) : 0.0);

    // E03 playback accounting summary (plan §8.4 PLAY line): one object that answers "was it
    // real speed, which layer slipped, were complete frame sets lost" instead of a bare FPS
    // number. All values come from the coordinator snapshot taken after the interval paused;
    // timing_scope names the strongest presentation evidence this process can prove (the
    // application acknowledgement). The swap-chain / physical present layers have no wired
    // per-frame evidence, so they stay "unknown" rather than being reported as zero drops.
    {
        QJsonObject play;
        const auto addPlayNumber = [&play](const QString& key, const auto value) {
            play.insert(key, static_cast<qint64>(value));
        };
        const dvs::application::SessionSnapshot emptyAccounting;
        const dvs::application::SessionSnapshot& accounting =
            playbackAccounting != nullptr ? *playbackAccounting : emptyAccounting;
        const std::string_view modeName =
            dvs::domain::playbackContinuityPolicyName(accounting.playbackContinuityPolicyEffective);
        play.insert(QStringLiteral("mode"),
                    QString::fromUtf8(modeName.data(), static_cast<qsizetype>(modeName.size())));
        play.insert(QStringLiteral("speed_ratio"),
                    accounting.playbackRunSteadySegmentCount == 0U
                        ? QStringLiteral("unknown")
                        : QString::number(accounting.playbackRunSteadySpeedRatio, 'f', 4));
        addPlayNumber(QStringLiteral("steady_media_us"),
                      accounting.playbackRunSteadyMediaMicroseconds);
        addPlayNumber(QStringLiteral("steady_wall_us"),
                      accounting.playbackRunSteadyWallMicroseconds);
        addPlayNumber(QStringLiteral("steady_segments"), accounting.playbackRunSteadySegmentCount);
        addPlayNumber(QStringLiteral("frame_sets_skipped"), accounting.playbackRunSkippedFrameSets);
        addPlayNumber(QStringLiteral("frame_sets_skipped_lifetime"),
                      accounting.playbackSkippedFrameSets);
        addPlayNumber(QStringLiteral("late_frame_sets"), accounting.playbackRunLateFrameSets);
        addPlayNumber(QStringLiteral("late_frame_sets_lifetime"), accounting.playbackLateFrameSets);
        addPlayNumber(QStringLiteral("presented_frames"), accounting.playbackRunPresentedFrames);
        addPlayNumber(QStringLiteral("plan_to_publish_p50_us"),
                      accounting.playbackRunPlanToPublishLatency.p50Microseconds);
        addPlayNumber(QStringLiteral("plan_to_publish_p95_us"),
                      accounting.playbackRunPlanToPublishLatency.p95Microseconds);
        addPlayNumber(QStringLiteral("plan_to_publish_p99_us"),
                      accounting.playbackRunPlanToPublishLatency.p99Microseconds);
        addPlayNumber(QStringLiteral("plan_to_publish_maximum_us"),
                      accounting.playbackRunPlanToPublishLatency.maxMicroseconds);
        addPlayNumber(QStringLiteral("plan_to_publish_samples"),
                      accounting.playbackRunPlanToPublishLatency.count);
        addPlayNumber(QStringLiteral("plan_to_publish_truncated_samples"),
                      accounting.playbackRunPlanToPublishLatency.truncatedSampleCount);
        play.insert(QStringLiteral("timing_scope"), QStringLiteral("application_ack"));
        play.insert(QStringLiteral("system_presentation"), QStringLiteral("unknown"));
        play.insert(QStringLiteral("gpu_memory_bytes"), QStringLiteral("unknown"));
        play.insert(QStringLiteral("input_response_ms"),
                    metrics.playbackResponseMilliseconds >= 0
                        ? QString::number(metrics.playbackResponseMilliseconds)
                        : QStringLiteral("unknown"));
        report.insert(QStringLiteral("play"), play);
    }

    QJsonArray sourceDecode;
    for (std::size_t index = 0U; index < playbackBackends.size(); ++index) {
        const auto& backend = playbackBackends[index];
        sourceDecode.append(QJsonObject{
            {QStringLiteral("source_id"), static_cast<double>(backend.sourceId)},
            {QStringLiteral("backend"),
             QString::fromUtf8(
                 backend.backend == dvs::media::DecoderBackend::D3d11Va ? "d3d11va" : "software")},
            {QStringLiteral("fallback_reason"), QString::fromStdString(backend.fallbackReason)},
            {QStringLiteral("device_generation"),
             static_cast<double>(backend.deviceGeneration.value())},
            {QStringLiteral("cache_hits"), static_cast<double>(backend.cacheHitCount)},
            {QStringLiteral("cache_evictions"), static_cast<double>(backend.cacheEvictCount)},
            {QStringLiteral("cache_entries"), static_cast<double>(backend.cacheEntryCount)},
            {QStringLiteral("cache_bytes"), static_cast<double>(backend.cacheRetainedBytes)},
            {QStringLiteral("exact_seeks"), static_cast<double>(backend.exactSeekCount)},
            {QStringLiteral("reverse_window_hits"),
             static_cast<double>(backend.reverseWindowHitCount)},
            {QStringLiteral("reverse_window_builds"),
             static_cast<double>(backend.reverseWindowBuildCount)},
            {QStringLiteral("reverse_window_built_frames"),
             static_cast<double>(backend.reverseWindowBuiltFrameCount)},
            {QStringLiteral("reverse_window_build_maximum_us"),
             static_cast<double>(backend.reverseWindowBuildMaximumMicroseconds)},
            {QStringLiteral("reverse_window_fallbacks"),
             static_cast<double>(backend.reverseExactFallbackCount)},
            {QStringLiteral("calls"), static_cast<double>(backend.completedDecodeCount)},
            {QStringLiteral("average_us"),
             static_cast<double>(backend.completedDecodeCount == 0U
                                     ? 0U
                                     : backend.totalDecodeMicroseconds /
                                           backend.completedDecodeCount)},
            {QStringLiteral("maximum_us"), static_cast<double>(backend.maximumDecodeMicroseconds)},
            // E03 source-decode P50/P95/P99 (nearest-rank, µs) over the actor's bounded sample
            // reservoir; truncated counts samples beyond the reservoir, not dropped silently.
            {QStringLiteral("decode_p50_us"), static_cast<double>(backend.decodeP50Microseconds)},
            {QStringLiteral("decode_p95_us"), static_cast<double>(backend.decodeP95Microseconds)},
            {QStringLiteral("decode_p99_us"), static_cast<double>(backend.decodeP99Microseconds)},
            {QStringLiteral("decode_truncated_samples"),
             static_cast<double>(backend.decodeLatencyTruncatedSamples)},
        });
    }
    report.insert(QStringLiteral("per_source_decode"), sourceDecode);
    addNumber(QStringLiteral("expected_source_count"), expectedSourceCount);
    report.insert(QStringLiteral("all_d3d11va"), allHardware);
    report.insert(QStringLiteral("shutdown_completed"), shutdownCompleted);
    report.insert(QStringLiteral("passed"), result == EXIT_SUCCESS);
    if (failed) {
        report.insert(QStringLiteral("failure"), QString::fromStdString(failureReason));
    }
    const auto encodedReport = QJsonDocument{report}.toJson(QJsonDocument::Compact);
    writeStandardError("DVS_PERFORMANCE_RESULT " + encodedReport.toStdString() + '\n');
    if (!shutdownCompleted) {
        writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
        std::_Exit(EXIT_FAILURE);
    }
    return result;
}

} // namespace dvs::app::evidence
