#include "SourceDecodeActor.h"

#include "dvs/application/PlaybackTrace.h"
#include "dvs/domain/MediaError.h"
#include "dvs/platform/GraphicsDeviceBroker.h"

#include <Windows.h>
#include <algorithm>
#include <bitset>
#include <chrono>
#include <exception>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace dvs::media::internal {
namespace {

constexpr std::size_t kExactCapacity = 1U;
constexpr std::size_t kSequentialCapacity = 2U;
constexpr std::size_t kPrefetchCapacity = 8U;
constexpr std::uint8_t kMaximumReadAheadCount = 4U;
// ADR-003 Reverse GOP Window: request-side desire is capped so a single held-backward burst
// cannot ask the actor to walk an unbounded GOP; the actor still shrinks to the byte budget.
constexpr std::uint8_t kMaximumReverseWindowFrames = 48U;
// Soft wall-clock budget for one reverse-window seed + sequential walk. The primary reverse
// frame is already complete; this bound keeps held-backward from stalling the decode worker
// on a long GOP when the next interactive target is already queued.
constexpr std::uint64_t kReverseWindowBuildBudgetMicroseconds = 80'000U;
// D04: the budget covers the complete fill including the mandatory seed decodeExact. A seed
// that already exceeded it skips the sequential walk so the wait is never "seed + full budget".
constexpr std::uint32_t kExactSoftwareThreadCount = 4U;
constexpr std::uint64_t kMaximumSoftwareExactFrameBytes = std::uint64_t{8U} * 1024U * 1024U;

[[nodiscard]] std::size_t cacheFrameSlots(const SourceFrameCache& cache,
                                          const std::size_t frameBytes,
                                          const DecoderBackend backend) noexcept {
    const std::size_t slots = frameBytes == 0U ? 0U : cache.capacityBytes() / frameBytes;
    return backend == DecoderBackend::D3d11Va ? (std::min)(slots, cache.decoderSurfaceLimit())
                                              : slots;
}

[[nodiscard]] bool
supportsDedicatedExactDecode(const domain::MediaDescriptor& descriptor) noexcept {
    if (descriptor.extent.width == 0U ||
        descriptor.extent.height >
            kMaximumSoftwareExactFrameBytes / static_cast<std::uint64_t>(descriptor.extent.width)) {
        return false;
    }
    const std::uint64_t pixels = static_cast<std::uint64_t>(descriptor.extent.width) *
                                 static_cast<std::uint64_t>(descriptor.extent.height);
    if (pixels > kMaximumSoftwareExactFrameBytes) {
        return false;
    }
    const std::uint64_t bytes = descriptor.bitDepth == 10U ? pixels * 3U : pixels + (pixels / 2U);
    return bytes <= kMaximumSoftwareExactFrameBytes;
}

[[nodiscard]] bool prefersHardwareExactDecode(const domain::MediaDescriptor& descriptor) noexcept {
    return descriptor.frameRate.has_value() && descriptor.frameRate->displayFps() >= 50.0;
}

[[nodiscard]] domain::MediaError
actorError(const domain::SourceId sourceId, std::string detail, const bool recoverable = true) {
    return domain::makeMediaError(domain::MediaErrorCode::kMediaDecodeFailed,
                                  domain::MediaOperation::kMediaDecode,
                                  sourceId,
                                  recoverable,
                                  std::move(detail));
}

// Decode-stage observation (trace kinds 23/24). Payload is the source frame id being decoded;
// the identity `req` carries the source id so a stalled actor is attributable, while
// session/epoch/generation come from the request context when present. A Started without its
// Completed is the signature of a decoder call that never returned.
void emitDecodeStageTrace(const application::TraceEventKind kind,
                          const SourceDecodeRequest& request,
                          const domain::SourceId sourceId,
                          const domain::FrameId frameId) noexcept {
    application::TraceIdentity identity{
        .request = domain::RequestId{static_cast<std::uint64_t>(sourceId)},
    };
    if (request.context.has_value()) {
        identity.session = request.context->playback.request.sessionId;
        identity.epoch = request.context->playback.request.sessionEpoch;
        identity.generation = request.context->playback.playbackGeneration;
    }
    application::PlaybackTrace::instance().record(
        kind, identity, static_cast<std::uint64_t>(frameId.value()));
}

[[nodiscard]] std::size_t capacityFor(const SourceDecodePriority priority) noexcept {
    switch (priority) {
    case SourceDecodePriority::Exact:
    case SourceDecodePriority::Reverse:
        return kExactCapacity;
    case SourceDecodePriority::Sequential:
        return kSequentialCapacity;
    case SourceDecodePriority::Prefetch:
        return kPrefetchCapacity;
    }
    std::terminate();
}

[[nodiscard]] bool olderPlaybackContext(const application::FrameRequestContext& candidate,
                                        const application::FrameRequestContext& newest) noexcept {
    const auto& candidatePlayback = candidate.playback;
    const auto& newestPlayback = newest.playback;
    return candidatePlayback.request.sessionId == newestPlayback.request.sessionId &&
           candidatePlayback.request.sessionEpoch == newestPlayback.request.sessionEpoch &&
           candidatePlayback.playbackGeneration.value() < newestPlayback.playbackGeneration.value();
}

} // namespace

