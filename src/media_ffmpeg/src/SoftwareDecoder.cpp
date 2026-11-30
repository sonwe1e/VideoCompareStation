#include "SoftwareDecoder.h"

#include "dvs/application/PlaybackTrace.h"
#include "dvs/platform/D3d11DecodedFrameResource.h"
#include "dvs/platform/FrameResourceFactory.h"
#include "dvs/platform/GraphicsDeviceBroker.h"
#include "dvs/platform/SourceIdentityService.h"
#include "dvs/platform/WindowsPaths.h"

#include "AvRaii.h"
#include "FrameTimelineIndex.h"
#include "SourceFrameCache.h"

extern "C" {
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
#include <libavutil/pixdesc.h>
}

#include <algorithm>
#include <array>
#include <atomic>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace dvs::media::internal {
namespace {

constexpr std::int64_t kExactFullDecodeTailFrames = 16;

// How far an exact seek may retreat in display ordinals when the first decode after a backward
// seek overshoots the target PTS. Open-GOP captures (GameDVR hardware encoders) place the
// pre-keyframe B-frames of one GOP *after* the next GOP's keyframe in decode order, so the MP4
// DTS-based seek lands on that later keyframe and its first output already passes the target.
// The back-off doubles (1, 2, 4, ... ordinals) and stays bounded; the exact PTS equality check
// remains the only acceptance condition, so this can never substitute a neighbouring frame.
constexpr std::size_t kMaximumSeekOrdinalBackOff = 16U;

struct InterruptState final {
    const std::atomic<bool>* requested = nullptr;
    const std::atomic<bool>* externalRequested = nullptr;
};

struct TimelineIndexCancellationState final {
    const std::atomic<bool>* request = nullptr;
    const std::atomic<bool>* interrupted = nullptr;
    const std::atomic<bool>* external = nullptr;
};

[[nodiscard]] int interruptCallback(void* opaque) noexcept {
    const auto* const state = static_cast<const InterruptState*>(opaque);
    if (state == nullptr) {
        return 0;
    }
    const bool requested =
        state->requested != nullptr && state->requested->load(std::memory_order_acquire);
    const bool externallyRequested = state->externalRequested != nullptr &&
                                     state->externalRequested->load(std::memory_order_acquire);
    return requested || externallyRequested ? 1 : 0;
}

[[nodiscard]] bool timelineIndexCancellationRequested(const void* const opaque) noexcept {
    const auto* const state = static_cast<const TimelineIndexCancellationState*>(opaque);
    if (state == nullptr) {
        return false;
    }
    const auto requested = [](const std::atomic<bool>* const flag) {
        return flag != nullptr && flag->load(std::memory_order_acquire);
    };
    return requested(state->request) || requested(state->interrupted) || requested(state->external);
}

[[nodiscard]] domain::MediaError decodeError(const domain::MediaErrorCode code,
                                             const domain::SourceId sourceId,
                                             std::string technicalDetail,
                                             const bool recoverable = false) {
    return domain::makeMediaError(code,
                                  domain::MediaOperation::kMediaDecode,
                                  sourceId,
                                  recoverable,
                                  std::move(technicalDetail));
}

[[nodiscard]] std::string ffmpegError(const int errorCode) {
    char buffer[AV_ERROR_MAX_STRING_SIZE]{};
    if (av_strerror(errorCode, buffer, sizeof(buffer)) < 0) {
        return "FFmpeg returned error " + std::to_string(errorCode) + ".";
    }
    return std::string{buffer};
}

[[nodiscard]] bool isSupportedDecodedFormat(const AVFrame& frame) noexcept {
    const auto pixelFormat = static_cast<AVPixelFormat>(frame.format);
    const AVPixFmtDescriptor* const descriptor = av_pix_fmt_desc_get(pixelFormat);
    if (descriptor == nullptr) {
        return false;
    }
    const int bitDepth = descriptor->comp[0].depth;
    const bool rgb = (descriptor->flags & AV_PIX_FMT_FLAG_RGB) != 0;
    if ((rgb &&
         (descriptor->nb_components < 3 || descriptor->nb_components > 4 || bitDepth != 8)) ||
        (!rgb && (descriptor->nb_components < 3 || descriptor->nb_components > 4 ||
                  descriptor->log2_chroma_w < 0 || descriptor->log2_chroma_w > 1 ||
                  descriptor->log2_chroma_h < 0 || descriptor->log2_chroma_h > 1 ||
                  (bitDepth != 8 && bitDepth != 10)))) {
        return false;
    }
    for (int component = 1; component < descriptor->nb_components; ++component) {
        if (descriptor->comp[component].depth != bitDepth) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] int swsColorSpace(const domain::ColorMetadata& metadata) noexcept {
    return metadata.matrix == domain::ColorMatrix::kBt709 ? SWS_CS_ITU709 : SWS_CS_ITU601;
}

[[nodiscard]] bool supportsD3d11Va(const AVCodec* const decoder) noexcept {
    for (int index = 0;; ++index) {
        const AVCodecHWConfig* const configuration = avcodec_get_hw_config(decoder, index);
        if (configuration == nullptr) {
            return false;
        }
        if (configuration->device_type == AV_HWDEVICE_TYPE_D3D11VA &&
            (configuration->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) != 0) {
            return true;
        }
    }
}

} // namespace

class SoftwareDecoder::Impl final {
public:
    Impl(const domain::SourceId sourceIdValue,
         domain::MediaDescriptor descriptorValue,
         platform::FrameBudget& frameBudget,
         const std::atomic<bool>* const externalInterrupt,
         std::shared_ptr<platform::GraphicsDeviceBroker> deviceBrokerValue,
         const std::uint32_t softwareThreadCountValue,
         const std::int64_t maximumSequentialStrideValue,
         const std::size_t cachedDecoderSurfaces)
        : sourceId(sourceIdValue), descriptor(std::move(descriptorValue)), frameBudget(frameBudget),
          deviceBroker(std::move(deviceBrokerValue)),
          factory(frameBudget,
                  application::FramePresentation{
                      .rotationDegrees = descriptor.rotationDegrees,
                      .sampleAspectNumerator = descriptor.sampleAspectRatio.numerator,
                      .sampleAspectDenominator = descriptor.sampleAspectRatio.denominator,
                  }),
          interruptState{.requested = &interrupted, .externalRequested = externalInterrupt},
          bufferPool(3U), softwareThreadCount(softwareThreadCountValue),
          maximumSequentialStride(maximumSequentialStrideValue),
          extraHardwareFrames(
              static_cast<int>((std::max)(cachedDecoderSurfaces, kMinimumDecoderSurfaceHistory) +
                               kFrameSetCacheEntries)) {}

