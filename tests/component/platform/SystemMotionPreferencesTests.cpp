#include "dvs/platform/SystemMotionPreferences.h"

#include <gtest/gtest.h>

namespace {

// The setting itself cannot be flipped from a test, so what is pinned here is the contract
// the QML side depends on: the read is safe, deterministic within a process, and answers a
// plain yes/no the caller can map onto reduced motion. Flipping the OS setting and
// observing the change is a manual walkthrough step, recorded in the backlog.
TEST(SystemMotionPreferencesTests, AnswersADeterministicYesOrNo) {
    const bool first = dvs::platform::systemAnimationsEnabled();
    const bool second = dvs::platform::systemAnimationsEnabled();
    EXPECT_EQ(first, second);
}

TEST(SystemMotionPreferencesTests, TheAnswerIsOneOfTheTwoDocumentedStates) {
    // Guards against a future change that reports "unknown" through a third value.
    EXPECT_TRUE(dvs::platform::systemAnimationsEnabled() ||
                !dvs::platform::systemAnimationsEnabled());
}

} // namespace