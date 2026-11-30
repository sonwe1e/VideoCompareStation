#include "dvs/ui/TimingDiagnosticsController.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace dvs::ui {
namespace {

// Single-flight capability probing cost cap. Hardware device creation dominates and the probe's
// own verification presents add a few vsync intervals; past this the panel shows the explicit
// unconfirmed state while the worker keeps running and a current-generation answer still applies.
constexpr int kProbeTimeoutMs = 4000;

[[nodiscard]] double milliseconds(const std::uint64_t microseconds) noexcept {
    return static_cast<double>(microseconds) / 1000.0;
}

[[nodiscard]] QString unprobedStatusText() {
    return QStringLiteral("未确认 (未探测)");
}

[[nodiscard]] QString probingStatusText() {
    return QStringLiteral("未确认 (探测中)");
}

[[nodiscard]] QString probeTimeoutStatusText() {
    return QStringLiteral("未确认 (探测超时)");
}

// A finished capability answer plus the request generation it was produced for. The controller
// applies an outcome only while its generation is the current one, so an answer that arrives
// after a newer request or a replaced presentation target can never overwrite the panel (E01).
struct ProbeOutcome final {
    std::uint64_t generation = 0U;
    platform::PresentationStatisticsCapability capability{};
};

// A finished present-count sample plus the request generation it belongs to: a sample requested
// before a target handover must not repopulate the reset counters (E01).
struct SampleOutcome final {
    std::uint64_t generation = 0U;
    platform::PresentationStatisticsSample sample{};
};

} // namespace

// Runs every platform probe call on one dedicated thread. The probe lazily creates a hidden
// top-level window, a D3D11 device and a flip-model swap chain; constructing, sampling and
// destroying all of them stays on this thread (E01), and no HWND is ever used from another
// thread. Commands are coalesced flags, so a request issued while a call runs is picked up on
// the next wake; answers are single-slot mailboxes the GUI thread drains at its own cadence.
class PresentationProbeWorker final {
public:
    explicit PresentationProbeWorker(std::unique_ptr<platform::PresentationStatisticsProbe> seed)
        : seed_(std::move(seed)) {}

    ~PresentationProbeWorker() {
        shutdown();
    }

    PresentationProbeWorker(const PresentationProbeWorker&) = delete;
    PresentationProbeWorker& operator=(const PresentationProbeWorker&) = delete;

    void requestCapability(const std::uint64_t generation) {
        startIfNeeded();
        {
            std::lock_guard lock(mutex_);
            capabilityRequested_ = true;
            requestedGeneration_ = generation;
        }
        condition_.notify_all();
    }

    void requestSample(const std::uint64_t generation) {
        startIfNeeded();
        {
            std::lock_guard lock(mutex_);
            sampleRequested_ = true;
            sampleRequestedGeneration_ = generation;
        }
        condition_.notify_all();
    }

    [[nodiscard]] bool tryTakeCapability(ProbeOutcome& out) {
        std::lock_guard lock(mutex_);
        if (!capabilityAnswer_.has_value()) {
            return false;
        }
        out = std::move(*capabilityAnswer_);
        capabilityAnswer_.reset();
        return true;
    }

    [[nodiscard]] bool tryTakeSample(SampleOutcome& out) {
        std::lock_guard lock(mutex_);
        if (!sampleAnswer_.has_value()) {
            return false;
        }
        out = std::move(*sampleAnswer_);
        sampleAnswer_.reset();
        return true;
    }