SourceDecodeActor::SourceDecodeActor(const domain::SourceId sourceId,
                                     domain::MediaDescriptor descriptor,
                                     platform::FrameBudget& frameBudget,
                                     const std::atomic<bool>* const externalInterrupt,
                                     const bool lowPriority,
                                     const std::size_t cacheCapacityBytes,
                                     std::shared_ptr<platform::GraphicsDeviceBroker> deviceBroker,
                                     const std::size_t decoderSurfaceLimit)
    : sourceId_(sourceId), sourceFrameCount_(descriptor.frameCount.value),
      deviceBroker_(std::move(deviceBroker)),
      decoder_(std::make_unique<SoftwareDecoder>(sourceId,
                                                 descriptor,
                                                 frameBudget,
                                                 externalInterrupt,
                                                 deviceBroker_,
                                                 0U,
                                                 kDefaultMaximumSequentialStrideFrames,
                                                 decoderSurfaceLimit)),
      exactDecoder_(supportsDedicatedExactDecode(descriptor)
                        ? std::make_unique<SoftwareDecoder>(
                              sourceId,
                              descriptor,
                              frameBudget,
                              externalInterrupt,
                              prefersHardwareExactDecode(descriptor) ? deviceBroker_ : nullptr,
                              kExactSoftwareThreadCount,
                              kDefaultMaximumSequentialStrideFrames,
                              decoderSurfaceLimit)
                        : nullptr),
      backendStatus_{.sourceId = sourceId}, cache_(cacheCapacityBytes, decoderSurfaceLimit),
      cacheKey_{
          .sourceFingerprint = descriptor.sourceIdentity.has_value()
                                   ? descriptor.sourceIdentity->fingerprintSha256
                                   : descriptor.normalizedPath.generic_string(),
          .sourceFrame = domain::FrameId{0},
          .profile =
              NormalizationProfile{
                  .format = descriptor.bitDepth == 10U ? application::NormalizedFrameFormat::P010_10
                                                       : application::NormalizedFrameFormat::Nv12_8,
                  .width = descriptor.extent.width,
                  .height = descriptor.extent.height,
              },
      },
      worker_([this] { run(); }) {
    if (lowPriority) {
        static_cast<void>(SetThreadPriority(worker_.native_handle(), THREAD_PRIORITY_BELOW_NORMAL));
    }
    std::unique_lock lock{mutex_};
    condition_.wait(lock, [this] { return started_; });
}

SourceDecodeActor::~SourceDecodeActor() {
    shutdown();
}

domain::Status SourceDecodeActor::open(const std::atomic<bool>& cancellationRequested) {
    return openAsync(cancellationRequested).get();
}

std::future<domain::Status>
SourceDecodeActor::openAsync(const std::atomic<bool>& cancellationRequested) {
    ControlJob job{
        .kind = ControlKind::Open,
        .cancellationRequested = &cancellationRequested,
    };
    std::future<domain::Status> completion = job.completion.get_future();
    {
        std::scoped_lock lock{mutex_};
        if (stopping_) {
            job.completion.set_value(domain::Status::failure(
                actorError(sourceId_, "The source decode actor is closed.")));
            return completion;
        }
        controlQueue_.push_back(std::move(job));
    }
    condition_.notify_one();
    return completion;
}

SourceDecodeSubmission SourceDecodeActor::submit(SourceDecodeRequest request) {
    auto promise = std::make_shared<std::promise<domain::Result<DecodedFrame>>>();
    std::future<domain::Result<DecodedFrame>> completion = promise->get_future();
    const application::PortSubmitResult status =
        submit(std::move(request), [promise](domain::Result<DecodedFrame> result) {
            promise->set_value(std::move(result));
        });
    return SourceDecodeSubmission{
        .status = status,
        .completion = std::move(completion),
    };
}

application::PortSubmitResult SourceDecodeActor::submit(SourceDecodeRequest request,
                                                        SourceDecodeCompletion completion) {
    if (request.cancellationRequested == nullptr || !request.frameId.isValid() ||
        request.readAheadCount > kMaximumReadAheadCount ||
        request.reverseWindowFrames > kMaximumReverseWindowFrames || !completion) {
        return application::PortSubmitResult::Closed;
    }

    DecodeJob job{
        .request = std::move(request),
        .completion = std::move(completion),
    };
    std::vector<DecodeJob> displaced;
    {
        std::scoped_lock lock{mutex_};
        if (stopping_) {
            return application::PortSubmitResult::Closed;
        }

        if (job.request.context.has_value()) {
            if (deviceBroker_ &&
                job.request.context->deviceGeneration != deviceBroker_->currentGeneration()) {
                return application::PortSubmitResult::Closed;
            }
            if (latestContext_.has_value() &&
                olderPlaybackContext(*job.request.context, *latestContext_)) {
                return application::PortSubmitResult::Closed;
            }
            if (!latestContext_.has_value() ||
                olderPlaybackContext(*latestContext_, *job.request.context)) {
                latestContext_ = job.request.context;
                const auto discardOlder = [this, &displaced](std::deque<DecodeJob>& queue) {
                    auto iterator = queue.begin();
                    while (iterator != queue.end()) {
                        if (iterator->request.context.has_value() &&
                            olderPlaybackContext(*iterator->request.context, *latestContext_)) {
                            displaced.push_back(std::move(*iterator));
                            iterator = queue.erase(iterator);
                        } else {
                            ++iterator;
                        }
                    }
                };
                discardOlder(exactQueue_);
                discardOlder(sequentialQueue_);
                discardOlder(prefetchQueue_);
            }
        }

        if (job.request.priority == SourceDecodePriority::Exact ||
            job.request.priority == SourceDecodePriority::Reverse) {
            while (!prefetchQueue_.empty()) {
                displaced.push_back(std::move(prefetchQueue_.front()));
                prefetchQueue_.pop_front();
            }
        }

        std::deque<DecodeJob>& queue = queueFor(job.request.priority);
        // Any new decode job retires a speculative reverse seed: playback, a seek and a step all
        // need the worker more than an opportunistic window build does. Set under the mailbox
        // lock, before the job is visible, so the worker cannot clear it in between.
        reverseSeedCancelled_.store(true, std::memory_order_release);
        while (queue.size() >= capacityFor(job.request.priority)) {
            displaced.push_back(std::move(queue.front()));
            queue.pop_front();
        }
        queue.push_back(std::move(job));
    }
    for (DecodeJob& canceled : displaced) {
        completeCanceled(std::move(canceled));
    }
    condition_.notify_one();
    return application::PortSubmitResult::Accepted;
}

