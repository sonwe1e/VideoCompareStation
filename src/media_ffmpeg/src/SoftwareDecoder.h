#pragma once

#include "dvs/application/FrameHandle.h"
#include "dvs/domain/ComparisonSource.h"
#include "dvs/domain/MediaDescriptor.h"
#include "dvs/domain/Result.h"
#include "dvs/media/DecoderBackend.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace dvs::platform {
class FrameBudget;
class GraphicsDeviceBroker;
} // namespace dvs::platform

namespace dvs::media::internal {

struct DecodedFrame final {
    application::FrameHandle handle;
    domain::MediaTime presentationTime;
};

// Worker-local sink. Frames are matched against the display index before delivery.
// discard releases this attempt's speculative frames if the primary needs the budget.
struct ReverseDecodeTrail final {
    domain::FrameId firstFrame;
    std::function<void(domain::FrameId, DecodedFrame)> retain;
    std::function<void()> discard;
};

// Default bound on how far decodeSequential may walk forward from the decoder's parked cursor
// before it seeks instead. Read-ahead (≤4 frames), interactive steps (+1), and the reverse
// window walk (+1) all stay well inside it; beyond it a bounded seek is always cheaper than
// decoding every intermediate frame. Without this bound, a sequential request issued while the
// cursor was parked far behind (for example after seeks served by the dedicated exact decoder)
// walked thousands of frames and stalled interactive steps past their presentation deadline.
inline constexpr std::int64_t kDefaultMaximumSequentialStrideFrames = 16;

// One decoder owns one demuxer and codec context. It is intentionally used only by the provider
// actor that created it; no source pair ever shares seek or packet state.
class SoftwareDecoder final {
public:
    SoftwareDecoder(domain::SourceId sourceId,
                    domain::MediaDescriptor descriptor,
                    platform::FrameBudget& frameBudget,
                    const std::atomic<bool>* externalInterrupt = nullptr,
                    std::shared_ptr<platform::GraphicsDeviceBroker> deviceBroker = {},
                    std::uint32_t softwareThreadCount = 0U,
                    std::int64_t maximumSequentialStride = kDefaultMaximumSequentialStrideFrames,
                    std::size_t cachedDecoderSurfaces = 0U);
    ~SoftwareDecoder();

    SoftwareDecoder(const SoftwareDecoder&) = delete;
    SoftwareDecoder& operator=(const SoftwareDecoder&) = delete;
    SoftwareDecoder(SoftwareDecoder&&) = delete;
    SoftwareDecoder& operator=(SoftwareDecoder&&) = delete;

    [[nodiscard]] domain::Status open(const std::atomic<bool>& cancellationRequested);
    // Same open, but trusts a source-identity verification the caller performed moments ago
    // for the same file (the owning actor verifies once per source open and shares the result
    // with its exact decoder). The verify window widens only by the gap between the two opens
    // inside one actor control job; the stream-geometry re-check inside open still applies.
    [[nodiscard]] domain::Status
    openWithVerifiedIdentity(const std::atomic<bool>& cancellationRequested);
    // If requested, also returns the indexed predecessor when the seek naturally decodes it
    // and the shared budget can retain it after reserving the primary frame.
    [[nodiscard]] domain::Result<DecodedFrame>
    decodeExact(domain::FrameId frameId,
                const std::atomic<bool>& cancellationRequested,
                std::optional<DecodedFrame>* predecessor = nullptr,
                const ReverseDecodeTrail* trail = nullptr);
    // Continues from the decoder's cursor only while the target lies within the configured
    // sequential stride; a target further ahead seeks (with the bounded ordinal back-off)
    // instead of walking and decoding every intermediate frame.
    [[nodiscard]] domain::Result<DecodedFrame>
    decodeSequential(domain::FrameId frameId, const std::atomic<bool>& cancellationRequested);

    // Internal diagnostic used by component tests to keep the sequential path honest.
    [[nodiscard]] std::uint64_t exactSeekCount() const noexcept;
    // True when the most recent decode returned because the request was canceled or interrupted
    // rather than because the source failed. An interrupted decode leaves the demuxer and codec
    // in a clean, re-seekable state, so the owning actor must not reopen the source for it.
    [[nodiscard]] bool lastDecodeInterrupted() const noexcept;
    [[nodiscard]] media::DecoderBackend backend() const noexcept;
    [[nodiscard]] std::string fallbackReason() const;
    [[nodiscard]] domain::DeviceGeneration deviceGeneration() const noexcept;
    [[nodiscard]] bool needsDeviceReopen(domain::DeviceGeneration generation) const noexcept;

    void requestInterrupt() noexcept;
    void close() noexcept;

private:
    [[nodiscard]] domain::Status openInternal(const std::atomic<bool>& cancellationRequested,
                                              bool verifySourceIdentity);

    [[nodiscard]] domain::Result<DecodedFrame>
    decodeInternal(domain::FrameId frameId,
                   const std::atomic<bool>& cancellationRequested,
                   bool continueSequentially,
                   bool allowTimelineRecovery,
                   std::size_t seekOrdinalBackOff = 0U,
                   std::optional<DecodedFrame>* predecessor = nullptr,
                   const ReverseDecodeTrail* trail = nullptr);

    class Impl;

    std::unique_ptr<Impl> impl_;
};

} // namespace dvs::media::internal
