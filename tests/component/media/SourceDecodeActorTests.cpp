#include "dvs/media/MediaProbe.h"
#include "dvs/platform/FrameBudget.h"

#include "SoftwareDecoderHardwareTests.h"
#include "SourceDecodeActor.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <gtest/gtest.h>
#include <memory>
#include <thread>
#include <vector>

namespace dvs::media::internal {
namespace {

using namespace std::chrono_literals;

template <typename Predicate>
[[nodiscard]] bool waitUntil(Predicate&& predicate, const std::chrono::milliseconds timeout = 5s) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!predicate() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    return predicate();
}

[[nodiscard]] std::filesystem::path fixture(const char* const name) {
    return std::filesystem::path{DVS_MEDIA_FIXTURE_DIR} / name;
}

[[nodiscard]] domain::MediaDescriptor descriptor(const char* const name) {
    const auto probed = MediaProbe::inspect(fixture(name), 0U);
    EXPECT_TRUE(probed);
    return probed.value();
}

TEST(SourceDecodeActorTests, ReusesOneWorkerAcrossRapidExactSeeks) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h265_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
    };
    ASSERT_TRUE(actor.open(canceled));
    const std::thread::id worker = actor.workerThreadId();
    ASSERT_NE(worker, std::thread::id{});

    constexpr std::array<std::int64_t, 12U> kSeekOrder{
        0,
        11,
        1,
        10,
        2,
        9,
        3,
        8,
        4,
        7,
        5,
        6,
    };
    for (const std::int64_t frame : kSeekOrder) {
        SourceDecodeSubmission submitted = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Exact,
            .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
                &canceled, [](const std::atomic<bool>*) noexcept {}),
        });
        ASSERT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        ASSERT_TRUE(submitted.completion.valid());
        const domain::Result<DecodedFrame> decoded = submitted.completion.get();
        ASSERT_TRUE(decoded) << decoded.error().technicalDetail;
        EXPECT_EQ(actor.workerThreadId(), worker);
        EXPECT_EQ(actor.lastDecodeThreadId(), worker);
    }
    EXPECT_EQ(actor.completedDecodeCount(), kSeekOrder.size());
}

TEST(SourceDecodeActorTests, ExactWorkDisplacesQueuedPrefetchWithoutCreatingWorkers) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
    };
    ASSERT_TRUE(actor.open(canceled));
    const std::thread::id worker = actor.workerThreadId();

    std::vector<std::future<domain::Result<DecodedFrame>>> prefetch;
    for (std::int64_t frame = 1; frame < 12; ++frame) {
        SourceDecodeSubmission submitted = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Prefetch,
            .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
                &canceled, [](const std::atomic<bool>*) noexcept {}),
        });
        ASSERT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        prefetch.push_back(std::move(submitted.completion));
    }

    SourceDecodeSubmission exact = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(exact.status, application::PortSubmitResult::Accepted);
    const domain::Result<DecodedFrame> exactResult = exact.completion.get();
    ASSERT_TRUE(exactResult) << exactResult.error().technicalDetail;

    std::size_t displaced = 0U;
    for (auto& completion : prefetch) {
        if (!completion.get()) {
            ++displaced;
        }
    }
    EXPECT_GT(displaced, 0U);
    EXPECT_EQ(actor.workerThreadId(), worker);
    EXPECT_EQ(actor.lastDecodeThreadId(), worker);
}

TEST(SourceDecodeActorTests, ExactRequestReusesAPrefetchedSourceFrameAcrossRequestIdentity) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    SourceDecodeSubmission prefetch = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Prefetch,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(prefetch.status, application::PortSubmitResult::Accepted);
    domain::Result<DecodedFrame> prefetched = prefetch.completion.get();
    ASSERT_TRUE(prefetched) << prefetched.error().technicalDetail;
    ASSERT_EQ(actor.completedDecodeCount(), 1U);

    SourceDecodeSubmission exact = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(exact.status, application::PortSubmitResult::Accepted);
    domain::Result<DecodedFrame> reused = exact.completion.get();
    ASSERT_TRUE(reused) << reused.error().technicalDetail;

    EXPECT_EQ(actor.completedDecodeCount(), 1U);
    EXPECT_EQ(prefetched.value().handle.resource(), reused.value().handle.resource());
    EXPECT_EQ(prefetched.value().presentationTime, reused.value().presentationTime);
}