void SourceDecodeActor::close() noexcept { // NOLINT(bugprone-exception-escape): control-path
                                           // allocation
    ControlJob job{.kind = ControlKind::Close};
    std::future<domain::Status> completion = job.completion.get_future();
    {
        std::scoped_lock lock{mutex_};
        if (stopping_) {
            return;
        }
        cancelQueuedLocked();
        controlQueue_.push_back(std::move(job));
    }
    requestInterrupt();
    condition_.notify_one();
    static_cast<void>(completion.get());
}

void SourceDecodeActor::requestInterrupt() noexcept {
    decoder_->requestInterrupt();
    if (exactDecoder_ != nullptr) {
        exactDecoder_->requestInterrupt();
    }
}

void SourceDecodeActor::shutdown() noexcept {
    {
        std::scoped_lock lock{mutex_};
        if (stopping_) {
            return;
        }
        stopping_ = true;
        cancelQueuedLocked();
    }
    requestInterrupt();
    condition_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

std::thread::id SourceDecodeActor::workerThreadId() const noexcept {
    std::scoped_lock lock{mutex_};
    return workerThreadId_;
}

std::thread::id SourceDecodeActor::lastDecodeThreadId() const noexcept {
    std::scoped_lock lock{mutex_};
    return lastDecodeThreadId_;
}

std::uint64_t SourceDecodeActor::completedDecodeCount() const noexcept {
    std::scoped_lock lock{mutex_};
    return completedDecodeCount_;
}

media::DecoderBackendStatus SourceDecodeActor::backendStatus() const {
    std::scoped_lock lock{mutex_};
    return backendStatus_;
}

std::deque<SourceDecodeActor::DecodeJob>&
SourceDecodeActor::queueFor(const SourceDecodePriority priority) noexcept {
    switch (priority) {
    case SourceDecodePriority::Exact:
    case SourceDecodePriority::Reverse:
        return exactQueue_;
    case SourceDecodePriority::Sequential:
        return sequentialQueue_;
    case SourceDecodePriority::Prefetch:
        return prefetchQueue_;
    }
    std::terminate();
}

bool SourceDecodeActor::hasPendingLocked() const noexcept {
    return !controlQueue_.empty() || !exactQueue_.empty() || !sequentialQueue_.empty() ||
           !prefetchQueue_.empty();
}

void SourceDecodeActor::refreshDeviceGeneration() noexcept {
    if (!deviceBroker_) {
        return;
    }
    const auto generation = deviceBroker_->currentGeneration();
    if (generation == observedDeviceGeneration_) {
        return;
    }
    observedDeviceGeneration_ = generation;
    cache_.discardObsoleteSurfaces(generation);
    if (decoder_->needsDeviceReopen(generation)) {
        decoder_->close();
        decoderNeedsReopen_ = true;
    }
    if (exactDecoder_ && exactDecoder_->needsDeviceReopen(generation)) {
        exactDecoder_->close();
        exactDecoderNeedsReopen_ = true;
    }
    const std::scoped_lock lock{mutex_};
    backendStatus_.backend = decoder_->backend();
    backendStatus_.deviceGeneration = decoder_->deviceGeneration();
    backendStatus_.cacheEvictCount = cache_.evictionCount();
    backendStatus_.cacheEntryCount = cache_.entryCount();
    backendStatus_.cacheRetainedBytes = cache_.retainedBytes();
}

bool SourceDecodeActor::deviceIsCurrent() const noexcept {
    return !deviceBroker_ || observedDeviceGeneration_ == deviceBroker_->currentGeneration();
}

std::optional<SourceDecodeActor::DecodeJob> SourceDecodeActor::takeNextDecodeLocked() {
    const auto take = [](std::deque<DecodeJob>& queue) -> std::optional<DecodeJob> {
        if (queue.empty()) {
            return std::nullopt;
        }
        DecodeJob job = std::move(queue.front());
        queue.pop_front();
        return job;
    };
    if (std::optional<DecodeJob> job = take(exactQueue_)) {
        return job;
    }
    if (std::optional<DecodeJob> job = take(sequentialQueue_)) {
        return job;
    }
    return take(prefetchQueue_);
}

void SourceDecodeActor::run() noexcept { // NOLINT(bugprone-exception-escape): actor thread entry
    {
        std::scoped_lock lock{mutex_};
        workerThreadId_ = std::this_thread::get_id();
        started_ = true;
    }
    condition_.notify_all();

    for (;;) {
        std::optional<ControlJob> control;
        std::optional<DecodeJob> decode;
        {
            std::unique_lock lock{mutex_};
            condition_.wait(lock, [this] { return stopping_ || hasPendingLocked(); });
            if (stopping_) {
                break;
            }
            if (!controlQueue_.empty()) {
                control = std::move(controlQueue_.front());
                controlQueue_.pop_front();
            } else {
                decode = takeNextDecodeLocked();
                // Serving a job retires the preemption signal that admitted it; anything stored
                // after this point belongs to a later request.
                if (decode.has_value()) {
                    reverseSeedCancelled_.store(false, std::memory_order_release);
                }
            }
        }

        if (control.has_value()) {
            if (control->kind == ControlKind::Open && control->cancellationRequested != nullptr) {
                domain::Status status = decoder_->open(*control->cancellationRequested);
                if (status && exactDecoder_ != nullptr) {
                    // The exact decoder opens the same file milliseconds after the main
                    // decoder inside this control job; reuse the identity the main open just
                    // verified instead of hashing head and tail a second time.
                    status =
                        exactDecoder_->openWithVerifiedIdentity(*control->cancellationRequested);
                }
                decoderNeedsReopen_ = false;
                exactDecoderNeedsReopen_ = false;
                {
                    std::scoped_lock lock{mutex_};
                    completedDecodeCount_ = 0U;
                    cacheHitCount_ = 0U;
                    totalDecodeMicroseconds_ = 0U;
                    maximumDecodeMicroseconds_ = 0U;
                    decodeLatencyReservoir_.reset();
                    decodeLatencyStats_ = application::PlaybackLatencyStats{};
                    reverseWindowHitCount_ = 0U;
                    reverseWindowBuildCount_ = 0U;
                    reverseWindowBuiltFrameCount_ = 0U;
                    reverseWindowBuildMicroseconds_ = 0U;
                    reverseWindowBuildMaximumMicroseconds_ = 0U;
                    reverseExactFallbackCount_ = 0U;
                    cache_.clear();
                    cache_.resetStatistics();
                    backendStatus_ = media::DecoderBackendStatus{
                        .sourceId = sourceId_,
                        .backend = decoder_->backend(),
                        .fallbackReason = decoder_->fallbackReason(),
                        .deviceGeneration = decoder_->deviceGeneration(),
                    };
                }
                control->completion.set_value(std::move(status));
            } else {
                decoder_->close();
                if (exactDecoder_ != nullptr) {
                    exactDecoder_->close();
                }
                decoderNeedsReopen_ = false;
                exactDecoderNeedsReopen_ = false;
                cache_.clear();
                {
                    std::scoped_lock lock{mutex_};
                    backendStatus_ = media::DecoderBackendStatus{.sourceId = sourceId_};
                }
                control->completion.set_value(domain::Status::success());
            }
            continue;
        }
        if (!decode.has_value()) {
            continue;
        }
        refreshDeviceGeneration();
        if (decode->request.cancellationRequested->load(std::memory_order_acquire) ||
            (deviceBroker_ && decode->request.context &&
             decode->request.context->deviceGeneration != observedDeviceGeneration_)) {
            completeCanceled(std::move(*decode));
            continue;
        }

        const auto recordDecode = [this](const std::uint64_t decodeMicroseconds) {
            std::scoped_lock lock{mutex_};
            lastDecodeThreadId_ = std::this_thread::get_id();
            ++completedDecodeCount_;
            totalDecodeMicroseconds_ += decodeMicroseconds;
            maximumDecodeMicroseconds_ = std::max(maximumDecodeMicroseconds_, decodeMicroseconds);
            // E03: decode-duration sample for the per-source percentile fields. Sorted insert
            // into a bounded reservoir stays nanosecond-scale next to the decode it measures.
            decodeLatencyReservoir_.add(decodeMicroseconds, decodeLatencyStats_);
            decodeLatencyReservoir_.finalizeStats(decodeLatencyStats_);
            // After a device change an exact seek can reopen its decoder before playback
            // needs the primary decoder. Report the live backend during that interval.
            const SoftwareDecoder& activeDecoder =
                decoderNeedsReopen_ && exactDecoder_ && !exactDecoderNeedsReopen_ ? *exactDecoder_
                                                                                  : *decoder_;
            backendStatus_ = media::DecoderBackendStatus{
                .sourceId = sourceId_,
                .backend = activeDecoder.backend(),
                .fallbackReason = activeDecoder.fallbackReason(),
                .deviceGeneration = activeDecoder.deviceGeneration(),
                .completedDecodeCount = completedDecodeCount_,
                .cacheHitCount = cacheHitCount_,
                .exactSeekCount = decoder_->exactSeekCount() +
                                  (exactDecoder_ != nullptr ? exactDecoder_->exactSeekCount() : 0U),
                .totalDecodeMicroseconds = totalDecodeMicroseconds_,
                .maximumDecodeMicroseconds = maximumDecodeMicroseconds_,
                .reverseWindowHitCount = reverseWindowHitCount_,
                .reverseWindowBuildCount = reverseWindowBuildCount_,
                .reverseWindowBuiltFrameCount = reverseWindowBuiltFrameCount_,
                .reverseWindowBuildMicroseconds = reverseWindowBuildMicroseconds_,
                .reverseWindowBuildMaximumMicroseconds = reverseWindowBuildMaximumMicroseconds_,
                .reverseExactFallbackCount = reverseExactFallbackCount_,
                .cacheEvictCount = cache_.evictionCount(),
                .cacheEntryCount = cache_.entryCount(),
                .cacheRetainedBytes = cache_.retainedBytes(),
                .decodeP50Microseconds = decodeLatencyStats_.p50Microseconds,
                .decodeP95Microseconds = decodeLatencyStats_.p95Microseconds,
                .decodeP99Microseconds = decodeLatencyStats_.p99Microseconds,
                .decodeLatencyTruncatedSamples = decodeLatencyStats_.truncatedSampleCount,
            };
        };
        const auto refreshReverseMetrics = [this] {
            std::scoped_lock lock{mutex_};
            backendStatus_.reverseWindowHitCount = reverseWindowHitCount_;
            backendStatus_.reverseWindowBuildCount = reverseWindowBuildCount_;
            backendStatus_.reverseWindowBuiltFrameCount = reverseWindowBuiltFrameCount_;
            backendStatus_.reverseWindowBuildMicroseconds = reverseWindowBuildMicroseconds_;
            backendStatus_.reverseWindowBuildMaximumMicroseconds =
                reverseWindowBuildMaximumMicroseconds_;
            backendStatus_.reverseExactFallbackCount = reverseExactFallbackCount_;
            backendStatus_.exactSeekCount =
                decoder_->exactSeekCount() +
                (exactDecoder_ != nullptr ? exactDecoder_->exactSeekCount() : 0U);
            backendStatus_.cacheEvictCount = cache_.evictionCount();
            backendStatus_.cacheEntryCount = cache_.entryCount();
            backendStatus_.cacheRetainedBytes = cache_.retainedBytes();
        };
        const auto reverseWorkInterrupted = [this](const SourceDecodeRequest& request) {
            if (request.cancellationRequested != nullptr &&
                request.cancellationRequested->load(std::memory_order_acquire)) {
                return true;
            }
            const std::scoped_lock lock{mutex_};
            // Speculative warmup must yield to playback, a new exact seek, open/close, or
            // sequential work. A queued successor is also a stop, not a reason to keep walking:
            // it means the caller is stepping faster than one window build, so finishing the
            // walk would delay the step the window was meant to serve.
            return !deviceIsCurrent() || stopping_ || !controlQueue_.empty() ||
                   !exactQueue_.empty() || !sequentialQueue_.empty();
        };
        const auto fillReadAhead = [this, &recordDecode](const SourceDecodeRequest& request,
                                                         const std::size_t frameBytes) {
            if (request.priority != SourceDecodePriority::Sequential ||
                request.readAheadCount == 0U || frameBytes == 0U || decoderNeedsReopen_) {
                return;
            }
            const std::size_t cacheFrameCapacity = cache_.capacityBytes() / frameBytes;
            // A one-frame cache cannot provide meaningful look-ahead and requires an extra
            // transient allocation before it can evict its current entry. At 4K P010 that
            // transient overlaps render-generation retirement and can exhaust the shared budget.
            if (cacheFrameCapacity < 2U) {
                cache_.clear();
                return;
            }
            // A restarted forward step keeps its current frame for direction reversals.
            // The same limit applies when that step is revisited from cache.
            auto successorSlots = cacheFrameCapacity;
            if (!request.continueSequentially) {
                const auto restartSlots = cacheFrameSlots(cache_, frameBytes, decoder_->backend());
                if (restartSlots < 2U) {
                    return;
                }
                successorSlots = restartSlots - 1U;
            }
            const auto effectiveReadAhead = static_cast<std::uint8_t>(
                std::min<std::size_t>(request.readAheadCount, successorSlots));
            for (std::uint8_t offset = 1U; offset <= effectiveReadAhead; ++offset) {
                bool urgentWorkQueued = false;
                {
                    const std::scoped_lock lock{mutex_};
                    urgentWorkQueued = stopping_ || !controlQueue_.empty() ||
                                       !exactQueue_.empty() || !sequentialQueue_.empty();
                }
                if (urgentWorkQueued || !deviceIsCurrent() ||
                    request.cancellationRequested->load(std::memory_order_acquire)) {
                    break;
                }

                const std::int64_t base = request.frameId.value();
                if (base > (std::numeric_limits<std::int64_t>::max)() - offset) {
                    break;
                }
                const domain::FrameId candidate{base + offset};
                if (candidate.value() >= sourceFrameCount_) {
                    break;
                }
                cacheKey_.sourceFrame = candidate;
                if (cache_.find(cacheKey_).has_value()) {
                    continue;
                }

                const auto started = std::chrono::steady_clock::now();
                emitDecodeStageTrace(application::TraceEventKind::SourceDecodeStarted,
                                     request,
                                     sourceId_,
                                     candidate);
                domain::Result<DecodedFrame> result =
                    decoder_->decodeSequential(candidate, *request.cancellationRequested);
                emitDecodeStageTrace(application::TraceEventKind::SourceDecodeCompleted,
                                     request,
                                     sourceId_,
                                     candidate);
                const auto elapsed = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - started)
                        .count());
                recordDecode(elapsed);
                if (!result) {
                    break;
                }
                cache_.insert(cacheKey_,
                              CachedSourceFrame{
                                  .handle = result.value().handle,
                                  .presentationTime = result.value().presentationTime,
                              });
            }
        };
        cacheKey_.sourceFrame = decode->request.frameId;
        if (std::optional<CachedSourceFrame> cached = cache_.find(cacheKey_)) {
            if (!deviceIsCurrent()) {
                completeCanceled(std::move(*decode));
                continue;
            }
            {
                std::scoped_lock lock{mutex_};
                ++cacheHitCount_;
                if (decode->request.priority == SourceDecodePriority::Reverse) {
                    // A reverse target served from the GOP-window cache is a window hit.
                    ++reverseWindowHitCount_;
                    backendStatus_.reverseWindowHitCount = reverseWindowHitCount_;
                }
                backendStatus_.cacheHitCount = cacheHitCount_;
            }
            if (decode->request.context.has_value()) {
                const auto& request = decode->request.context->playback.request;
                application::PlaybackTrace::instance().record(
                    application::TraceEventKind::CacheHit,
                    application::TraceIdentity{
                        .session = request.sessionId,
                        .epoch = request.sessionEpoch,
                        .request = request.requestId,
                    },
                    static_cast<std::uint64_t>(cacheKey_.sourceFrame.value()));
            }
            const SourceDecodeRequest readAheadRequest = decode->request;
            const std::size_t frameBytes = cached->handle.accountedBytes();
            complete(std::move(*decode),
                     domain::Result<DecodedFrame>::success(DecodedFrame{
                         .handle = std::move(cached->handle),
                         .presentationTime = cached->presentationTime,
                     }));
            fillReadAhead(readAheadRequest, frameBytes);
            // Cache-hit reverse steps do NOT rebuild the GOP window: the window already covers
            // this target. Exhaustion falls through to a Reverse cache-miss, which exact-seeds
            // the next window below the new target (ADR-003).
            continue;
        }

        const bool preferSequentialDecode =
            decode->request.continueSequentially ||
            decode->request.priority == SourceDecodePriority::Prefetch;
        const auto decodeStarted = std::chrono::steady_clock::now();
        const bool useDedicatedExactDecoder =
            exactDecoder_ != nullptr &&
            (decode->request.priority == SourceDecodePriority::Exact ||
             decode->request.priority == SourceDecodePriority::Reverse ||
             decode->request.priority == SourceDecodePriority::Prefetch);
        SoftwareDecoder& selectedDecoder = useDedicatedExactDecoder ? *exactDecoder_ : *decoder_;
        bool& selectedDecoderNeedsReopen =
            useDedicatedExactDecoder ? exactDecoderNeedsReopen_ : decoderNeedsReopen_;
        domain::Result<DecodedFrame> result = domain::Result<DecodedFrame>::failure(
            actorError(sourceId_, "The source decoder could not be reopened after interruption."));
        if (selectedDecoderNeedsReopen) {
            application::PlaybackTrace::instance().record(
                application::TraceEventKind::DecoderReopen,
                application::TraceIdentity{
                    .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
                static_cast<std::uint64_t>(decode->request.frameId.value()));
            const domain::Status reopened =
                selectedDecoder.open(*decode->request.cancellationRequested);
            if (reopened) {
                selectedDecoderNeedsReopen = false;
            } else {
                result = domain::Result<DecodedFrame>::failure(reopened.error());
            }
        }
        if (!selectedDecoderNeedsReopen) {
            emitDecodeStageTrace(application::TraceEventKind::SourceDecodeStarted,
                                 decode->request,
                                 sourceId_,
                                 decode->request.frameId);
            result = preferSequentialDecode
                         ? selectedDecoder.decodeSequential(decode->request.frameId,
                                                            *decode->request.cancellationRequested)
                         : decodeExact(selectedDecoder, decode->request);
            emitDecodeStageTrace(application::TraceEventKind::SourceDecodeCompleted,
                                 decode->request,
                                 sourceId_,
                                 decode->request.frameId);
        }
        if (!result && !selectedDecoder.lastDecodeInterrupted()) {
            // FFmpeg may have stopped while an AVIO packet was only partially consumed. Reopen
            // from the actor before this decoder accepts another request; the decoder itself
            // remains a single-operation component and never mutates its lifecycle recursively.
            // An interrupted decode is excluded: cancellation is a clean stop that already
            // flushed the codec and demuxer state, and every exact request re-seeks before it
            // decodes, so reopening would only re-open the same file for nothing.
            selectedDecoderNeedsReopen = true;
        }
        const auto decodeMicroseconds =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                           std::chrono::steady_clock::now() - decodeStarted)
                                           .count());
        if (result && !deviceIsCurrent()) {
            result = domain::Result<DecodedFrame>::failure(
                actorError(sourceId_, "The graphics device changed before frame delivery."));
        }
        const bool decoded = static_cast<bool>(result);
        const std::size_t frameBytes = decoded ? result.value().handle.accountedBytes() : 0U;
        // A forward step after a direction change may have needed a fresh GOP seek. Keep that
        // target for a return step when the cache can also hold a successor.
        const bool retainInCache = decode->request.priority != SourceDecodePriority::Sequential ||
                                   (!decode->request.continueSequentially &&
                                    cacheFrameSlots(cache_, frameBytes, decoder_->backend()) >= 2U);
        if (decoded && retainInCache) {
            cache_.insert(cacheKey_,
                          CachedSourceFrame{
                              .handle = result.value().handle,
                              .presentationTime = result.value().presentationTime,
                          });
        }
        recordDecode(decodeMicroseconds);
        const SourceDecodeRequest readAheadRequest = decode->request;
        complete(std::move(*decode), std::move(result));
        if (decoded) {
            fillReadAhead(readAheadRequest, frameBytes);
            fillReverseGopWindow(readAheadRequest,
                                 frameBytes,
                                 selectedDecoder,
                                 recordDecode,
                                 reverseWorkInterrupted,
                                 refreshReverseMetrics);
        }
    }
    decoder_->close();
    if (exactDecoder_ != nullptr) {
        exactDecoder_->close();
    }
}