    // NOLINTBEGIN(bugprone-exception-escape)
    // FFmpeg get_format callback: cannot throw across the C boundary by contract.
    [[nodiscard]] static AVPixelFormat
    selectHardwareFormat(AVCodecContext* const context,
                         const AVPixelFormat* const formats) noexcept {
        // NOLINTEND(bugprone-exception-escape)
        auto* const self = static_cast<Impl*>(context->opaque);
        if (self != nullptr && self->hardwareRequested) {
            for (const AVPixelFormat* format = formats; *format != AV_PIX_FMT_NONE; ++format) {
                if (*format == AV_PIX_FMT_D3D11) {
                    self->backend = DecoderBackend::D3d11Va;
                    return *format;
                }
            }
            self->backend = DecoderBackend::Software;
            self->fallbackReason =
                "The decoder did not offer a D3D11VA output format for this stream.";
        }
        return avcodec_default_get_format(context, formats);
    }

    [[nodiscard]] domain::Result<DecodedFrame> normalizeFrame(const AVFrame& decoded,
                                                              std::int64_t timestamp);

    void resetForReuse() noexcept {
        // The same cleanup the exact path performs after av_seek_frame: drop buffered packets and
        // frames and forget the sequential cursor, so the next request starts from a known state.
        if (codec != nullptr) {
            avcodec_flush_buffers(codec.get());
        }
        if (packet != nullptr) {
            av_packet_unref(packet.get());
        }
        if (frame != nullptr) {
            av_frame_unref(frame.get());
        }
        packetPending = false;
        inputEnded = false;
        flushSubmitted = false;
        lastReturnedFrame.reset();
        sequentialReady = false;
    }

    domain::SourceId sourceId;
    domain::MediaDescriptor descriptor;
    platform::FrameBudget& frameBudget;
    std::shared_ptr<platform::GraphicsDeviceBroker> deviceBroker;
    platform::FrameResourceFactory factory;
    std::atomic<bool> interrupted = false;
    InterruptState interruptState;
    AvFormatContextPtr format;
    AvCodecContextPtr codec;
    AvPacketPtr packet;
    AvFramePtr frame;
    AvBufferRefPtr hardwareDevice;
    std::optional<platform::GraphicsDeviceLease> hardwareLease;
    // A temporary software fallback while the broker has no device can try hardware again
    // after adoption. A software-only decoder never records a device attempt.
    std::optional<domain::DeviceGeneration> hardwareAttemptGeneration;
    SwsContextPtr sws;
    platform::Nv12BufferPool bufferPool;
    int streamIndex = -1;
    AVRational timeBase{};
    std::shared_ptr<const std::vector<std::int64_t>> presentationTimestamps;
    std::optional<domain::FrameId> lastReturnedFrame;
    std::uint64_t exactSeekCount = 0;
    bool packetPending = false;
    bool inputEnded = false;
    bool flushSubmitted = false;
    bool sequentialReady = false;
    bool lastDecodeInterrupted = false;
    bool opened = false;
    bool hardwareRequested = false;
    media::DecoderBackend backend = media::DecoderBackend::Software;
    std::string fallbackReason;
    std::uint32_t softwareThreadCount = 0U;
    // Forward-walk bound for decodeSequential; see kDefaultMaximumSequentialStrideFrames.
    std::int64_t maximumSequentialStride = kDefaultMaximumSequentialStrideFrames;
    int extraHardwareFrames;
    // Colorspace configuration last applied to the sws context. sws_setColorspaceDetails is
    // re-run only when the source format/range change or sws_getCachedContext hands back a
    // fresh context; per-frame calls with identical inputs are pure repetition on the
    // software-fallback decode path.
    SwsContext* swsColorspaceOwner = nullptr;
    int swsColorspaceFormat = -1;
    int swsColorspaceSourceRange = -1;
    int swsColorspaceDestinationRange = -1;
};

SoftwareDecoder::SoftwareDecoder(const domain::SourceId sourceId,
                                 domain::MediaDescriptor descriptor,
                                 platform::FrameBudget& frameBudget,
                                 const std::atomic<bool>* const externalInterrupt,
                                 std::shared_ptr<platform::GraphicsDeviceBroker> deviceBroker,
                                 const std::uint32_t softwareThreadCount,
                                 const std::int64_t maximumSequentialStride,
                                 const std::size_t cachedDecoderSurfaces)
    : impl_(std::make_unique<Impl>(sourceId,
                                   std::move(descriptor),
                                   frameBudget,
                                   externalInterrupt,
                                   std::move(deviceBroker),
                                   softwareThreadCount,
                                   maximumSequentialStride,
                                   cachedDecoderSurfaces)) {}

SoftwareDecoder::~SoftwareDecoder() = default;

domain::Status SoftwareDecoder::open(const std::atomic<bool>& cancellationRequested) {
    return openInternal(cancellationRequested, true);
}

domain::Status
SoftwareDecoder::openWithVerifiedIdentity(const std::atomic<bool>& cancellationRequested) {
    return openInternal(cancellationRequested, false);
}

domain::Status SoftwareDecoder::openInternal(const std::atomic<bool>& cancellationRequested,
                                             const bool verifySourceIdentity) {
    close();
    impl_->interrupted.store(cancellationRequested.load(std::memory_order_acquire),
                             std::memory_order_release);
    if (cancellationRequested.load(std::memory_order_acquire)) {
        impl_->lastDecodeInterrupted = true;
        return domain::Status::failure(decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                                   impl_->sourceId,
                                                   "Source decoder open was canceled.",
                                                   true));
    }
    if (!impl_->descriptor.sourceIdentity.has_value() ||
        !impl_->descriptor.sourceIdentity->isComplete()) {
        return domain::Status::failure(decodeError(
            domain::MediaErrorCode::kInvalidMediaDescriptor,
            impl_->sourceId,
            "A direct decoder requires a complete source identity captured by media probing."));
    }