TEST(SourceDecodeActorTests, ExactSuccessorPrefetchContinuesOnTheDedicatedDecoder) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    SourceDecodeSubmission exact = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(exact.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(exact.completion.get());
    ASSERT_EQ(actor.backendStatus().exactSeekCount, 1U);

    SourceDecodeSubmission prefetch = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{7},
        .priority = SourceDecodePriority::Prefetch,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(prefetch.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(prefetch.completion.get());

    EXPECT_EQ(actor.completedDecodeCount(), 2U);
    EXPECT_EQ(actor.backendStatus().exactSeekCount, 1U);
}

TEST(SourceDecodeActorTests, ReopensTheDedicatedDecoderAfterAnInterruptedRequest) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    interrupted.store(true, std::memory_order_release);
    SourceDecodeSubmission interruptedDecode = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(interruptedDecode.status, application::PortSubmitResult::Accepted);
    ASSERT_FALSE(interruptedDecode.completion.get());

    interrupted.store(false, std::memory_order_release);
    SourceDecodeSubmission recovered = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(recovered.status, application::PortSubmitResult::Accepted);
    const auto decoded = recovered.completion.get();
    ASSERT_TRUE(decoded) << decoded.error().technicalDetail;
    EXPECT_EQ(decoded.value().presentationTime, domain::MediaTime{200000});
}

TEST(SourceDecodeActorTests, SequentialRequestReusesAPrefetchedSourceFrameWithoutDecodingAgain) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    SourceDecodeSubmission prefetch = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Prefetch,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(prefetch.status, application::PortSubmitResult::Accepted);
    domain::Result<DecodedFrame> prefetched = prefetch.completion.get();
    ASSERT_TRUE(prefetched) << prefetched.error().technicalDetail;
    ASSERT_EQ(actor.completedDecodeCount(), 1U);

    SourceDecodeSubmission sequential = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Sequential,
        .continueSequentially = true,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(sequential.status, application::PortSubmitResult::Accepted);
    domain::Result<DecodedFrame> reused = sequential.completion.get();
    ASSERT_TRUE(reused) << reused.error().technicalDetail;

    EXPECT_EQ(actor.completedDecodeCount(), 1U);
    EXPECT_EQ(prefetched.value().handle.resource(), reused.value().handle.resource());
    EXPECT_EQ(prefetched.value().presentationTime, reused.value().presentationTime);
}

