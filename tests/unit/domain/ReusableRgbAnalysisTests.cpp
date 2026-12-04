#include "dvs/domain/PixelDifference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <random>
#include <vector>

namespace dvs::domain {
namespace {

using Pixel = std::array<std::uint8_t, 4>;

std::optional<RgbAbsoluteAnalysis> analyzePixel(const Pixel& a, const Pixel& b) {
    return computeRgbAbsoluteAnalysis({a.data(), 1, 1, 4}, {b.data(), 1, 1, 4});
}

TEST(ReusableRgbAnalysisTests, ValidatesBothViewsAndMatchingGeometry) {
    const std::array<std::uint8_t, 16> pixels{};
    const Rgba8View ok{pixels.data(), 2, 2, 8};
    EXPECT_TRUE(computeRgbAbsoluteAnalysis(ok, ok).has_value());
    for (const auto bad : {Rgba8View{},
                           Rgba8View{pixels.data(), 2, 0, 8},
                           Rgba8View{pixels.data(), 0, 2, 8},
                           Rgba8View{pixels.data(), 2, 2, 7},
                           Rgba8View{pixels.data(), 1, 2, 8},
                           Rgba8View{pixels.data(), 2, 1, 8}}) {
        EXPECT_FALSE(computeRgbAbsoluteAnalysis(ok, bad).has_value());
        EXPECT_FALSE(computeRgbAbsoluteAnalysis(bad, ok).has_value());
    }
}

TEST(ReusableRgbAnalysisTests, IgnoresAlphaAndIndependentRowPadding) {
    const std::array<std::uint8_t, 14> a{1, 2, 3, 4, 90, 90, 90, 1, 2, 3, 4, 90, 90, 90};
    const std::array<std::uint8_t, 12> b{1, 2, 3, 255, 80, 80, 1, 2, 3, 255, 80, 80};
    const auto result = computeRgbAbsoluteAnalysis({a.data(), 1, 2, 7}, {b.data(), 1, 2, 6});
    ASSERT_TRUE(result.has_value());
    for (const auto policy :
         {MismatchPolicy::LumaOnly, MismatchPolicy::AnyChannel, MismatchPolicy::AllChannels}) {
        const auto metrics = result->metricsAt(0, policy);
        EXPECT_EQ(metrics.mismatchPixels, 0U);
        EXPECT_DOUBLE_EQ(metrics.mae, 0.0);
        EXPECT_DOUBLE_EQ(metrics.psnrDb, kInfinitePsnrDb);
    }
}

TEST(ReusableRgbAnalysisTests, LumaCombinesSignedChannelsBeforeTakingMagnitude) {
    const Pixel a{10, 100, 10, 0};
    const Pixel b{110, 80, 10, 0};
    for (const auto result : {analyzePixel(a, b), analyzePixel(b, a)}) {
        ASSERT_TRUE(result.has_value());
        // abs(100 * .2126 - 20 * .7152) = 6.956.
        EXPECT_EQ(result->metricsAt(6, MismatchPolicy::LumaOnly).mismatchPixels, 1U);
        EXPECT_EQ(result->metricsAt(7, MismatchPolicy::LumaOnly).mismatchPixels, 0U);
    }
}

TEST(ReusableRgbAnalysisTests, FractionalLumaCountsOnlyAtZero) {
    const auto result = analyzePixel({20, 100, 17, 0}, {20, 100, 16, 0});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->metricsAt(0, MismatchPolicy::LumaOnly).mismatchPixels, 1U);
    EXPECT_EQ(result->metricsAt(1, MismatchPolicy::LumaOnly).mismatchPixels, 0U);
}

TEST(ReusableRgbAnalysisTests, IncludesExactThresholdAndUpperEndpoint) {
    const auto result = analyzePixel({0, 0, 0, 255}, {255, 1, 9, 255});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->metricsAt(255, MismatchPolicy::AnyChannel).mismatchPixels, 1U);
    EXPECT_EQ(result->metricsAt(1, MismatchPolicy::AllChannels).mismatchPixels, 1U);
    EXPECT_EQ(result->metricsAt(2, MismatchPolicy::AllChannels).mismatchPixels, 0U);
}

TEST(ReusableRgbAnalysisTests, MatchesScalarAtEveryThresholdOnSeededStridedImages) {
    std::mt19937 random{44089U};
    std::vector<std::uint8_t> a(113U * 9U);
    std::vector<std::uint8_t> b(109U * 9U);
    const auto nextByte = [&random] { return static_cast<std::uint8_t>(random()); };
    std::ranges::generate(a, nextByte);
    std::ranges::generate(b, nextByte);
    const Rgba8View first{a.data(), 27, 9, 113};
    const Rgba8View second{b.data(), 27, 9, 109};
    const auto result = computeRgbAbsoluteAnalysis(first, second);
    ASSERT_TRUE(result.has_value());
    for (const auto policy :
         {MismatchPolicy::LumaOnly, MismatchPolicy::AnyChannel, MismatchPolicy::AllChannels}) {
        for (int i = 0; i <= 255; ++i) {
            const auto threshold = static_cast<std::uint8_t>(i);
            const auto oracle = computeRgbAbsoluteMetrics(first, second, threshold, policy);
            ASSERT_TRUE(oracle.has_value());
            ASSERT_EQ(result->metricsAt(threshold, policy), *oracle)
                << "threshold " << i << ", policy " << static_cast<int>(policy);
        }
    }
}

TEST(ReusableRgbAnalysisTests, QueriesSurviveInputReuseAndRepeatedPredicateChanges) {
    Pixel a{10, 20, 30, 40};
    Pixel b{25, 25, 25, 25};
    const auto result = analyzePixel(a, b);
    ASSERT_TRUE(result.has_value());
    a.fill(0);
    b.fill(0);
    for (const auto threshold : {10U, 255U, 0U, 4U, 10U}) {
        const auto value = static_cast<std::uint8_t>(threshold);
        EXPECT_EQ(result->metricsAt(value).mismatchPixels, threshold <= 15U ? 1U : 0U);
        EXPECT_EQ(result->metricsAt(value, MismatchPolicy::AllChannels).mismatchPixels,
                  threshold <= 5U ? 1U : 0U);
    }
}

TEST(ReusableRgbAnalysisTests, ReportsThresholdIndependentSummaryAndMismatchFraction) {
    const std::array<std::uint8_t, 8> a{};
    const std::array<std::uint8_t, 8> b{3, 6, 0, 0, 0, 0, 0, 0};
    const auto result = computeRgbAbsoluteAnalysis({a.data(), 2, 1, 8}, {b.data(), 2, 1, 8});
    ASSERT_TRUE(result.has_value());
    const auto metrics = result->metricsAt(6);
    EXPECT_EQ(metrics.bitDepth, 8U);
    EXPECT_EQ(metrics.pixelCount, 2U);
    EXPECT_EQ(metrics.channelSamples, 6U);
    EXPECT_EQ(metrics.mismatchPixels, 1U);
    EXPECT_DOUBLE_EQ(metrics.mismatchRatio, 0.5);
    EXPECT_DOUBLE_EQ(metrics.maxAbsError, 6.0);
    EXPECT_DOUBLE_EQ(metrics.mae, 1.5);
    EXPECT_DOUBLE_EQ(metrics.mse, 7.5);
    EXPECT_DOUBLE_EQ(metrics.psnrDb, 10.0 * std::log10(255.0 * 255.0 / 7.5));
}

} // namespace
} // namespace dvs::domain