    // Joins the worker; the probe's window/device/swap chain are released inside run() on the
    // worker thread before it exits. Safe to call twice.
    void shutdown() {
        {
            std::lock_guard lock(startMutex_);
            if (!started_) {
                return;
            }
        }
        {
            std::lock_guard lock(mutex_);
            shutdownRequested_ = true;
        }
        condition_.notify_all();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

private:
    void startIfNeeded() {
        std::lock_guard startLock(startMutex_);
        if (!started_) {
            started_ = true;
            thread_ = std::thread([this] { run(); });
        }
    }

    void run() {
        std::unique_ptr<platform::PresentationStatisticsProbe> probe;
        {
            std::lock_guard lock(mutex_);
            probe = std::move(seed_);
        }
        for (;;) {
            bool probeRequested = false;
            bool requestedSample = false;
            std::uint64_t generation = 0U;
            std::uint64_t sampleGeneration = 0U;
            {
                std::unique_lock lock(mutex_);
                condition_.wait(lock, [this] {
                    return shutdownRequested_ || capabilityRequested_ || sampleRequested_;
                });
                if (shutdownRequested_) {
                    // probe (and with it window, device and swap chain) dies here, on this thread.
                    return;
                }
                probeRequested = capabilityRequested_;
                capabilityRequested_ = false;
                generation = requestedGeneration_;
                requestedSample = sampleRequested_;
                sampleRequested_ = false;
                sampleGeneration = sampleRequestedGeneration_;
            }
            // Expensive platform work runs without holding the mutex so the GUI thread can drain
            // earlier answers and issue coalesced commands meanwhile.
            if (probeRequested && probe != nullptr) {
                platform::PresentationStatisticsCapability capability = probe->probeCapability();
                std::lock_guard lock(mutex_);
                capabilityAnswer_ = ProbeOutcome{generation, std::move(capability)};
            }
            if (requestedSample && probe != nullptr) {
                platform::PresentationStatisticsSample sample = probe->sampleFrameStatistics();
                std::lock_guard lock(mutex_);
                sampleAnswer_ = SampleOutcome{sampleGeneration, std::move(sample)};
            }
        }
    }

    std::mutex startMutex_;
    std::thread thread_;
    bool started_ = false;

    std::mutex mutex_;
    std::condition_variable condition_;
    std::unique_ptr<platform::PresentationStatisticsProbe> seed_;
    bool shutdownRequested_ = false;
    bool capabilityRequested_ = false;
    std::uint64_t requestedGeneration_ = 0U;
    bool sampleRequested_ = false;
    std::uint64_t sampleRequestedGeneration_ = 0U;
    std::optional<ProbeOutcome> capabilityAnswer_;
    std::optional<SampleOutcome> sampleAnswer_;
};

TimingDiagnosticsController::TimingDiagnosticsController(QObject* parent)
    : TimingDiagnosticsController(std::make_unique<platform::PresentationStatisticsProbe>(),
                                  parent) {}

TimingDiagnosticsController::TimingDiagnosticsController(
    std::unique_ptr<platform::PresentationStatisticsProbe> probe, QObject* parent)
    : QObject(parent), probeSeed_(std::move(probe)) {
    // E01: construction sits on the startup critical path, so it only builds lightweight state.
    // The capability probe (hidden window + D3D11 device + swap chain) is no longer run here;
    // the diagnostics surface requests it on demand and the worker thread executes it.
    // E02: monitoring defaults off, so nothing is installed on the trace and the trace clock
    // stays wherever its owner left it — an ordinary run records nothing on behalf of this
    // panel. setMonitoring(true) installs the observer (which enables the clock through its
    // existing contract), opens the observer gate and starts the refresh timer.
    systemPresentationStatus_ = unprobedStatusText();
    driverKind_ = QStringLiteral("未知");

    refreshTimer_ = new QTimer(this);
    refreshTimer_->setInterval(500);
    connect(refreshTimer_, &QTimer::timeout, this, &TimingDiagnosticsController::refresh);

    probeTimeoutTimer_ = new QTimer(this);
    probeTimeoutTimer_->setSingleShot(true);
    connect(probeTimeoutTimer_, &QTimer::timeout, this, [this] {
        if (!probeInFlight_) {
            return;
        }
        // Honest unconfirmed state; the single flight keeps running and a current-generation
        // answer still applies whenever it arrives. Clearing the in-flight flag is what lets a
        // later request retry instead of bouncing off a stuck single flight forever.
        probeInFlight_ = false;
        probeInFlightGeneration_ = 0U;
        systemPresentationStatus_ = probeTimeoutStatusText();
        Q_EMIT diagnosticsUpdated();
    });
}

TimingDiagnosticsController::~TimingDiagnosticsController() {
    // Shuts the worker down and joins it; the probe resources are released on the worker thread.
    probeWorker_.reset();
    application::PlaybackTrace& trace = application::PlaybackTrace::instance();
    if (isMonitoring()) {
        // Ownership-checked removal takes the observer lock, so on return no callback can be in
        // flight and a later-installed foreign observer is left installed. The gate and the
        // clock are only restored when this controller owned them (E02): a controller that never
        // monitored must not perturb the process-global trace.
        trace.removeObserver(this);
    }
    releaseTraceClockIfOwned();
}

// E02: "off" must mean off. If this controller's observer installation was what enabled the
// process-global trace clock and no file sink shares it, disable the clock so producers return to
// the zero-work default. A file sink (DVS_PLAYBACK_TRACE captures) keeps the clock enabled.
void TimingDiagnosticsController::releaseTraceClockIfOwned() {
    if (!traceClockEnabledByThis_) {
        return;
    }
    application::PlaybackTrace& trace = application::PlaybackTrace::instance();
    if (trace.sinkInstalled()) {
        return;
    }
    trace.disable();
}

void TimingDiagnosticsController::onTraceEvent(const application::TraceEvent& event) noexcept {
    // Second line of defence behind the PlaybackTrace gate (E02): an event that passed the gate
    // check while monitoring was being switched off must not ingest either.
    if (!monitoring_.load(std::memory_order_acquire)) {
        return;
    }
    try {
        collector_.ingest(event);
    } catch (...) { // NOLINT(bugprone-empty-catch): observer must never fail playback workers
    }
}

bool TimingDiagnosticsController::isMonitoring() const noexcept {
    return monitoring_.load(std::memory_order_acquire);
}

void TimingDiagnosticsController::setMonitoring(const bool monitoring) {
    if (isMonitoring() == monitoring) {
        return;
    }
    application::PlaybackTrace& trace = application::PlaybackTrace::instance();
    if (monitoring) {
        // Events collected before the panel closed cannot pair with a new observation.
        // In-flight playback supplies its run identity on the next publication.
        collector_.reset(application::PlaybackEvidenceCollector::StartAt::FirstPlayingPublication);
        latestRun_ = {};
        const bool clockWasEnabled = trace.enabled();
        monitoring_.store(true, std::memory_order_release);
        trace.installObserver(this);
        traceClockEnabledByThis_ = !clockWasEnabled && trace.enabled();
        trace.setObserverEnabled(true);
        Q_EMIT diagnosticsUpdated();
        if (refreshTimer_ != nullptr) {
            refreshTimer_->start();
        }
    } else {
        // Close the gate BEFORE the local flag: producers stop dispatching at the gate check,
        // and any dispatch already past the gate re-checks this flag before ingesting. A file
        // sink is left alone so captures keep running (E02).
        trace.setObserverEnabled(false);
        monitoring_.store(false, std::memory_order_release);
        // Drain dispatches from this observation before its pairing state can be reused.
        trace.removeObserver(this);
        if (refreshTimer_ != nullptr) {
            refreshTimer_->stop();
        }
        releaseTraceClockIfOwned();
        traceClockEnabledByThis_ = false;
    }
    Q_EMIT monitoringChanged();
}

void TimingDiagnosticsController::requestPresentationProbe() {
    if (probeApplied() || probeInFlight_) {
        // A completed capability stays the cached answer; a running single flight re-checks its
        // generation on completion, so a second request cannot duplicate the platform work.
        return;
    }
    if (probeWorker_ == nullptr) {
        probeWorker_ = std::make_unique<PresentationProbeWorker>(std::move(probeSeed_));
    }
    ++probeGeneration_;
    probeInFlight_ = true;
    probeInFlightGeneration_ = probeGeneration_;
    systemPresentationStatus_ = probingStatusText();
    if (probeTimeoutTimer_ != nullptr) {
        probeTimeoutTimer_->start(kProbeTimeoutMs);
    }
    probeWorker_->requestCapability(probeGeneration_);
    Q_EMIT diagnosticsUpdated();
}

void TimingDiagnosticsController::notePresentationTargetReplaced() {
    ++probeGeneration_;
    probeInFlight_ = false;
    probeInFlightGeneration_ = 0U;
    // In-flight samples carry the old target's generation: drop their in-flight state so they
    // cannot repopulate the counters this reset just cleared, and let the new target's first
    // sample start immediately.
    sampleInFlight_ = false;
    sampleInFlightGeneration_ = 0U;
    appliedProbeGeneration_ = 0U;
    if (probeTimeoutTimer_ != nullptr) {
        probeTimeoutTimer_->stop();
    }
    systemPresentationStatus_ = unprobedStatusText();
    driverKind_ = QStringLiteral("未知");
    isIndirectDisplayWarning_ = false;
    presentationDetail_.clear();
    presentCount_ = 0U;
    presentRefreshCount_ = 0U;
    Q_EMIT diagnosticsUpdated();
}

bool TimingDiagnosticsController::hasActivePlayback() const noexcept {
    return latestRun_.open;
}

quint64 TimingDiagnosticsController::sessionEpoch() const noexcept {
    return latestRun_.epoch.value();
}

quint64 TimingDiagnosticsController::runId() const noexcept {
    return latestRun_.runId;
}

quint64 TimingDiagnosticsController::skippedFrameSetCount() const noexcept {
    return latestRun_.skippedFrameSetCount;
}

bool TimingDiagnosticsController::hasDecodeSamples() const noexcept {
    return stage(application::PlaybackEvidenceStage::kSubmitToDecodeCompleted).count > 0U;
}

double TimingDiagnosticsController::decodeLatencyP95Ms() const noexcept {
    return milliseconds(
        stage(application::PlaybackEvidenceStage::kSubmitToDecodeCompleted).p95Microseconds);
}

QString TimingDiagnosticsController::decodeLatencyP95Text() const {
    return observedP95Text(application::PlaybackEvidenceStage::kSubmitToDecodeCompleted);
}

double TimingDiagnosticsController::decodeLatencyMaxMs() const noexcept {
    return milliseconds(
        stage(application::PlaybackEvidenceStage::kSubmitToDecodeCompleted).maxMicroseconds);
}

bool TimingDiagnosticsController::hasRenderScheduleSamples() const noexcept {
    return stage(application::PlaybackEvidenceStage::kRenderSchedule).count > 0U;
}

double TimingDiagnosticsController::renderScheduleP95Ms() const noexcept {
    return milliseconds(stage(application::PlaybackEvidenceStage::kRenderSchedule).p95Microseconds);
}

QString TimingDiagnosticsController::renderScheduleP95Text() const {
    return observedP95Text(application::PlaybackEvidenceStage::kRenderSchedule);
}

double TimingDiagnosticsController::renderScheduleMaxMs() const noexcept {
    return milliseconds(stage(application::PlaybackEvidenceStage::kRenderSchedule).maxMicroseconds);
}

bool TimingDiagnosticsController::hasDrawToAckSamples() const noexcept {
    return stage(application::PlaybackEvidenceStage::kDrawToAckPublished).count > 0U;
}

double TimingDiagnosticsController::drawToAckP95Ms() const noexcept {
    return milliseconds(
        stage(application::PlaybackEvidenceStage::kDrawToAckPublished).p95Microseconds);
}

QString TimingDiagnosticsController::drawToAckP95Text() const {
    return observedP95Text(application::PlaybackEvidenceStage::kDrawToAckPublished);
}

double TimingDiagnosticsController::drawToAckMaxMs() const noexcept {
    return milliseconds(
        stage(application::PlaybackEvidenceStage::kDrawToAckPublished).maxMicroseconds);
}

double TimingDiagnosticsController::renderToAckP95Ms() const noexcept {
    return milliseconds(
        stage(application::PlaybackEvidenceStage::kRenderToPresentationAck).p95Microseconds);
}

QString TimingDiagnosticsController::systemPresentationStatus() const {
    return systemPresentationStatus_;
}

QString TimingDiagnosticsController::driverKind() const {
    return driverKind_;
}

bool TimingDiagnosticsController::isIndirectDisplayWarning() const noexcept {
    return isIndirectDisplayWarning_;
}

QString TimingDiagnosticsController::presentationDetail() const {
    return presentationDetail_;
}

quint32 TimingDiagnosticsController::presentCount() const noexcept {
    return presentCount_;
}

quint32 TimingDiagnosticsController::presentRefreshCount() const noexcept {
    return presentRefreshCount_;
}

quint64 TimingDiagnosticsController::appliedProbeGeneration() const noexcept {
    return appliedProbeGeneration_;
}

void TimingDiagnosticsController::ingestTraceEvent(const application::TraceEvent& event) {
    collector_.ingest(event);
    refresh();
}

void TimingDiagnosticsController::refresh() {
    pollPresentationProbe();
    const application::PlaybackEvidenceSummary summary = collector_.summary();
    latestRun_ = summary.runs.empty() ? application::PlaybackRunEvidence{} : summary.runs.back();
    Q_EMIT diagnosticsUpdated();
}

void TimingDiagnosticsController::reset() {
    using StartAt = application::PlaybackEvidenceCollector::StartAt;
    collector_.reset(isMonitoring() ? StartAt::FirstPlayingPublication : StartAt::RunBoundary);
    refresh();
}

void TimingDiagnosticsController::pollPresentationProbe() {
    if (probeWorker_ == nullptr) {
        return;
    }

    ProbeOutcome outcome;
    if (probeWorker_->tryTakeCapability(outcome)) {
        // Only the newest request's answer may clear the in-flight state: a superseded answer
        // must not cancel the new request's timeout and leave the panel probing forever (E01).
        if (probeInFlight_ && outcome.generation == probeInFlightGeneration_) {
            probeInFlight_ = false;
            probeInFlightGeneration_ = 0U;
            if (probeTimeoutTimer_ != nullptr) {
                probeTimeoutTimer_->stop();
            }
        }
        // A stale answer (superseded request or replaced presentation target) is dropped, never
        // applied (E01).
        if (outcome.generation == probeGeneration_ && !probeApplied()) {
            appliedProbeGeneration_ = outcome.generation;
            applyProbeCapability(outcome.capability);
        }
    }

    SampleOutcome sampleOutcome;
    if (probeWorker_->tryTakeSample(sampleOutcome)) {
        if (sampleInFlight_ && sampleOutcome.generation == sampleInFlightGeneration_) {
            sampleInFlight_ = false;
            sampleInFlightGeneration_ = 0U;
        }
        // A sample requested before a target handover must not repopulate the reset counters.
        if (sampleOutcome.generation == probeGeneration_ &&
            sampleOutcome.sample.status == platform::PresentationStatisticsStatus::kAvailable &&
            sampleOutcome.sample.snapshot.has_value()) {
            presentCount_ = sampleOutcome.sample.snapshot->presentCount;
            presentRefreshCount_ = sampleOutcome.sample.snapshot->presentRefreshCount;
        }
    }

    if (monitoring_ && probeApplied() && !sampleInFlight_) {
        probeWorker_->requestSample(probeGeneration_);
        sampleInFlight_ = true;
        sampleInFlightGeneration_ = probeGeneration_;
    }
}

void TimingDiagnosticsController::applyProbeCapability(
    const platform::PresentationStatisticsCapability& capability) {
    isIndirectDisplayWarning_ = capability.isIndirectDisplayPath;
    presentationDetail_ = QString::fromStdString(capability.technicalDetail);

    if (capability.driverKind.has_value()) {
        switch (*capability.driverKind) {
        case platform::PresentationStatisticsDriverKind::kHardware:
            driverKind_ = QStringLiteral("Hardware");
            break;
        case platform::PresentationStatisticsDriverKind::kWarp:
            driverKind_ = QStringLiteral("WARP");
            break;
        }
    } else {
        driverKind_ = QStringLiteral("未知");
    }

    switch (capability.status) {
    case platform::PresentationStatisticsStatus::kAvailable:
        systemPresentationStatus_ = QStringLiteral("可用 (Flip Model)");
        break;
    case platform::PresentationStatisticsStatus::kMediaStatisticsUnsupported:
        systemPresentationStatus_ = QStringLiteral("基础可用 (媒体统计受限)");
        break;
    case platform::PresentationStatisticsStatus::kRequiresFlipModel:
        systemPresentationStatus_ = QStringLiteral("不支持 (需 Flip 模型)");
        break;
    case platform::PresentationStatisticsStatus::kStatisticsDisjoint:
        systemPresentationStatus_ = QStringLiteral("不连贯 (重试中)");
        break;
    case platform::PresentationStatisticsStatus::kDeviceUnavailable:
        systemPresentationStatus_ = QStringLiteral("设备不可用");
        break;
    case platform::PresentationStatisticsStatus::kWindowUnavailable:
        systemPresentationStatus_ = QStringLiteral("窗口不可用");
        break;
    case platform::PresentationStatisticsStatus::kUnknown:
    default:
        systemPresentationStatus_ = QStringLiteral("未知 (未确认)");
        break;
    }
}

const application::PlaybackLatencyStats&
TimingDiagnosticsController::stage(const application::PlaybackEvidenceStage which) const noexcept {
    return latestRun_.stages[static_cast<std::size_t>(which)];
}

QString
TimingDiagnosticsController::observedP95Text(const application::PlaybackEvidenceStage which) const {
    if (stage(which).count == 0U) {
        return QStringLiteral("—");
    }
    const auto& observation = latestRun_.observedP95[static_cast<std::size_t>(which)];
    // Keep the upper bound valid at the displayed precision, including sub-millisecond values.
    const auto micros = observation.microseconds;
    const bool roundUp = micros % 100U >= (observation.upperBound ? 1U : 50U);
    const auto tenths = micros / 100U + static_cast<std::uint64_t>(roundUp);
    const auto value = QStringLiteral("%1.%2").arg(tenths / 10U).arg(tenths % 10U);
    return observation.upperBound ? QStringLiteral("≤") + value : value;
}

} // namespace dvs::ui