TEST(SourceDecodeActorTests, SequentialReadAheadFillsOnlyTheSourceFrameCache) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    SourceDecodeSubmission first = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Sequential,
        .readAheadCount = 3U,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(first.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(first.completion.get());
    ASSERT_TRUE(waitUntil([&actor] { return actor.completedDecodeCount() == 4U; }));

    SourceDecodeSubmission cached = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Sequential,
        .continueSequentially = true,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(cached.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(cached.completion.get());
    EXPECT_EQ(actor.completedDecodeCount(), 4U);
    EXPECT_EQ(actor.backendStatus().cacheHitCount, 1U);
}

TEST(SourceDecodeActorTests, AColdForwardTargetCanBeRevisitedWithoutCachingTheWholeWalk) {
    platform::FrameBudget budget{4U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{0U,
                            descriptor("h264_a_320x180_30fps_12.mp4"),
                            budget,
                            &interrupted,
                            false,
                            2U * 1024U * 1024U};
    ASSERT_TRUE(actor.open(*canceled));
    const auto forward = [&](const std::int64_t frame, const bool continued) {
        return actor.submit(SourceDecodeRequest{.frameId = domain::FrameId{frame},
                                                .priority = SourceDecodePriority::Sequential,
                                                .continueSequentially = continued,
                                                .cancellationRequested = canceled});
    };
    const auto first = forward(6, false).completion.get();
    ASSERT_TRUE(first);
    ASSERT_TRUE(forward(7, true).completion.get());
    const auto replay = forward(6, false).completion.get();
    ASSERT_TRUE(replay);
    EXPECT_EQ(replay.value().presentationTime, domain::MediaTime{200000});
    EXPECT_EQ(replay.value().handle.resource(), first.value().handle.resource());
    const auto status = actor.backendStatus();
    EXPECT_EQ(status.completedDecodeCount, 2U);
    EXPECT_EQ(status.exactSeekCount, 1U);
    EXPECT_EQ(status.cacheEntryCount, 1U);
}

TEST(SourceDecodeActorTests, NarrowReadAheadKeepsTheRestartFrameAndFillsAContinuingWindow) {
    constexpr std::size_t kFrameBytes = 320U * 180U * 3U / 2U;
    for (const std::size_t capacity : {2U, 3U}) {
        SCOPED_TRACE(capacity);
        platform::FrameBudget budget{4U * 1024U * 1024U};
        std::atomic<bool> interrupted = false;
        auto canceled = std::make_shared<std::atomic<bool>>(false);
        SourceDecodeActor actor{0U,
                                descriptor("h264_a_320x180_30fps_12.mp4"),
                                budget,
                                &interrupted,
                                false,
                                capacity * kFrameBytes};
        ASSERT_TRUE(actor.open(*canceled));
        const auto forward = [&](const std::int64_t frame, const bool continued) {
            return actor.submit(SourceDecodeRequest{.frameId = domain::FrameId{frame},
                                                    .priority = SourceDecodePriority::Sequential,
                                                    .continueSequentially = continued,
                                                    .readAheadCount = 3U,
                                                    .cancellationRequested = canceled});
        };
        // Prefetch uses the same actor after read-ahead without interrupting the fill.
        const auto probeCache = [&](const std::int64_t frame) {
            return actor.submit(SourceDecodeRequest{.frameId = domain::FrameId{frame},
                                                    .priority = SourceDecodePriority::Prefetch,
                                                    .cancellationRequested = canceled});
        };
        const auto first = forward(6, false).completion.get();
        ASSERT_TRUE(first);
        for (int revisit = 0; revisit < 2; ++revisit) {
            ASSERT_TRUE(probeCache(7).completion.get());
            EXPECT_EQ(actor.completedDecodeCount(), capacity);
            const auto replay = forward(6, false).completion.get();
            ASSERT_TRUE(replay);
            EXPECT_EQ(replay.value().handle.resource(), first.value().handle.resource());
        }
        ASSERT_TRUE(probeCache(7).completion.get());
        const auto before = actor.backendStatus();
        ASSERT_TRUE(forward(0, true).completion.get());
        ASSERT_TRUE(probeCache(static_cast<std::int64_t>(capacity)).completion.get());
        EXPECT_EQ(actor.completedDecodeCount(), before.completedDecodeCount + 1U + capacity);
        // The farthest successor was already retained, rather than decoded by the probe.
        EXPECT_EQ(actor.backendStatus().cacheHitCount, before.cacheHitCount + 1U);
    }
}

TEST_F(SoftwareDecoderHardwareTests, RestartedForwardReadAheadRespectsTheDecoderSurfaceDepth) {
    for (const std::size_t surfaceLimit : {0U, 4U}) {
        SCOPED_TRACE(surfaceLimit);
        platform::FrameBudget budget{4U * 1024U * 1024U};
        std::atomic<bool> interrupted = false;
        auto canceled = std::make_shared<std::atomic<bool>>(false);
        SourceDecodeActor actor{0U,
                                descriptor("h264_160x96_60fps_12.mp4"),
                                budget,
                                &interrupted,
                                false,
                                2U * 1024U * 1024U,
                                broker,
                                surfaceLimit};
        ASSERT_TRUE(actor.open(*canceled));
        const SourceDecodeRequest restart{.frameId = domain::FrameId{6},
                                          .priority = SourceDecodePriority::Sequential,
                                          .readAheadCount = 4U,
                                          .cancellationRequested = canceled};
        const auto first = actor.submit(restart).completion.get();
        ASSERT_TRUE(first);
        ASSERT_EQ(actor.backendStatus().backend, DecoderBackend::D3d11Va);
        // A canceled low-priority job completes after the speculative fill, without touching
        // the cache or interrupting that fill.
        const SourceDecodeRequest barrier{.frameId = domain::FrameId{7},
                                          .priority = SourceDecodePriority::Prefetch,
                                          .cancellationRequested =
                                              std::make_shared<std::atomic<bool>>(true)};
        ASSERT_FALSE(actor.submit(barrier).completion.get());
        EXPECT_EQ(actor.completedDecodeCount(), surfaceLimit == 0U ? 1U : surfaceLimit);
        const auto replay = actor.submit(restart).completion.get();
        ASSERT_TRUE(replay);
        EXPECT_EQ(replay.value().presentationTime, first.value().presentationTime);
        if (surfaceLimit != 0U) {
            EXPECT_EQ(replay.value().handle.resource(), first.value().handle.resource());
        } else {
            EXPECT_EQ(actor.backendStatus().cacheEntryCount, 0U);
            const auto reverse =
                actor
                    .submit(SourceDecodeRequest{.frameId = domain::FrameId{5},
                                                .priority = SourceDecodePriority::Reverse,
                                                .retainSeekPredecessor = true,
                                                .reverseWindowFrames = 4U,
                                                .cancellationRequested = canceled})
                    .completion.get();
            ASSERT_TRUE(reverse);
            EXPECT_EQ(reverse.value().presentationTime, domain::MediaTime{83333});
            ASSERT_FALSE(actor.submit(barrier).completion.get());
            EXPECT_EQ(actor.backendStatus().cacheEntryCount, 0U);
            EXPECT_EQ(actor.backendStatus().reverseExactFallbackCount, 1U);
        }
    }
}

TEST(SourceDecodeActorTests, SequentialReadAheadSkipsAndClearsAOneFrameCache) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        100U * 1024U,
    };
    ASSERT_TRUE(actor.open(canceled));

    SourceDecodeSubmission first = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(first.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(first.completion.get());

    SourceDecodeSubmission sequential = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Sequential,
        .continueSequentially = true,
        .readAheadCount = 3U,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(sequential.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(sequential.completion.get());
    ASSERT_EQ(actor.completedDecodeCount(), 2U);

    SourceDecodeSubmission exactAgain = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(exactAgain.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(exactAgain.completion.get());
    EXPECT_EQ(actor.completedDecodeCount(), 3U);
    EXPECT_EQ(actor.backendStatus().cacheHitCount, 0U);
}

// Regression for the read-ahead cancellation lifetime defect: the request's cancellation flag
// is destroyed together with the submitter's only owner before read-ahead starts. The actor
// must hold its own shared copy so speculative decoding stays well-defined; it also must
// remain cancelable through that copy.
TEST(SourceDecodeActorTests, ReadAheadSurvivesRequestCancellationFlagRelease) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    SourceDecodeSubmission first;
    {
        const std::shared_ptr<const std::atomic<bool>> requestFlag = canceled;
        first = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{0},
            .priority = SourceDecodePriority::Sequential,
            .readAheadCount = 3U,
            .cancellationRequested = requestFlag,
        });
        ASSERT_EQ(first.status, application::PortSubmitResult::Accepted);
    }
    // The requester's scope ended; the submitted request now shares the only owners besides the
    // actor. Wait for the completion plus the three read-ahead decodes before dropping the last
    // named owner, so the cache path (already exercised) and the fresh-decode path both released
    // the submitter's callback lifetime first.
    ASSERT_TRUE(first.completion.get());
    ASSERT_TRUE(waitUntil([&actor] { return actor.completedDecodeCount() == 4U; }));

    // Submit one more sequential request and release the operation flag while its read-ahead is
    // potentially still pending; the actor's copy of the flag must stay valid and remain
    // writable by the provider side.
    SourceDecodeSubmission second;
    {
        const std::shared_ptr<const std::atomic<bool>> requestFlag = canceled;
        second = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{4},
            .priority = SourceDecodePriority::Sequential,
            .continueSequentially = true,
            .readAheadCount = 3U,
            .cancellationRequested = requestFlag,
        });
        ASSERT_EQ(second.status, application::PortSubmitResult::Accepted);
    }
    ASSERT_TRUE(second.completion.get());
    // The supplier cancels the superseded operation after admission, through its own owner of
    // the same shared flag; read-ahead must observe it and stop without touching freed state.
    canceled->store(true, std::memory_order_release);
    ASSERT_TRUE(waitUntil([&] { return actor.completedDecodeCount() >= 5U; }));

    // The interrupted decoder requires an explicit reopen before the next exact request.
    canceled->store(false, std::memory_order_release);
    SourceDecodeSubmission afterCancel = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{8},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(afterCancel.status, application::PortSubmitResult::Accepted);
    const domain::Result<DecodedFrame> recovered = afterCancel.completion.get();
    ASSERT_TRUE(recovered) << recovered.error().technicalDetail;
    EXPECT_EQ(recovered.value().presentationTime, domain::MediaTime{266667});
}