    const domain::SourceId sourceId = impl_->sourceId;
    if (verifySourceIdentity) {
        auto identity =
            platform::SourceIdentityService::verify(impl_->descriptor.normalizedPath,
                                                    *impl_->descriptor.sourceIdentity,
                                                    sourceId,
                                                    domain::MediaOperation::kMediaDecode);
        if (!identity) {
            return identity;
        }
    }

    const auto normalizedPath =
        platform::WindowsPaths::absolutePath(impl_->descriptor.normalizedPath);
    if (!normalizedPath) {
        return domain::Status::failure(decodeError(domain::MediaErrorCode::kMediaOpenFailed,
                                                   sourceId,
                                                   "Could not normalize the source path: " +
                                                       normalizedPath.error().technicalDetail));
    }
    const std::u8string pathUtf8 = normalizedPath.value().u8string();
    const std::string inputUrl{reinterpret_cast<const char*>(pathUtf8.data()), pathUtf8.size()};

    AVFormatContext* rawFormat = avformat_alloc_context();
    if (rawFormat == nullptr) {
        return domain::Status::failure(decodeError(domain::MediaErrorCode::kMediaOpenFailed,
                                                   sourceId,
                                                   "FFmpeg could not allocate a format context."));
    }
    rawFormat->interrupt_callback.callback = interruptCallback;
    rawFormat->interrupt_callback.opaque = &impl_->interruptState;

    const int openResult = avformat_open_input(&rawFormat, inputUrl.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        if (rawFormat != nullptr) {
            avformat_close_input(&rawFormat);
        }
        return domain::Status::failure(
            decodeError(domain::MediaErrorCode::kMediaOpenFailed,
                        sourceId,
                        "FFmpeg could not open the source: " + ffmpegError(openResult),
                        true));
    }
    AvFormatContextPtr openedFormat{rawFormat};

    const int streamInfoResult = avformat_find_stream_info(openedFormat.get(), nullptr);
    if (streamInfoResult < 0) {
        return domain::Status::failure(decodeError(
            domain::MediaErrorCode::kMediaDecodeFailed,
            sourceId,
            "FFmpeg could not read source stream information: " + ffmpegError(streamInfoResult),
            true));
    }

    const int selectedStream =
        av_find_best_stream(openedFormat.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (selectedStream < 0 ||
        static_cast<unsigned int>(selectedStream) >= openedFormat->nb_streams) {
        return domain::Status::failure(decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                                   sourceId,
                                                   "The source has no readable video stream.",
                                                   true));
    }
    const AVStream* const stream = openedFormat->streams[selectedStream];
    if (stream == nullptr || stream->codecpar == nullptr || stream->codecpar->width <= 0 ||
        stream->codecpar->height <= 0) {
        return domain::Status::failure(decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                                   sourceId,
                                                   "The selected video stream is incomplete."));
    }
    if (static_cast<std::uint32_t>(stream->codecpar->width) != impl_->descriptor.extent.width ||
        static_cast<std::uint32_t>(stream->codecpar->height) != impl_->descriptor.extent.height) {
        return domain::Status::failure(
            decodeError(domain::MediaErrorCode::kSourceFingerprintMismatch,
                        sourceId,
                        "The source geometry changed after media probing.",
                        true));
    }

    const AVCodec* const decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (decoder == nullptr) {
        return domain::Status::failure(
            decodeError(domain::MediaErrorCode::kUnsupportedCodec,
                        sourceId,
                        "FFmpeg has no decoder for the probed source codec.",
                        true));
    }
    const auto allocateCodec = [decoder, stream]() {
        AvCodecContextPtr result{avcodec_alloc_context3(decoder)};
        if (result != nullptr &&
            avcodec_parameters_to_context(result.get(), stream->codecpar) < 0) {
            result.reset();
        }
        return result;
    };
    AvCodecContextPtr openedCodec = allocateCodec();
    if (openedCodec == nullptr) {
        return domain::Status::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "FFmpeg could not allocate or configure a codec context."));
    }
    impl_->backend = DecoderBackend::Software;
    impl_->fallbackReason.clear();
    impl_->hardwareRequested = false;
    impl_->hardwareDevice.reset();
    impl_->hardwareLease.reset();
    if (impl_->softwareThreadCount > 0U) {
        openedCodec->thread_count = static_cast<int>(impl_->softwareThreadCount);
    }

    if (!impl_->deviceBroker) {
        impl_->fallbackReason = "No shared Qt D3D11 device was configured.";
    } else if (!supportsD3d11Va(decoder)) {
        impl_->fallbackReason = "The FFmpeg decoder does not expose D3D11VA for this codec.";
    } else {
        impl_->hardwareAttemptGeneration = impl_->deviceBroker->currentGeneration();
        platform::GraphicsDeviceLeaseResult leaseResult = impl_->deviceBroker->tryLease();
        if (leaseResult.status == platform::GraphicsDeviceLeaseStatus::Available &&
            leaseResult.lease) {
            impl_->hardwareAttemptGeneration = leaseResult.lease->deviceGeneration;
            AvBufferRefPtr hardwareDevice{av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA)};
            if (hardwareDevice != nullptr) {
                auto* const deviceContext =
                    reinterpret_cast<AVHWDeviceContext*>(hardwareDevice->data);
                auto* const d3d11Context =
                    static_cast<AVD3D11VADeviceContext*>(deviceContext->hwctx);
                d3d11Context->device = leaseResult.lease->device.Get();
                d3d11Context->device->AddRef();
                d3d11Context->BindFlags = D3D11_BIND_DECODER | D3D11_BIND_SHADER_RESOURCE;
                const int hardwareInitResult = av_hwdevice_ctx_init(hardwareDevice.get());
                if (hardwareInitResult >= 0) {
                    openedCodec->opaque = impl_.get();
                    openedCodec->get_format = &Impl::selectHardwareFormat;
                    openedCodec->extra_hw_frames = impl_->extraHardwareFrames;
                    openedCodec->hw_device_ctx = av_buffer_ref(hardwareDevice.get());
                    if (openedCodec->hw_device_ctx != nullptr) {
                        impl_->hardwareRequested = true;
                        impl_->hardwareDevice = std::move(hardwareDevice);
                        impl_->hardwareLease = std::move(*leaseResult.lease);
                    } else {
                        impl_->fallbackReason =
                            "FFmpeg could not retain the shared D3D11 device context.";
                    }
                } else {
                    impl_->fallbackReason =
                        "FFmpeg could not initialize the shared D3D11 device: " +
                        ffmpegError(hardwareInitResult);
                }
            } else {
                impl_->fallbackReason = "FFmpeg could not allocate a D3D11VA device context.";
            }
        } else if (leaseResult.status == platform::GraphicsDeviceLeaseStatus::Busy) {
            impl_->fallbackReason = "The shared D3D11 device was busy during decoder open.";
        } else if (leaseResult.status == platform::GraphicsDeviceLeaseStatus::Closed) {
            impl_->fallbackReason = "The shared D3D11 device broker is closed.";
        } else {
            impl_->fallbackReason = "The shared D3D11 device is not available.";
        }
    }

    int codecOpenResult = avcodec_open2(openedCodec.get(), decoder, nullptr);
    if (codecOpenResult < 0 && impl_->hardwareRequested) {
        impl_->fallbackReason = "D3D11VA decoder open failed; software fallback is active: " +
                                ffmpegError(codecOpenResult);
        impl_->hardwareRequested = false;
        impl_->backend = DecoderBackend::Software;
        impl_->hardwareDevice.reset();
        impl_->hardwareLease.reset();
        openedCodec = allocateCodec();
        if (openedCodec == nullptr) {
            return domain::Status::failure(decodeError(
                domain::MediaErrorCode::kMediaDecodeFailed,
                sourceId,
                "FFmpeg could not recreate the software decoder after D3D11VA failed."));
        }
        if (impl_->softwareThreadCount > 0U) {
            openedCodec->thread_count = static_cast<int>(impl_->softwareThreadCount);
        }
        codecOpenResult = avcodec_open2(openedCodec.get(), decoder, nullptr);
    }
    if (codecOpenResult < 0) {
        return domain::Status::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "FFmpeg could not open the source decoder: " + ffmpegError(codecOpenResult),
                        true));
    }
    if (impl_->hardwareRequested) {
        impl_->backend = DecoderBackend::D3d11Va;
    }

    impl_->format = std::move(openedFormat);
    impl_->codec = std::move(openedCodec);
    impl_->streamIndex = selectedStream;
    impl_->timeBase = stream->time_base;
    impl_->opened = true;

    TimelineIndexCancellationState indexCancellation{
        .request = &cancellationRequested,
        .interrupted = &impl_->interrupted,
        .external = impl_->interruptState.externalRequested,
    };
    auto timestamps = buildPresentationTimestampIndex(TimestampIndexRequest{
        .sourcePath = impl_->descriptor.normalizedPath,
        .sourceId = sourceId,
        .operation = domain::MediaOperation::kMediaDecode,
        .expectedFrameCount = impl_->descriptor.frameCount.value,
        .sourceIdentity = impl_->descriptor.sourceIdentity,
        .streamIndex = selectedStream,
        .timeBase =
            TimelineRational{
                .numerator = stream->time_base.num,
                .denominator = stream->time_base.den,
            },
        .cancellation =
            TimelineCancellation{
                .isRequested = timelineIndexCancellationRequested,
                .context = &indexCancellation,
            },
    });
    if (!timestamps) {
        close();
        return domain::Status::failure(timestamps.error());
    }
    impl_->presentationTimestamps = std::move(timestamps).value();
    return domain::Status::success();
}

