#include "dvs/application/PlaybackLatencyReservoir.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

namespace dvs::application {
namespace {

// The truncation contract every latency percentile in the product shares (coordinator
// plan-to-publish, trace evidence hops, source-decode): count and maximum stay exact for every
// sample, and once the reservoir is full the *largest* samples are retained so a truncated
// percentile biases upward (conservative for stall diagnosis) instead of hiding a tail.
TEST(PlaybackLatencyReservoirTests, TruncationKeepsTheLargestSamplesWithExactCountAndMaximum) {
    PlaybackLatencyReservoir reservoir{5U};
    PlaybackLatencyStats stats;

    for (const std::uint64_t sample : {10U, 50U, 20U, 40U, 30U, 60U, 5U}) {
        reservoir.add(sample, stats);
        reservoir.finalizeStats(stats);
    }

    EXPECT_EQ(stats.count, 7U);
    EXPECT_EQ(stats.maxMicroseconds, 60U);
    EXPECT_EQ(stats.truncatedSampleCount, 2U);
    EXPECT_EQ(reservoir.size(), 5U);
    // Retained set is the five largest samples {20, 30, 40, 50, 60}: the 10 and the 5 were
    // evicted/dropped, not the newest arrivals.
    EXPECT_EQ(stats.p50Microseconds, 40U);
    EXPECT_EQ(stats.p95Microseconds, 60U);
    EXPECT_EQ(stats.p99Microseconds, 60U);
}

TEST(PlaybackLatencyReservoirTests, ZeroCapacityCountsWithoutRetainingSamples) {
    // Guarded behaviour instead of an empty-vector front(): count and maximum remain exact,
    // every sample counts as truncated, and the percentiles stay at the "nothing retained"
    // zero rather than reading undefined memory.
    PlaybackLatencyReservoir reservoir{0U};
    PlaybackLatencyStats stats;

    reservoir.add(7U, stats);
    reservoir.add(9U, stats);
    reservoir.finalizeStats(stats);

    EXPECT_EQ(stats.count, 2U);
    EXPECT_EQ(stats.maxMicroseconds, 9U);
    EXPECT_EQ(stats.truncatedSampleCount, 2U);
    EXPECT_EQ(reservoir.size(), 0U);
    EXPECT_EQ(stats.p50Microseconds, 0U);
    EXPECT_EQ(stats.p95Microseconds, 0U);
    EXPECT_EQ(stats.p99Microseconds, 0U);
}

TEST(PlaybackLatencyReservoirTests, EveryUpdateMatchesTheSortedUpperTail) {
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    std::vector<std::uint64_t> samples{0, 10, 20, 20, 30, 5, 15, 20, 30, 31, maximum, maximum};
    for (std::uint64_t index = 0; index < 240; ++index) {
        samples.push_back((index * 37U) % 113U);
    }
    for (const std::size_t capacity : {1U, 2U, 5U, 32U, 101U}) {
        SCOPED_TRACE(capacity);
        PlaybackLatencyReservoir reservoir{capacity};
        PlaybackLatencyStats stats;
        std::vector<std::uint64_t> history;
        for (const auto sample : samples) {
            history.push_back(sample);
            auto sorted = history;
            std::sort(sorted.begin(), sorted.end());
            const std::size_t kept = std::min(capacity, sorted.size());
            const std::size_t omitted = sorted.size() - kept;
            const auto percentile = [&](const std::size_t percent) {
                return sorted[omitted + (kept * percent + 99U) / 100U - 1U];
            };

            reservoir.add(sample, stats);
            reservoir.finalizeStats(stats);
            SCOPED_TRACE(history.size());
            EXPECT_EQ(reservoir.size(), kept);
            EXPECT_EQ(stats.count, history.size());
            EXPECT_EQ(stats.truncatedSampleCount, omitted);
            EXPECT_EQ(stats.maxMicroseconds, sorted.back());
            EXPECT_EQ(stats.p50Microseconds, percentile(50U));
            EXPECT_EQ(stats.p95Microseconds, percentile(95U));
            EXPECT_EQ(stats.p99Microseconds, percentile(99U));
        }
    }
}

} // namespace
} // namespace dvs::application