// Regression for the requestInterrupt data race: an external thread signals the decoder while
// the worker is decoding, and the worker then continues sequentially from its own state. The
// signal must not write worker-owned members; the sequential path still works from the
// worker's own sequentialReady bookkeeping after the interrupted decoders reopen.
TEST(SourceDecodeActorTests, ExternalInterruptSignalRacesSequentialDecodeSafely) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        2U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    // Hold the worker under continuous interrupt signaling from an unrelated thread while it
    // decodes; requestInterrupt must stay a signal and never write worker-owned state.
    std::atomic<bool> stopSignaling{false};
    std::atomic<bool> signalerStarted{false};
    std::thread signaler{[&actor, &stopSignaling, &signalerStarted] {
        signalerStarted.store(true, std::memory_order_release);
        while (!stopSignaling.load(std::memory_order_acquire)) {
            actor.requestInterrupt();
        }
    }};
    ASSERT_TRUE(
        waitUntil([&signalerStarted] { return signalerStarted.load(std::memory_order_acquire); }));
    for (int round = 0; round < 8; ++round) {
        SourceDecodeSubmission racing = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{1},
            .priority = SourceDecodePriority::Exact,
            .cancellationRequested = canceled,
        });
        ASSERT_EQ(racing.status, application::PortSubmitResult::Accepted);
        static_cast<void>(racing.completion.get());
    }
    stopSignaling.store(true, std::memory_order_release);
    signaler.join();

    // The actor's decoders reopen after interruption; the sequential path must still decode
    // correctly from worker-owned state written only by the worker.
    SourceDecodeSubmission recovered = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(recovered.status, application::PortSubmitResult::Accepted);
    const auto first = recovered.completion.get();
    ASSERT_TRUE(first) << first.error().technicalDetail;

    SourceDecodeSubmission next = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Sequential,
        .continueSequentially = true,
        .readAheadCount = 2U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(next.status, application::PortSubmitResult::Accepted);
    const auto sequential = next.completion.get();
    ASSERT_TRUE(sequential) << sequential.error().technicalDetail;
    EXPECT_EQ(sequential.value().presentationTime, domain::MediaTime{33333});
    ASSERT_TRUE(waitUntil([&actor] { return actor.completedDecodeCount() >= 3U; }));
}