domain::Result<DecodedFrame> SoftwareDecoder::Impl::normalizeFrame(const AVFrame& decoded,
                                                                   const std::int64_t timestamp) {
    if (decoded.format == AV_PIX_FMT_D3D11) {
        if (!hardwareLease || !deviceBroker ||
            deviceBroker->currentGeneration() != hardwareLease->deviceGeneration) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "The shared D3D11 device generation changed during hardware decode.",
                            true));
        }
        auto* const texture = reinterpret_cast<ID3D11Texture2D*>(decoded.data[0]);
        const std::intptr_t sliceValue = reinterpret_cast<std::intptr_t>(decoded.data[1]);
        if (texture == nullptr || sliceValue < 0 ||
            static_cast<std::uint64_t>(sliceValue) > (std::numeric_limits<std::uint32_t>::max)()) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg returned an invalid D3D11VA texture slice.",
                            true));
        }
        D3D11_TEXTURE2D_DESC textureDescription{};
        texture->GetDesc(&textureDescription);
        std::optional<application::NormalizedFrameFormat> outputFormat;
        if (textureDescription.Format == DXGI_FORMAT_NV12 && descriptor.bitDepth == 8U) {
            outputFormat = application::NormalizedFrameFormat::Nv12_8;
        } else if (textureDescription.Format == DXGI_FORMAT_P010 && descriptor.bitDepth == 10U) {
            outputFormat = application::NormalizedFrameFormat::P010_10;
        }
        if (!outputFormat) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kUnsupportedPixelFormat,
                            sourceId,
                            "D3D11VA returned a texture outside the normalized NV12/P010 contract.",
                            true));
        }

        AVFrame* const clonedFrame = av_frame_clone(&decoded);
        if (clonedFrame == nullptr) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg could not retain the decoded D3D11VA frame.",
                            true));
        }
        std::shared_ptr<const void> lifetimeAnchor{
            clonedFrame,
            [](const void* const opaque) noexcept {
                auto* retained = const_cast<AVFrame*>(static_cast<const AVFrame*>(opaque));
                av_frame_free(&retained);
            },
        };
        Microsoft::WRL::ComPtr<ID3D11Texture2D> retainedTexture = texture;
        auto handle = platform::D3d11DecodedFrameResource::create(
            std::move(retainedTexture),
            static_cast<std::uint32_t>(sliceValue),
            static_cast<std::uint32_t>(decoded.width),
            static_cast<std::uint32_t>(decoded.height),
            hardwareLease->deviceGeneration,
            *outputFormat,
            descriptor.colorMetadata,
            application::FramePresentation{
                .rotationDegrees = descriptor.rotationDegrees,
                .sampleAspectNumerator = descriptor.sampleAspectRatio.numerator,
                .sampleAspectDenominator = descriptor.sampleAspectRatio.denominator,
            },
            std::move(lifetimeAnchor),
            frameBudget);
        if (!handle) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kFrameBudgetExceeded,
                            sourceId,
                            "The shared frame budget could not retain the D3D11VA frame.",
                            true));
        }
        const std::int64_t presentationMicroseconds =
            av_rescale_q(timestamp, timeBase, AVRational{.num = 1, .den = AV_TIME_BASE});
        return domain::Result<DecodedFrame>::success(DecodedFrame{
            .handle = std::move(*handle),
            .presentationTime = domain::MediaTime{presentationMicroseconds},
        });
    }

    if (!isSupportedDecodedFormat(decoded)) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kUnsupportedPixelFormat,
                        sourceId,
                        "The decoder produced a pixel format outside the normalized 8/10-bit "
                        "4:2:0 contract.",
                        true));
    }

    if (decoded.width <= 0 || decoded.height <= 0 ||
        static_cast<std::uint32_t>(decoded.width) != descriptor.extent.width ||
        static_cast<std::uint32_t>(decoded.height) != descriptor.extent.height) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kSourceFingerprintMismatch,
                        sourceId,
                        "Decoded frame geometry changed after media probing.",
                        true));
    }
    const std::uint32_t width = static_cast<std::uint32_t>(decoded.width);
    const std::uint32_t height = static_cast<std::uint32_t>(decoded.height);
    const bool outputP010 = descriptor.bitDepth == 10U;
    const std::uint64_t alignedWidth = (static_cast<std::uint64_t>(width) + 1U) & ~1ULL;
    const std::uint64_t stride64 = alignedWidth * (outputP010 ? 2U : 1U);
    if (width == 0U || height == 0U || stride64 > static_cast<std::uint64_t>(INT_MAX)) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "Decoded frame dimensions cannot form a valid normalized layout."));
    }
    const std::uint32_t stride = static_cast<std::uint32_t>(stride64);
    try {
        std::optional<platform::WritableCpuNv12Frame> writableNv12;
        std::optional<platform::WritableCpuP010Frame> writableP010;
        if (outputP010) {
            writableP010 = factory.acquireWritableCpuP010(
                platform::P010FrameLayout{
                    .width = width,
                    .height = height,
                    .yStride = stride,
                    .uvStride = stride,
                },
                descriptor.colorMetadata,
                bufferPool);
        } else {
            writableNv12 = factory.acquireWritableCpuNv12(
                platform::Nv12FrameLayout{
                    .width = width,
                    .height = height,
                    .yStride = stride,
                    .uvStride = stride,
                },
                descriptor.colorMetadata,
                bufferPool);
        }
        if ((!outputP010 && !writableNv12) || (outputP010 && !writableP010)) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kFrameBudgetExceeded,
                            sourceId,
                            "The shared frame budget could not reserve this normalized frame.",
                            true));
        }

        // Display-space normalization contract: every source (RGB, 4:4:4, 4:2:2 or
        // 4:2:0, 8- or 10-bit) is converted to the NV12/P010 4:2:0 display path with
        // matrix/range-correct swscale. This is an explicit, consistent display
        // conversion; sampled pixel values are display-converted and never original
        // code values for RGB/4:4:4/4:2:2 sources. ComparisonExactness keeps the
        // "display space converted" marking in sync with this path — do not remove
        // that marking if this conversion stays.
        const AVPixelFormat outputFormat = outputP010 ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12;
        SwsContext* const cached = sws_getCachedContext(sws.release(),
                                                        decoded.width,
                                                        decoded.height,
                                                        static_cast<AVPixelFormat>(decoded.format),
                                                        decoded.width,
                                                        decoded.height,
                                                        outputFormat,
                                                        SWS_BILINEAR,
                                                        nullptr,
                                                        nullptr,
                                                        nullptr);
        sws.reset(cached);
        if (sws == nullptr) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg could not create a normalized conversion context."));
        }
        const AVPixFmtDescriptor* const sourcePixelDescriptor =
            av_pix_fmt_desc_get(static_cast<AVPixelFormat>(decoded.format));
        const bool sourceRgb = sourcePixelDescriptor != nullptr &&
                               (sourcePixelDescriptor->flags & AV_PIX_FMT_FLAG_RGB) != 0;
        const int* const coefficients =
            sws_getCoefficients(swsColorSpace(descriptor.colorMetadata));
        const int sourceFullRange = sourceRgb || decoded.color_range == AVCOL_RANGE_JPEG ? 1 : 0;
        const int destinationFullRange =
            descriptor.colorMetadata.range == domain::ColorRange::kFull ? 1 : 0;
        // Apply the colorspace details only when the context was recreated or the
        // source format/range changed; identical inputs are skipped per frame.
        if (cached != swsColorspaceOwner || swsColorspaceFormat != decoded.format ||
            swsColorspaceSourceRange != sourceFullRange ||
            swsColorspaceDestinationRange != destinationFullRange) {
            if (coefficients == nullptr || sws_setColorspaceDetails(sws.get(),
                                                                    coefficients,
                                                                    sourceFullRange,
                                                                    coefficients,
                                                                    destinationFullRange,
                                                                    0,
                                                                    1 << 16,
                                                                    1 << 16) < 0) {
                return domain::Result<DecodedFrame>::failure(
                    decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                sourceId,
                                "FFmpeg could not configure normalized color conversion."));
            }
            swsColorspaceOwner = cached;
            swsColorspaceFormat = decoded.format;
            swsColorspaceSourceRange = sourceFullRange;
            swsColorspaceDestinationRange = destinationFullRange;
        }
        const std::span<std::uint8_t> yPlane =
            outputP010 ? writableP010->yPlane() : writableNv12->yPlane();
        const std::span<std::uint8_t> uvPlane =
            outputP010 ? writableP010->uvPlane() : writableNv12->uvPlane();
        std::array<std::uint8_t*, 4> outputPlanes{
            yPlane.data(),
            uvPlane.data(),
            nullptr,
            nullptr,
        };
        const std::array<int, 4> outputStrides{
            static_cast<int>(stride),
            static_cast<int>(stride),
            0,
            0,
        };
        const int convertedRows = sws_scale(sws.get(),
                                            decoded.data,
                                            decoded.linesize,
                                            0,
                                            decoded.height,
                                            outputPlanes.data(),
                                            outputStrides.data());
        if (convertedRows != decoded.height) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg could not convert the decoded frame to the normalized "
                            "storage format."));
        }
        auto handle =
            outputP010 ? std::move(*writableP010).seal() : std::move(*writableNv12).seal();
        if (!handle) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kFrameBudgetExceeded,
                            sourceId,
                            "The shared frame budget could not seal this normalized frame.",
                            true));
        }
        const std::int64_t presentationMicroseconds =
            av_rescale_q(timestamp, timeBase, AVRational{.num = 1, .den = AV_TIME_BASE});
        return domain::Result<DecodedFrame>::success(DecodedFrame{
            .handle = std::move(*handle),
            .presentationTime = domain::MediaTime{presentationMicroseconds},
        });
    } catch (const std::exception& exception) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "Decoded normalized allocation failed: " + std::string{exception.what()},
                        true));
    }
}

