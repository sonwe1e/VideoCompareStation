#include "CommandHistory.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <random>
#include <set>
#include <tuple>

namespace dvs::application {
namespace {

CommandContext
identity(const std::uint64_t id, const std::uint64_t epoch = 1, const std::uint64_t session = 1) {
    return {domain::SessionId{session}, domain::SessionEpoch{epoch}, domain::CommandId{id}};
}

TEST(CommandHistoryTests, ContinuousIdsUseOneRecordAndRetainOldDuplicates) {
    CommandHistory history;
    for (std::uint64_t id = 1; id <= 100'000; ++id) {
        ASSERT_TRUE(history.claim(identity(id)));
    }
    EXPECT_EQ(history.recordCount(), 1U);
    EXPECT_FALSE(history.claim(identity(1)));
    EXPECT_FALSE(history.claim(identity(50'000)));
    EXPECT_FALSE(history.claim(identity(100'000)));
    EXPECT_TRUE(history.claim(identity(1, 2)));
    EXPECT_TRUE(history.claim(identity(1, 1, 2)));
    EXPECT_FALSE(history.claim(identity(1)));
    EXPECT_EQ(history.recordCount(), 3U);
}

TEST(CommandHistoryTests, EveryBoundaryPermutationCoalescesWithoutWrapping) {
    constexpr auto last = (std::numeric_limits<std::uint64_t>::max)();
    std::array<std::uint64_t, 6> ids{0, 1, 2, last - 2, last - 1, last};
    do {
        CommandHistory history;
        for (const auto id : ids) {
            ASSERT_TRUE(history.claim(identity(id)));
            ASSERT_FALSE(history.claim(identity(id)));
        }
        ASSERT_EQ(history.recordCount(), 2U);
        for (const auto id : ids) {
            ASSERT_FALSE(history.claim(identity(id)));
        }
    } while (std::next_permutation(ids.begin(), ids.end()));
}

TEST(CommandHistoryTests, InterleavedSessionsAndGapsMatchExactSet) {
    CommandHistory history;
    std::set<std::tuple<std::uint64_t, std::uint64_t, std::uint64_t>> seen;
    std::mt19937_64 random{0xD05U};
    for (int step = 0; step < 20'000; ++step) {
        const auto session = random() % 3;
        const auto epoch = random() % 5;
        const auto id = random() % 512;
        const bool first = seen.emplace(session, epoch, id).second;
        ASSERT_EQ(history.claim(identity(id, epoch, session)), first) << step;
    }
}

} // namespace
} // namespace dvs::application