// ADR-003 Reverse GOP Window: held-backward warm-up must be one seed-seek + sequential walk,
// not one Exact seek per reverse target. Subsequent reverse steps inside the window hit cache.
TEST(SourceDecodeActorTests, ReverseGopWindowBuildsCacheWithOneSeedSeek) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        4U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    SourceDecodeSubmission reverse = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{8},
        .priority = SourceDecodePriority::Reverse,
        .reverseWindowFrames = 6U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(reverse.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(reverse.completion.get());
    // Primary reverse target 8: one Exact. Window seed at frame 2: one more Exact, then
    // sequential walk fills 3..7 without additional seeks.
    ASSERT_TRUE(
        waitUntil([&actor] { return actor.backendStatus().reverseWindowBuildCount >= 1U; }));
    const media::DecoderBackendStatus afterBuild = actor.backendStatus();
    EXPECT_EQ(afterBuild.reverseWindowBuildCount, 1U);
    EXPECT_GE(afterBuild.reverseWindowBuiltFrameCount, 2U);
    EXPECT_LE(afterBuild.exactSeekCount, 3U);

    // Reverse targets inside the window must be pure cache hits (no new exact seeks).
    for (std::int64_t frame = 7; frame >= 2; --frame) {
        SourceDecodeSubmission step = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Reverse,
            .reverseWindowFrames = 6U,
            .cancellationRequested = canceled,
        });
        ASSERT_EQ(step.status, application::PortSubmitResult::Accepted);
        const auto decoded = step.completion.get();
        ASSERT_TRUE(decoded) << decoded.error().technicalDetail;
    }
    const media::DecoderBackendStatus afterWalk = actor.backendStatus();
    EXPECT_EQ(afterWalk.exactSeekCount, afterBuild.exactSeekCount);
    EXPECT_GE(afterWalk.reverseWindowHitCount, 1U);
    EXPECT_EQ(afterWalk.reverseExactFallbackCount, 0U);
}