domain::Result<DecodedFrame>
SoftwareDecoder::decodeExact(const domain::FrameId frameId,
                             const std::atomic<bool>& cancellationRequested,
                             std::optional<DecodedFrame>* const predecessor,
                             const ReverseDecodeTrail* const trail) {
    if (predecessor != nullptr) {
        predecessor->reset();
    }
    auto result =
        decodeInternal(frameId, cancellationRequested, false, true, 0U, predecessor, trail);
    if (!result) {
        if (trail != nullptr) {
            trail->discard();
        }
        impl_->sequentialReady = false;
    }
    return result;
}

domain::Result<DecodedFrame>
SoftwareDecoder::decodeSequential(const domain::FrameId frameId,
                                  const std::atomic<bool>& cancellationRequested) {
    // Bounded forward walk: a sequential target may continue from the cursor only while it stays
    // within the configured stride. Further ahead, the decode seeks instead. Without the bound,
    // a request issued while the cursor was parked far behind (seeks and prefetches are served
    // by the dedicated exact decoder, so the main decoder's cursor only follows playback and
    // read-ahead) walked and decoded every intermediate frame — at 1080p60 that is seconds for a
    // post-seek step and stalls the interactive presentation deadline.
    const std::int64_t stride = impl_->lastReturnedFrame.has_value() && frameId.isValid()
                                    ? frameId.value() - impl_->lastReturnedFrame->value()
                                    : 0;
    const bool continueSequentially = impl_->sequentialReady &&
                                      impl_->lastReturnedFrame.has_value() && frameId.isValid() &&
                                      stride > 0 && stride <= impl_->maximumSequentialStride;
    auto result = decodeInternal(frameId, cancellationRequested, continueSequentially, true);
    if (!result) {
        impl_->sequentialReady = false;
    }
    return result;
}