domain::Result<DecodedFrame> SourceDecodeActor::decodeExact(SoftwareDecoder& decoder,
                                                            const SourceDecodeRequest& request) {
    const auto& profile = cacheKey_.profile;
    const auto bytes = estimatedFrameBytes(profile.width, profile.height, profile.format);
    const auto slots = cacheFrameSlots(cache_, bytes, decoder.backend());
    if (!request.retainSeekPredecessor || request.frameId.value() <= 0 || slots < 2U) {
        return decoder.decodeExact(request.frameId, *request.cancellationRequested);
    }
    if (request.priority == SourceDecodePriority::Reverse && request.reverseWindowFrames > 0U) {
        const auto depth = (std::min)({slots - 1U,
                                       static_cast<std::size_t>(request.reverseWindowFrames),
                                       kMaximumSourceCacheFrames,
                                       static_cast<std::size_t>(request.frameId.value())});
        return decodeReverseTrail(decoder, request, depth);
    }
    SourceFrameCacheKey previousKey = cacheKey_;
    previousKey.sourceFrame = domain::FrameId{request.frameId.value() - 1};
    std::optional<DecodedFrame> previous;
    auto target = decoder.decodeExact(request.frameId,
                                      *request.cancellationRequested,
                                      cache_.find(previousKey) ? nullptr : &previous);
    if (previous) {
        cache_.insert(std::move(previousKey),
                      CachedSourceFrame{
                          .handle = std::move(previous->handle),
                          .presentationTime = previous->presentationTime,
                      });
    }
    return target;
}