// D04: window exhaustion past the built window falls through to a new seed (Exact fallback path
// is only for hard failures; exhaustion rebuilds). Direction switch must not require a reopen.
TEST(SourceDecodeActorTests, ReverseGopWindowExhaustionRebuildsAndDirectionSwitchStaysWarm) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        4U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    SourceDecodeSubmission first = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{10},
        .priority = SourceDecodePriority::Reverse,
        .reverseWindowFrames = 4U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(first.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(first.completion.get());
    ASSERT_TRUE(
        waitUntil([&actor] { return actor.backendStatus().reverseWindowBuildCount >= 1U; }));
    const auto afterFirst = actor.backendStatus();
    EXPECT_GE(afterFirst.reverseWindowBuiltFrameCount, 1U);

    // Exhaustion: reverse target below the window start must rebuild rather than hard-fail.
    SourceDecodeSubmission exhausted = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{1},
        .priority = SourceDecodePriority::Reverse,
        .reverseWindowFrames = 4U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(exhausted.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(exhausted.completion.get());
    ASSERT_TRUE(waitUntil([&actor, &afterFirst] {
        return actor.backendStatus().reverseWindowBuildCount > afterFirst.reverseWindowBuildCount ||
               actor.backendStatus().reverseExactFallbackCount >
                   afterFirst.reverseExactFallbackCount ||
               actor.backendStatus().reverseWindowHitCount > afterFirst.reverseWindowHitCount;
    }));
    EXPECT_EQ(actor.backendStatus().reverseExactFallbackCount,
              afterFirst.reverseExactFallbackCount);

    // Direction switch to forward sequential must succeed without forcing a decoder reopen storm.
    SourceDecodeSubmission forward = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{2},
        .priority = SourceDecodePriority::Sequential,
        .continueSequentially = true,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(forward.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(forward.completion.get());
}

// Held-backward hardware/size gate: when the source cache cannot retain a multi-frame window,
// the actor falls back to per-step Exact instead of blocking on a speculative build.
TEST(SourceDecodeActorTests, ReverseGopWindowFallsBackWhenCacheCannotHoldAWindow) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    // 320x180 NV12 is ~86 KiB/frame; 100 KiB cache cannot hold two frames.
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        100U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    SourceDecodeSubmission reverse = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{6},
        .priority = SourceDecodePriority::Reverse,
        .reverseWindowFrames = 8U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(reverse.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(reverse.completion.get());
    ASSERT_TRUE(
        waitUntil([&actor] { return actor.backendStatus().reverseExactFallbackCount >= 1U; }));
    EXPECT_EQ(actor.backendStatus().reverseWindowBuildCount, 0U);

    // Exact fallback still produces the next reverse frame.
    SourceDecodeSubmission next = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{5},
        .priority = SourceDecodePriority::Reverse,
        .reverseWindowFrames = 8U,
        .cancellationRequested = canceled,
    });
    ASSERT_EQ(next.status, application::PortSubmitResult::Accepted);
    ASSERT_TRUE(next.completion.get());
}

// Window exhaustion at the left edge rebuilds with another single seed-seek rather than
// abandoning reverse to a generation storm.
TEST(SourceDecodeActorTests, ReverseGopWindowRebuildsAfterLeftEdgeExhaustion) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    SourceDecodeActor actor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        4U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    auto reverse = [&](const std::int64_t frame) {
        SourceDecodeSubmission submitted = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Reverse,
            .reverseWindowFrames = 3U,
            .cancellationRequested = canceled,
        });
        ASSERT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        ASSERT_TRUE(submitted.completion.get());
    };

    reverse(5);
    ASSERT_TRUE(
        waitUntil([&actor] { return actor.backendStatus().reverseWindowBuildCount >= 1U; }));
    const std::uint64_t seeksAfterFirstWindow = actor.backendStatus().exactSeekCount;

    // Consume the first window (4, 3, 2) from cache.
    reverse(4);
    reverse(3);
    reverse(2);
    EXPECT_EQ(actor.backendStatus().exactSeekCount, seeksAfterFirstWindow);

    // Frame 1 is below the first window: one new Exact primary + one new window seed.
    reverse(1);
    ASSERT_TRUE(
        waitUntil([&actor] { return actor.backendStatus().reverseWindowBuildCount >= 2U; }));
    const media::DecoderBackendStatus afterSecond = actor.backendStatus();
    EXPECT_GE(afterSecond.exactSeekCount, seeksAfterFirstWindow);
    // Second window should not cost one seek per remaining frame.
    EXPECT_LE(afterSecond.exactSeekCount, seeksAfterFirstWindow + 3U);
}