domain::Result<DecodedFrame>
SoftwareDecoder::decodeInternal(const domain::FrameId frameId,
                                const std::atomic<bool>& cancellationRequested,
                                const bool continueSequentially,
                                const bool allowTimelineRecovery,
                                const std::size_t seekOrdinalBackOff,
                                std::optional<DecodedFrame>* const predecessor,
                                const ReverseDecodeTrail* const trail) {
    const domain::SourceId sourceId = impl_->sourceId;
    impl_->interrupted.store(cancellationRequested.load(std::memory_order_acquire),
                             std::memory_order_release);
    impl_->lastDecodeInterrupted = false;
    if (cancellationRequested.load(std::memory_order_acquire)) {
        impl_->lastDecodeInterrupted = true;
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "Frame decoding was canceled.",
                        true));
    }
    if (!impl_->opened || impl_->format == nullptr || impl_->codec == nullptr) {
        return domain::Result<DecodedFrame>::failure(decodeError(
            domain::MediaErrorCode::kMediaDecodeFailed, sourceId, "Frame decoder is not open."));
    }
    if (!frameId.isValid() || frameId.value() >= impl_->descriptor.frameCount.value) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kInvalidFrameId,
                        sourceId,
                        "Requested frame is outside the source timeline."));
    }
    if (impl_->timeBase.num <= 0 || impl_->timeBase.den <= 0) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kInvalidRate,
                        sourceId,
                        "The decoded source has a stream time base outside FFmpeg limits."));
    }
    if (!impl_->presentationTimestamps) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kFrameTimelineInvalid,
                        sourceId,
                        "The decoder was opened without a native presentation timestamp index.",
                        true));
    }
    const std::int64_t targetTimestamp =
        (*impl_->presentationTimestamps)[static_cast<std::size_t>(frameId.value())];
    const std::int64_t previousTimestamp =
        predecessor != nullptr && frameId.value() > 0
            ? (*impl_->presentationTimestamps)[static_cast<std::size_t>(frameId.value() - 1)]
            : AV_NOPTS_VALUE;
    AvFramePtr previousFrame;
    const auto targetPosition = impl_->presentationTimestamps->begin() + frameId.value();
    const auto trailStart =
        trail != nullptr ? impl_->presentationTimestamps->begin() +
                               std::clamp(trail->firstFrame.value(),
                                          (std::max)(std::int64_t{0},
                                                     frameId.value() - kExactFullDecodeTailFrames),
                                          frameId.value())
                         : targetPosition;
    std::optional<platform::FrameBudget::Reservation> targetHeadroom;
    bool collectTrail = trailStart != targetPosition;
    std::optional<std::int64_t> fullDecodeTimestamp;
    if (!continueSequentially) {
        impl_->codec->skip_frame = AVDISCARD_DEFAULT;
        if (frameId.value() > kExactFullDecodeTailFrames) {
            const auto fullDecodeFrame =
                static_cast<std::size_t>(frameId.value() - kExactFullDecodeTailFrames);
            fullDecodeTimestamp = (*impl_->presentationTimestamps)[fullDecodeFrame];
        }
        // An ordinal back-off seeks to an earlier indexed display position so the decode can
        // reach the exact target forward; the identity equality below still rejects anything
        // but the target PTS.
        const auto seekOrdinal = static_cast<std::size_t>(
            frameId.value() - static_cast<std::int64_t>(seekOrdinalBackOff));
        const std::int64_t seekTimestamp = (*impl_->presentationTimestamps)[seekOrdinal];
        const int seekResult = av_seek_frame(
            impl_->format.get(), impl_->streamIndex, seekTimestamp, AVSEEK_FLAG_BACKWARD);
        if (seekResult < 0) {
            if (cancellationRequested.load(std::memory_order_acquire) ||
                impl_->interrupted.load(std::memory_order_acquire)) {
                impl_->lastDecodeInterrupted = true;
                impl_->resetForReuse();
                return domain::Result<DecodedFrame>::failure(
                    decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                sourceId,
                                "Frame decoding was interrupted while seeking.",
                                true));
            }
            return domain::Result<DecodedFrame>::failure(decodeError(
                domain::MediaErrorCode::kMediaDecodeFailed,
                sourceId,
                "FFmpeg could not seek to the target keyframe: " + ffmpegError(seekResult),
                true));
        }
        ++impl_->exactSeekCount;
        application::PlaybackTrace::instance().record(
            application::TraceEventKind::DecoderSeek,
            application::TraceIdentity{
                .request = domain::RequestId{static_cast<std::uint64_t>(impl_->sourceId)}},
            static_cast<std::uint64_t>(frameId.value()));
        impl_->resetForReuse();
    }

    if (impl_->packet == nullptr) {
        impl_->packet.reset(av_packet_alloc());
    }
    if (impl_->frame == nullptr) {
        impl_->frame.reset(av_frame_alloc());
    }
    if (impl_->packet == nullptr || impl_->frame == nullptr) {
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "FFmpeg could not allocate decode buffers."));
    }

    const auto interruptionRequested = [&] {
        const bool external =
            impl_->interruptState.externalRequested != nullptr &&
            impl_->interruptState.externalRequested->load(std::memory_order_acquire);
        return cancellationRequested.load(std::memory_order_acquire) ||
               impl_->interrupted.load(std::memory_order_acquire) || external;
    };
    const auto interruptedResult = [&] {
        impl_->lastDecodeInterrupted = true;
        impl_->resetForReuse();
        return domain::Result<DecodedFrame>::failure(
            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "Frame decoding was interrupted.",
                        true));
    };
    for (;;) {
        if (interruptionRequested()) {
            return interruptedResult();
        }

        const int receiveResult = avcodec_receive_frame(impl_->codec.get(), impl_->frame.get());
        if (receiveResult == 0) {
            const std::int64_t timestamp = impl_->frame->best_effort_timestamp != AV_NOPTS_VALUE
                                               ? impl_->frame->best_effort_timestamp
                                               : impl_->frame->pts;
            if (timestamp == AV_NOPTS_VALUE) {
                return domain::Result<DecodedFrame>::failure(
                    decodeError(domain::MediaErrorCode::kFrameTimelineInvalid,
                                sourceId,
                                "A decoded frame has no presentation timestamp.",
                                true));
            }
            if (timestamp < targetTimestamp) {
                if (collectTrail && timestamp >= *trailStart) {
                    const auto position = std::lower_bound(trailStart, targetPosition, timestamp);
                    if (position != targetPosition && *position == timestamp) {
                        auto candidate = impl_->normalizeFrame(*impl_->frame, timestamp);
                        if (candidate) {
                            // Normalize one frame at a time into the ordinary bounded cache.
                            // Keep one more reservation for the mandatory target across the walk.
                            if (!targetHeadroom) {
                                targetHeadroom = impl_->frameBudget.tryReserve(
                                    candidate.value().handle.accountedBytes());
                            }
                            if (targetHeadroom) {
                                trail->retain(
                                    domain::FrameId{position -
                                                    impl_->presentationTimestamps->begin()},
                                    std::move(candidate).value());
                            } else {
                                collectTrail = false;
                            }
                        } else if (candidate.error().code ==
                                   domain::MediaErrorCode::kFrameBudgetExceeded) {
                            collectTrail = false;
                        }
                    }
                }
                if (timestamp == previousTimestamp) {
                    previousFrame.reset(av_frame_clone(impl_->frame.get()));
                }
                av_frame_unref(impl_->frame.get());
                continue;
            }
            if (timestamp > targetTimestamp) {
                previousFrame.reset();
                targetHeadroom.reset();
                if (trail != nullptr) {
                    trail->discard();
                }
                if (!continueSequentially && allowTimelineRecovery) {
                    // Open-GOP captures can make the DTS-ordered keyframe seek overshoot the
                    // indexed target (the target decodes after that keyframe). Re-seek to an
                    // earlier display ordinal and decode forward to the exact target; when the
                    // back-off is exhausted, fall through to the poisoned-demuxer reopen below
                    // and finally to the strict timeline error.
                    const std::size_t nextBackOff =
                        seekOrdinalBackOff == 0U ? 1U : seekOrdinalBackOff * 2U;
                    if (nextBackOff <= kMaximumSeekOrdinalBackOff &&
                        static_cast<std::int64_t>(nextBackOff) <= frameId.value()) {
                        return decodeInternal(domain::FrameId{frameId.value()},
                                              cancellationRequested,
                                              false,
                                              true,
                                              nextBackOff,
                                              predecessor,
                                              trail);
                    }
                    // An FFmpeg demuxer interrupted by a superseding request can retain a
                    // poisoned read position even after av_seek_frame reports success. Reopening
                    // once restores the source to a deterministic state; a repeated mismatch is
                    // still surfaced as a real timeline error.
                    if (seekOrdinalBackOff == 0U) {
                        const std::uint64_t seekAttempts = impl_->exactSeekCount;
                        const domain::Status reopened = open(cancellationRequested);
                        if (!reopened) {
                            return domain::Result<DecodedFrame>::failure(reopened.error());
                        }
                        impl_->exactSeekCount = seekAttempts;
                        return decodeInternal(
                            frameId, cancellationRequested, false, false, 0U, predecessor, trail);
                    }
                }
                return domain::Result<DecodedFrame>::failure(
                    decodeError(domain::MediaErrorCode::kFrameTimelineInvalid,
                                sourceId,
                                "The indexed timestamp did not identify decoded frame " +
                                    std::to_string(frameId.value()) + " (target " +
                                    std::to_string(targetTimestamp) + ", decoded " +
                                    std::to_string(timestamp) + ").",
                                true));
            }

            targetHeadroom.reset();
            auto result = impl_->normalizeFrame(*impl_->frame, timestamp);
            if (!result && trail != nullptr &&
                result.error().code == domain::MediaErrorCode::kFrameBudgetExceeded) {
                // Other shared-budget consumers may win the reservation as it is handed back.
                trail->discard();
                result = impl_->normalizeFrame(*impl_->frame, timestamp);
            }
            av_frame_unref(impl_->frame.get());
            if (trail != nullptr && interruptionRequested()) {
                return interruptedResult();
            }
            if (result) {
                impl_->lastReturnedFrame = frameId;
                impl_->sequentialReady = true;
                // The requested frame owns its budget first. Missing headroom, a keyframe
                // landing or cancellation only makes the optional reverse step cold.
                if (previousFrame && !interruptionRequested()) {
                    auto previous = impl_->normalizeFrame(*previousFrame, previousTimestamp);
                    if (previous) {
                        *predecessor = std::move(previous).value();
                    }
                }
            }
            return result;
        }

        if (receiveResult != AVERROR(EAGAIN) && receiveResult != AVERROR_EOF) {
            if (interruptionRequested()) {
                impl_->lastDecodeInterrupted = true;
                impl_->resetForReuse();
                return domain::Result<DecodedFrame>::failure(
                    decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                sourceId,
                                "Frame decoding was interrupted while receiving a frame.",
                                true));
            }
            return domain::Result<DecodedFrame>::failure(decodeError(
                domain::MediaErrorCode::kMediaDecodeFailed,
                sourceId,
                "FFmpeg could not receive a decoded frame: " + ffmpegError(receiveResult),
                true));
        }
        if (receiveResult == AVERROR_EOF) {
            break;
        }

        if (!impl_->packetPending && !impl_->inputEnded) {
            for (;;) {
                const int readResult = av_read_frame(impl_->format.get(), impl_->packet.get());
                if (readResult == AVERROR_EOF) {
                    impl_->inputEnded = true;
                    break;
                }
                if (readResult < 0) {
                    // D05: demux interrupt during av_read_frame surfaces as a negative code
                    // that is not EOF. Classify an active cancellation as interruption rather
                    // than media corruption so the provider does not reopen.
                    if (interruptionRequested()) {
                        impl_->lastDecodeInterrupted = true;
                        impl_->resetForReuse();
                        return domain::Result<DecodedFrame>::failure(
                            decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                                        sourceId,
                                        "Frame decoding was interrupted while reading a packet.",
                                        true));
                    }
                    return domain::Result<DecodedFrame>::failure(decodeError(
                        domain::MediaErrorCode::kMediaDecodeFailed,
                        sourceId,
                        "FFmpeg could not read a source packet: " + ffmpegError(readResult),
                        true));
                }
                if (impl_->packet->stream_index == impl_->streamIndex) {
                    impl_->packetPending = true;
                    break;
                }
                av_packet_unref(impl_->packet.get());
            }
        }

        if (impl_->packetPending) {
            impl_->codec->skip_frame = fullDecodeTimestamp.has_value() &&
                                               impl_->packet->pts != AV_NOPTS_VALUE &&
                                               impl_->packet->pts < *fullDecodeTimestamp
                                           ? AVDISCARD_NONREF
                                           : AVDISCARD_DEFAULT;
            const int sendResult = avcodec_send_packet(impl_->codec.get(), impl_->packet.get());
            if (sendResult == 0) {
                av_packet_unref(impl_->packet.get());
                impl_->packetPending = false;
                continue;
            }
            if (sendResult == AVERROR(EAGAIN)) {
                // Preserve the packet. The next receive attempt drains output before retrying it.
                continue;
            }
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg could not submit a source packet: " + ffmpegError(sendResult),
                            true));
        }

        if (impl_->inputEnded && !impl_->flushSubmitted) {
            const int flushResult = avcodec_send_packet(impl_->codec.get(), nullptr);
            if (flushResult == 0 || flushResult == AVERROR_EOF) {
                impl_->flushSubmitted = true;
                continue;
            }
            if (flushResult == AVERROR(EAGAIN)) {
                continue;
            }
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "FFmpeg could not flush the decoder: " + ffmpegError(flushResult),
                            true));
        }

        if (impl_->inputEnded && impl_->flushSubmitted) {
            return domain::Result<DecodedFrame>::failure(
                decodeError(domain::MediaErrorCode::kMediaDecodeFailed,
                            sourceId,
                            "The decoder requested input after its stream had been fully flushed.",
                            true));
        }
    }

    return domain::Result<DecodedFrame>::failure(
        decodeError(domain::MediaErrorCode::kFrameTimelineInvalid,
                    sourceId,
                    "The decoder reached end of stream before the indexed frame timestamp.",
                    true));
}