domain::Result<DecodedFrame> SourceDecodeActor::decodeReverseTrail(
    SoftwareDecoder& decoder, const SourceDecodeRequest& request, const std::size_t depth) {
    SourceFrameCacheKey key = cacheKey_;
    const auto first = request.frameId.value() - static_cast<std::int64_t>(depth);
    std::bitset<kMaximumSourceCacheFrames> inserted;
    const ReverseDecodeTrail trail{
        .firstFrame = domain::FrameId{first},
        .retain =
            [&](domain::FrameId id, DecodedFrame frame) {
                key.sourceFrame = id;
                if (!cache_.find(key)) {
                    cache_.insert(
                        key, CachedSourceFrame{std::move(frame.handle), frame.presentationTime});
                    inserted.set(static_cast<std::size_t>(id.value() - first));
                }
            },
        .discard =
            [&] {
                for (std::size_t i = 0; i < depth; ++i) {
                    if (inserted[i]) {
                        key.sourceFrame = domain::FrameId{first + static_cast<std::int64_t>(i)};
                        cache_.erase(key);
                    }
                }
                inserted.reset();
            },
    };
    return decoder.decodeExact(request.frameId, *request.cancellationRequested, nullptr, &trail);
}

void SourceDecodeActor::cancelQueuedLocked() {
    const auto cancel = [this](std::deque<DecodeJob>& queue) {
        while (!queue.empty()) {
            DecodeJob job = std::move(queue.front());
            queue.pop_front();
            completeCanceled(std::move(job));
        }
    };
    cancel(exactQueue_);
    cancel(sequentialQueue_);
    cancel(prefetchQueue_);
}