// E05: the actor reports what its source cache actually holds — real entry/byte occupancy and
// eviction pressure next to the hit count — so "48-frame window" style capacity claims stay
// separable from measured behavior.
TEST(SourceDecodeActorTests, BackendStatusReportsSourceCacheOccupancyAndEvictions) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{0U, descriptor("h264_a_320x180_30fps_12.mp4"), budget, &interrupted};
    ASSERT_TRUE(actor.open(canceled));

    // Probe the real frame size first, then size the cache to three frames.
    SourceDecodeSubmission probe = actor.submit(SourceDecodeRequest{
        .frameId = domain::FrameId{0},
        .priority = SourceDecodePriority::Exact,
        .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
            &canceled, [](const std::atomic<bool>*) noexcept {}),
    });
    ASSERT_EQ(probe.status, application::PortSubmitResult::Accepted);
    const domain::Result<DecodedFrame> probed = probe.completion.get();
    ASSERT_TRUE(probed) << probed.error().technicalDetail;
    const std::size_t frameBytes = probed.value().handle.accountedBytes();
    ASSERT_GT(frameBytes, 0U);

    SourceDecodeActor smallCacheActor{
        0U,
        descriptor("h264_a_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        frameBytes * 3U,
    };
    ASSERT_TRUE(smallCacheActor.open(canceled));
    const auto decodeExact = [&](const std::int64_t frame) {
        SourceDecodeSubmission submitted = smallCacheActor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Exact,
            .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
                &canceled, [](const std::atomic<bool>*) noexcept {}),
        });
        ASSERT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        const domain::Result<DecodedFrame> decoded = submitted.completion.get();
        ASSERT_TRUE(decoded) << decoded.error().technicalDetail;
    };

    // Five exact decodes through a three-frame cache: two entries must be evicted.
    for (const std::int64_t frame : {0, 1, 2, 3, 4}) {
        decodeExact(frame);
    }
    const media::DecoderBackendStatus afterFill = smallCacheActor.backendStatus();
    EXPECT_EQ(afterFill.cacheEntryCount, 3U);
    EXPECT_EQ(afterFill.cacheRetainedBytes, frameBytes * 3U);
    EXPECT_EQ(afterFill.cacheEvictCount, 2U);

    // The most recent frame still hits; the evicted oldest one re-decodes.
    decodeExact(4);
    EXPECT_EQ(smallCacheActor.backendStatus().cacheHitCount, 1U);
    EXPECT_EQ(smallCacheActor.backendStatus().cacheEvictCount, 2U);
    decodeExact(0);
    EXPECT_EQ(smallCacheActor.backendStatus().cacheEvictCount, 3U);
    EXPECT_EQ(smallCacheActor.backendStatus().cacheHitCount, 1U);
}