std::uint64_t SoftwareDecoder::exactSeekCount() const noexcept {
    return impl_->exactSeekCount;
}

bool SoftwareDecoder::lastDecodeInterrupted() const noexcept {
    return impl_->lastDecodeInterrupted;
}

media::DecoderBackend SoftwareDecoder::backend() const noexcept {
    return impl_->backend;
}

std::string SoftwareDecoder::fallbackReason() const {
    return impl_->fallbackReason;
}

domain::DeviceGeneration SoftwareDecoder::deviceGeneration() const noexcept {
    return impl_->hardwareLease ? impl_->hardwareLease->deviceGeneration
                                : domain::DeviceGeneration{0U};
}

bool SoftwareDecoder::needsDeviceReopen(const domain::DeviceGeneration generation) const noexcept {
    return impl_->hardwareAttemptGeneration && *impl_->hardwareAttemptGeneration != generation;
}

void SoftwareDecoder::requestInterrupt() noexcept {
    // Signal only: this can run on any thread while the decode worker owns every other Impl
    // member. Worker-owned state such as sequentialReady is reset by the worker on its next
    // decode or reopen, never from here.
    impl_->interrupted.store(true, std::memory_order_release);
}

void SoftwareDecoder::close() noexcept {
    impl_->interrupted.store(true, std::memory_order_release);
    impl_->frame.reset();
    impl_->packet.reset();
    impl_->sws.reset();
    impl_->codec.reset();
    impl_->hardwareDevice.reset();
    impl_->hardwareLease.reset();
    impl_->hardwareAttemptGeneration.reset();
    impl_->format.reset();
    impl_->streamIndex = -1;
    impl_->timeBase = AVRational{};
    impl_->presentationTimestamps.reset();
    impl_->lastReturnedFrame.reset();
    impl_->exactSeekCount = 0;
    impl_->packetPending = false;
    impl_->inputEnded = false;
    impl_->flushSubmitted = false;
    impl_->sequentialReady = false;
    impl_->opened = false;
    impl_->hardwareRequested = false;
    impl_->backend = DecoderBackend::Software;
}

} // namespace dvs::media::internal