void SourceDecodeActor::completeCanceled(DecodeJob job) noexcept {
    complete(std::move(job),
             domain::Result<DecodedFrame>::failure(
                 actorError(sourceId_, "The queued source decode request was superseded.")));
}

void SourceDecodeActor::complete(
    DecodeJob job, // NOLINT(performance-unnecessary-value-param): moved into the sink
    domain::Result<DecodedFrame> result) noexcept {
    try {
        job.completion(std::move(result));
    } catch (...) { // NOLINT(bugprone-empty-catch): sink failures must not take the actor down
    }
}

void SourceDecodeActor::fillReverseGopWindow(
    const SourceDecodeRequest& request,
    const std::size_t frameBytes,
    SoftwareDecoder& selectedDecoder,
    const std::function<void(std::uint64_t)>& recordDecode,
    const std::function<bool(const SourceDecodeRequest&)>& interrupted,
    const std::function<void()>& refreshMetrics) noexcept {
    if (request.priority != SourceDecodePriority::Reverse || request.reverseWindowFrames == 0U ||
        frameBytes == 0U || !request.frameId.isValid()) {
        return;
    }
    const std::int64_t base = request.frameId.value();
    if (base <= 0) {
        return;
    }

    const auto cacheFrameCapacity = cacheFrameSlots(cache_, frameBytes, selectedDecoder.backend());
    // Held-backward hardware/size gate: a cache that cannot retain a useful multi-frame window
    // must not block reverse steps on speculative builds. Per-step Exact remains correct.
    if (cacheFrameCapacity < 2U) {
        {
            std::scoped_lock lock{mutex_};
            ++reverseExactFallbackCount_;
            backendStatus_.reverseExactFallbackCount = reverseExactFallbackCount_;
        }
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::ReverseExactFallback,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
            static_cast<std::uint64_t>(base));
        return;
    }

    if (request.retainSeekPredecessor) {
        cacheKey_.sourceFrame = domain::FrameId{base - 1};
        if (cache_.find(cacheKey_)) {
            // The natural tail already serves the next step. Starting a second keyframe seek
            // here would put speculative work ahead of the next interactive request.
            return;
        }
    }
    const std::size_t budgetFrames = static_cast<std::size_t>(std::min<std::uint8_t>(
        request.reverseWindowFrames,
        static_cast<std::uint8_t>((std::min)(
            cacheFrameCapacity, static_cast<std::size_t>(kMaximumReverseWindowFrames)))));
    const std::int64_t windowStart =
        (std::max)(std::int64_t{0}, base - static_cast<std::int64_t>(budgetFrames));

    std::int64_t lowestMissing = base;
    for (std::int64_t candidate = windowStart; candidate < base; ++candidate) {
        cacheKey_.sourceFrame = domain::FrameId{candidate};
        if (!cache_.find(cacheKey_).has_value()) {
            lowestMissing = candidate;
            break;
        }
    }
    if (lowestMissing == base) {
        {
            std::scoped_lock lock{mutex_};
            ++reverseWindowHitCount_;
            backendStatus_.reverseWindowHitCount = reverseWindowHitCount_;
        }
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::ReverseWindowHit,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
            static_cast<std::uint64_t>(base));
        return;
    }

    if (interrupted(request) || reverseSeedCancelled_.load(std::memory_order_acquire)) {
        {
            std::scoped_lock lock{mutex_};
            ++reverseExactFallbackCount_;
            backendStatus_.reverseExactFallbackCount = reverseExactFallbackCount_;
        }
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::ReverseExactFallback,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
            static_cast<std::uint64_t>(base));
        return;
    }

    const auto buildStarted = std::chrono::steady_clock::now();
    // ADR-006/ADR-003: one Exact seed at the lowest uncached reverse target, then sequential
    // walk upward. A long GOP costs one seek instead of one seek per held-backward step. The
    // seed carries the preemption flag rather than the request flag: a newer step must be able
    // to stop this speculative seek mid-flight, and the caller's frame is already delivered.
    cacheKey_.sourceFrame = domain::FrameId{lowestMissing};
    emitDecodeStageTrace(application::TraceEventKind::SourceDecodeStarted,
                         request,
                         sourceId_,
                         domain::FrameId{lowestMissing});
    domain::Result<DecodedFrame> seed =
        selectedDecoder.decodeExact(domain::FrameId{lowestMissing}, reverseSeedCancelled_);
    emitDecodeStageTrace(application::TraceEventKind::SourceDecodeCompleted,
                         request,
                         sourceId_,
                         domain::FrameId{lowestMissing});
    if (!seed) {
        {
            std::scoped_lock lock{mutex_};
            ++reverseExactFallbackCount_;
            backendStatus_.reverseExactFallbackCount = reverseExactFallbackCount_;
        }
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::ReverseExactFallback,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
            static_cast<std::uint64_t>(base));
        return;
    }
    cache_.insert(cacheKey_,
                  CachedSourceFrame{
                      .handle = seed.value().handle,
                      .presentationTime = seed.value().presentationTime,
                  });
    std::uint64_t builtFrames = 1U;

    // D04: a newer seek/playback after the seed abandons the remaining walk immediately.
    if (interrupted(request)) {
        const auto partialMicroseconds =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                           std::chrono::steady_clock::now() - buildStarted)
                                           .count());
        {
            std::scoped_lock lock{mutex_};
            ++reverseWindowBuildCount_;
            reverseWindowBuiltFrameCount_ += builtFrames;
            reverseWindowBuildMicroseconds_ += partialMicroseconds;
            reverseWindowBuildMaximumMicroseconds_ =
                std::max(reverseWindowBuildMaximumMicroseconds_, partialMicroseconds);
        }
        refreshMetrics();
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::ReverseWindowBuilt,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
            builtFrames);
        return;
    }

    for (std::int64_t candidate = lowestMissing + 1; candidate < base; ++candidate) {
        if (interrupted(request)) {
            break;
        }
        const auto elapsed =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                           std::chrono::steady_clock::now() - buildStarted)
                                           .count());
        if (elapsed > kReverseWindowBuildBudgetMicroseconds) {
            break;
        }
        const auto decodeStarted = std::chrono::steady_clock::now();
        emitDecodeStageTrace(application::TraceEventKind::SourceDecodeStarted,
                             request,
                             sourceId_,
                             domain::FrameId{candidate});
        domain::Result<DecodedFrame> decoded = selectedDecoder.decodeSequential(
            domain::FrameId{candidate}, *request.cancellationRequested);
        emitDecodeStageTrace(application::TraceEventKind::SourceDecodeCompleted,
                             request,
                             sourceId_,
                             domain::FrameId{candidate});
        const auto decodeElapsed =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                           std::chrono::steady_clock::now() - decodeStarted)
                                           .count());
        recordDecode(decodeElapsed);
        if (!decoded) {
            break;
        }
        cacheKey_.sourceFrame = domain::FrameId{candidate};
        if (!cache_.find(cacheKey_).has_value()) {
            cache_.insert(cacheKey_,
                          CachedSourceFrame{
                              .handle = decoded.value().handle,
                              .presentationTime = decoded.value().presentationTime,
                          });
            // Only frames actually retained count as built: the trace payload is documented as
            // the number of frames in the built window, so a re-decode of an already-cached
            // frame must not inflate it past the window's real size.
            ++builtFrames;
        }
    }

    const auto buildMicroseconds =
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                       std::chrono::steady_clock::now() - buildStarted)
                                       .count());
    {
        std::scoped_lock lock{mutex_};
        ++reverseWindowBuildCount_;
        reverseWindowBuiltFrameCount_ += builtFrames;
        reverseWindowBuildMicroseconds_ += buildMicroseconds;
        reverseWindowBuildMaximumMicroseconds_ =
            std::max(reverseWindowBuildMaximumMicroseconds_, buildMicroseconds);
    }
    refreshMetrics();
    application::PlaybackTrace::instance().record(
        application::TraceEventKind::ReverseWindowBuilt,
        application::TraceIdentity{.request =
                                       domain::RequestId{static_cast<std::uint64_t>(sourceId_)}},
        builtFrames);
}

} // namespace dvs::media::internal