// E03 源解码 P50/P95/P99: the backend status must expose nearest-rank decode-duration
// percentiles over the actor's bounded sample reservoir, ordered p50 <= p95 <= p99 <= max and
// consistent with the completed decode count. A freshly opened actor that has decoded nothing
// reports zeros for all of them: unmeasured, never a fabricated zero-latency reading.
TEST(SourceDecodeActorTests, BackendStatusReportsDecodeLatencyPercentiles) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    std::atomic<bool> canceled = false;
    SourceDecodeActor actor{0U, descriptor("h264_a_320x180_30fps_12.mp4"), budget, &interrupted};
    ASSERT_TRUE(actor.open(canceled));

    const media::DecoderBackendStatus beforeAnyDecode = actor.backendStatus();
    EXPECT_EQ(beforeAnyDecode.completedDecodeCount, 0U);
    EXPECT_EQ(beforeAnyDecode.decodeP50Microseconds, 0U);
    EXPECT_EQ(beforeAnyDecode.decodeP95Microseconds, 0U);
    EXPECT_EQ(beforeAnyDecode.decodeP99Microseconds, 0U);
    EXPECT_EQ(beforeAnyDecode.decodeLatencyTruncatedSamples, 0U);

    const auto decodeExact = [&](const std::int64_t frame) {
        SourceDecodeSubmission submitted = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Exact,
            .cancellationRequested = std::shared_ptr<const std::atomic<bool>>(
                &canceled, [](const std::atomic<bool>*) noexcept {}),
        });
        ASSERT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        const domain::Result<DecodedFrame> decoded = submitted.completion.get();
        ASSERT_TRUE(decoded) << decoded.error().technicalDetail;
    };
    for (const std::int64_t frame : {11, 10, 9, 8, 7, 6, 5}) {
        decodeExact(frame);
    }

    const media::DecoderBackendStatus after = actor.backendStatus();
    ASSERT_EQ(after.completedDecodeCount, 7U);
    // Nearest-rank percentiles of the measured decode durations are monotone with the exact
    // maximum. With 7 samples the 95th and 99th nearest ranks are both the 7th smallest sample,
    // i.e. exactly the maximum - a deterministic identity that fails if the reservoir is not fed
    // or the ranks drift. p50 must also be a real measured sample, never zero.
    EXPECT_LE(after.decodeP50Microseconds, after.decodeP95Microseconds);
    EXPECT_LE(after.decodeP95Microseconds, after.decodeP99Microseconds);
    EXPECT_GT(after.decodeP50Microseconds, 0U);
    EXPECT_GT(after.maximumDecodeMicroseconds, 0U);
    EXPECT_EQ(after.decodeP95Microseconds, after.maximumDecodeMicroseconds);
    EXPECT_EQ(after.decodeP99Microseconds, after.maximumDecodeMicroseconds);
    EXPECT_EQ(after.decodeLatencyTruncatedSamples, 0U);
}

// EX-02: a reverse GOP window seed is speculative work, so the next held-backward step must not
// queue behind it. The successor is submitted from the boundary where a real step arrives - as
// soon as the previous frame is delivered, while its seed is still walking - and the abandoned
// seed has to stay invisible to the caller: the delivered frame keeps its success, and every
// following step still decodes. A seed that turned cancellation into a frame failure, or that
// left the preemption signal set, would fail here.
TEST(SourceDecodeActorTests, ReverseSeedYieldsToTheNextReverseStepWithoutFailingTheFrame) {
    platform::FrameBudget budget{16U * 1024U * 1024U};
    std::atomic<bool> interrupted = false;
    auto canceled = std::make_shared<std::atomic<bool>>(false);
    // 10-bit H.265 is the slowest fixture available, which keeps the seed walk in flight long
    // enough for the successor submission to overlap it.
    SourceDecodeActor actor{
        0U,
        descriptor("h265_10bit_320x180_30fps_12.mp4"),
        budget,
        &interrupted,
        false,
        4U * 1024U * 1024U,
    };
    ASSERT_TRUE(actor.open(*canceled));

    const auto reverse = [&actor, &canceled](const std::int64_t frame) {
        SourceDecodeSubmission submitted = actor.submit(SourceDecodeRequest{
            .frameId = domain::FrameId{frame},
            .priority = SourceDecodePriority::Reverse,
            .reverseWindowFrames = 10U,
            .cancellationRequested = canceled,
        });
        EXPECT_EQ(submitted.status, application::PortSubmitResult::Accepted);
        return submitted.completion.get();
    };

    const domain::Result<DecodedFrame> first = reverse(11);
    ASSERT_TRUE(first) << first.error().technicalDetail;
    const domain::Result<DecodedFrame> second = reverse(10);
    ASSERT_TRUE(second) << second.error().technicalDetail;

    // The whole held-backward burst must keep delivering: a preempted window is not a frame
    // failure, it only means the next step decodes instead of consuming cache.
    for (std::int64_t frame = 9; frame >= 0; --frame) {
        const domain::Result<DecodedFrame> step = reverse(frame);
        ASSERT_TRUE(step) << step.error().technicalDetail;
    }

    const media::DecoderBackendStatus status = actor.backendStatus();
    const std::uint64_t reverseDecisions = status.reverseWindowBuildCount +
                                           status.reverseWindowHitCount +
                                           status.reverseExactFallbackCount;
    EXPECT_GE(reverseDecisions, 1U);
    EXPECT_GT(status.completedDecodeCount, 0U);
}

} // namespace
} // namespace dvs::media::internal
