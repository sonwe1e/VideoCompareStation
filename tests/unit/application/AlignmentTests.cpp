#include "dvs/application/Alignment.h"
#include "dvs/application/FrameMapping.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

namespace dvs::application {
namespace {

[[nodiscard]] FrameLumaSignature syntheticSignature(const std::int64_t frame,
                                                    const std::int64_t contentFrame) {
    std::array<std::uint8_t, kAlignmentSignaturePixels> pixels{};
    for (std::size_t y = 0U; y < kAlignmentSignatureHeight; ++y) {
        for (std::size_t x = 0U; x < kAlignmentSignatureWidth; ++x) {
            const std::int64_t value = (contentFrame * 29) + (static_cast<std::int64_t>(x) * 17) +
                                       (static_cast<std::int64_t>(y) * 31) +
                                       ((contentFrame + static_cast<std::int64_t>(x * y)) % 7) * 19;
            pixels[(y * kAlignmentSignatureWidth) + x] = static_cast<std::uint8_t>(value & 0xFF);
        }
    }
    return makeFrameLumaSignature(domain::FrameId{frame}, pixels);
}

[[nodiscard]] std::vector<FrameLumaSignature> sequence(const std::int64_t count,
                                                       const std::int64_t contentOffset = 0) {
    std::vector<FrameLumaSignature> result;
    result.reserve(static_cast<std::size_t>(count));
    for (std::int64_t frame = 0; frame < count; ++frame) {
        result.push_back(syntheticSignature(frame, frame - contentOffset));
    }
    return result;
}

[[nodiscard]] std::vector<FrameLumaSignature>
sequenceFromContent(const std::vector<std::int64_t>& contentFrames) {
    std::vector<FrameLumaSignature> result;
    result.reserve(contentFrames.size());
    for (std::size_t frame = 0U; frame < contentFrames.size(); ++frame) {
        result.push_back(
            syntheticSignature(static_cast<std::int64_t>(frame), contentFrames[frame]));
    }
    return result;
}

[[nodiscard]] std::vector<FrameLumaSignature>
timedSequenceFromContent(const std::vector<std::int64_t>& contentFrames,
                         const std::int64_t frameDurationMicroseconds) {
    std::vector<FrameLumaSignature> result = sequenceFromContent(contentFrames);
    for (std::size_t frame = 0U; frame < result.size(); ++frame) {
        result[frame].displayTime =
            domain::MediaTime{static_cast<std::int64_t>(frame) * frameDurationMicroseconds};
    }
    return result;
}

} // namespace

TEST(AlignmentTests, MultiScaleSignatureRetainsDetailHiddenByTheCoarseGrid) {
    std::array<std::uint8_t, kAlignmentDetailPixels> hardEdges{};
    std::array<std::uint8_t, kAlignmentDetailPixels> ramps{};
    for (std::size_t y = 0U; y < kAlignmentDetailHeight; ++y) {
        for (std::size_t x = 0U; x < kAlignmentDetailWidth; ++x) {
            hardEdges[(y * kAlignmentDetailWidth) + x] = (x % 4U) < 2U ? 0U : 255U;
            ramps[(y * kAlignmentDetailWidth) + x] = static_cast<std::uint8_t>((x % 4U) * 85U);
        }
    }

    const FrameLumaSignature hard = makeMultiScaleFrameLumaSignature(domain::FrameId{0}, hardEdges);
    const FrameLumaSignature ramp = makeMultiScaleFrameLumaSignature(domain::FrameId{0}, ramps);

    EXPECT_EQ(hard.luma, ramp.luma);
    EXPECT_NE(hard.sobelBlocks, ramp.sobelBlocks);
    EXPECT_NE(hard, ramp);
}

TEST(AlignmentTests, FindsPositiveTargetFrameOffsetWithStrongEvidence) {
    const std::vector<FrameLumaSignature> reference = sequence(24);
    const std::vector<FrameLumaSignature> target = sequence(28, 2);

    const std::optional<GlobalOffsetEstimate> estimate =
        estimateGlobalOffset(1U,
                             reference,
                             target,
                             GlobalOffsetEstimationOptions{
                                 .minimumOffset = -4,
                                 .maximumOffset = 4,
                                 .selectedSampleCount = 12U,
                                 .minimumEvidence = 6U,
                                 .minimumConfidence = 0.10F,
                                 .maximumBestCost = 0.20F,
                             });

    ASSERT_TRUE(estimate.has_value());
    EXPECT_EQ(estimate->sourceId, 1U);
    EXPECT_EQ(estimate->bestOffset, 2);
    EXPECT_FLOAT_EQ(estimate->bestCost, 0.0F);
    EXPECT_GT(estimate->confidence, 0.9F);
    EXPECT_TRUE(estimate->autoApplicable);
}

TEST(AlignmentTests, FindsNegativeTargetFrameOffsetAtSequenceBoundary) {
    const std::vector<FrameLumaSignature> reference = sequence(28);
    const std::vector<FrameLumaSignature> target = sequence(24, -3);

    const std::optional<GlobalOffsetEstimate> estimate =
        estimateGlobalOffset(2U,
                             reference,
                             target,
                             GlobalOffsetEstimationOptions{
                                 .minimumOffset = -5,
                                 .maximumOffset = 5,
                                 .selectedSampleCount = 16U,
                                 .minimumEvidence = 6U,
                             });

    ASSERT_TRUE(estimate.has_value());
    EXPECT_EQ(estimate->bestOffset, -3);
    EXPECT_TRUE(estimate->autoApplicable);
}

TEST(AlignmentTests, KeepsAmbiguousConstantEvidenceAsSuggestionOnly) {
    std::array<std::uint8_t, kAlignmentSignaturePixels> pixels{};
    pixels.fill(96U);
    std::vector<FrameLumaSignature> reference;
    std::vector<FrameLumaSignature> target;
    for (std::int64_t frame = 0; frame < 12; ++frame) {
        reference.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
        target.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
    }

    const std::optional<GlobalOffsetEstimate> estimate =
        estimateGlobalOffset(1U,
                             reference,
                             target,
                             GlobalOffsetEstimationOptions{
                                 .minimumOffset = -2,
                                 .maximumOffset = 2,
                                 .selectedSampleCount = 9U,
                                 .minimumEvidence = 5U,
                             });

    ASSERT_TRUE(estimate.has_value());
    EXPECT_FLOAT_EQ(estimate->bestCost, 0.0F);
    EXPECT_FLOAT_EQ(estimate->runnerUpCost, 0.0F);
    EXPECT_FLOAT_EQ(estimate->confidence, 0.0F);
    EXPECT_FALSE(estimate->autoApplicable);
}

TEST(AlignmentTests, RejectsMalformedOptionsAndInsufficientEvidence) {
    const std::vector<FrameLumaSignature> shortSequence = sequence(2);
    EXPECT_FALSE(estimateGlobalOffset(1U, shortSequence, shortSequence).has_value());

    GlobalOffsetEstimationOptions invalid;
    invalid.minimumOffset = 4;
    invalid.maximumOffset = -4;
    EXPECT_FALSE(estimateGlobalOffset(1U, sequence(12), sequence(12), invalid).has_value());
}

TEST(AlignmentTests, BandedSequenceAlignmentMapsAnExactSequenceWithoutAnomalies) {
    const auto reference = sequence(16);
    const auto target = sequence(16);
    const auto result = alignFrameSequences(1U, reference, target);

    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->entries.size(), reference.size());
    EXPECT_TRUE(result->anomalies.empty());
    EXPECT_FLOAT_EQ(result->meanMatchCost, 0.0F);
    EXPECT_TRUE(result->autoApplicable);
    for (std::size_t index = 0U; index < result->entries.size(); ++index) {
        EXPECT_EQ(result->entries[index].canonicalFrameId,
                  domain::FrameId{static_cast<std::int64_t>(index)});
        EXPECT_EQ(result->entries[index].sourceFrameId,
                  domain::FrameId{static_cast<std::int64_t>(index)});
    }
}

TEST(AlignmentTests, BandedSequenceAlignmentMarksAMissingTargetFrame) {
    const auto reference = sequence(10);
    const auto target = sequenceFromContent({0, 1, 2, 3, 5, 6, 7, 8, 9});
    const auto result = alignFrameSequences(1U, reference, target);

    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->entries.size(), reference.size());
    EXPECT_FALSE(result->entries[4U].sourceFrameId.has_value());
    EXPECT_EQ(result->entries[4U].matchKind, FrameMatchKind::Missing);
    ASSERT_EQ(result->anomalies.size(), 1U);
    EXPECT_EQ(result->anomalies.front().kind, SequenceAlignmentAnomalyKind::TargetFrameMissing);
    EXPECT_EQ(result->anomalies.front().canonicalFrameId, domain::FrameId{4});
}

TEST(AlignmentTests, BandedSequenceAlignmentDistinguishesDuplicateAndExtraTargetFrames) {
    const auto reference = sequence(10);
    const auto duplicate = sequenceFromContent({0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9});
    const auto duplicateResult = alignFrameSequences(1U, reference, duplicate);
    ASSERT_TRUE(duplicateResult.has_value());
    ASSERT_EQ(duplicateResult->anomalies.size(), 1U);
    EXPECT_EQ(duplicateResult->anomalies.front().kind,
              SequenceAlignmentAnomalyKind::TargetFrameDuplicate);
    ASSERT_TRUE(duplicateResult->anomalies.front().sourceFrameId.has_value());
    EXPECT_TRUE(duplicateResult->anomalies.front().sourceFrameId == domain::FrameId{4} ||
                duplicateResult->anomalies.front().sourceFrameId == domain::FrameId{5});

    const auto extra = sequenceFromContent({0, 1, 2, 3, 77, 4, 5, 6, 7, 8, 9});
    const auto extraResult = alignFrameSequences(1U, reference, extra);
    ASSERT_TRUE(extraResult.has_value());
    ASSERT_EQ(extraResult->anomalies.size(), 1U);
    EXPECT_EQ(extraResult->anomalies.front().kind, SequenceAlignmentAnomalyKind::TargetFrameExtra);
    EXPECT_EQ(extraResult->anomalies.front().sourceFrameId, domain::FrameId{4});
}

TEST(AlignmentTests, BandedSequenceAlignmentKeepsConstantEvidenceSuggestionOnly) {
    std::array<std::uint8_t, kAlignmentSignaturePixels> pixels{};
    pixels.fill(96U);
    std::vector<FrameLumaSignature> reference;
    std::vector<FrameLumaSignature> target;
    for (std::int64_t frame = 0; frame < 12; ++frame) {
        reference.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
        target.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
    }

    const auto result = alignFrameSequences(1U, reference, target);
    ASSERT_TRUE(result.has_value());
    EXPECT_FLOAT_EQ(result->confidence, 0.0F);
    EXPECT_FALSE(result->autoApplicable);
}

TEST(AlignmentTests, TimeGuidedBandAlignsThirtyToSixtyFpsWithANarrowBand) {
    std::vector<std::int64_t> referenceContent;
    std::vector<std::int64_t> targetContent;
    for (std::int64_t frame = 0; frame < 10; ++frame) {
        referenceContent.push_back(frame);
        targetContent.push_back(frame);
        targetContent.push_back(frame);
    }
    const auto reference = timedSequenceFromContent(referenceContent, 33'334);
    const auto target = timedSequenceFromContent(targetContent, 16'667);

    const auto result = alignFrameSequences(1U,
                                            reference,
                                            target,
                                            SequenceAlignmentOptions{
                                                .bandWidth = 1U,
                                            });

    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->entries.size(), reference.size());
    for (std::size_t frame = 0U; frame < result->entries.size(); ++frame) {
        ASSERT_TRUE(result->entries[frame].sourceFrameId.has_value());
        const std::int64_t mapped = result->entries[frame].sourceFrameId->value();
        EXPECT_GE(mapped, static_cast<std::int64_t>(frame * 2U));
        EXPECT_LE(mapped, static_cast<std::int64_t>((frame * 2U) + 1U));
    }
}

TEST(AlignmentTests, AnchorsAreMandatoryDpCellsInsteadOfPostProcessingOverrides) {
    std::array<std::uint8_t, kAlignmentSignaturePixels> pixels{};
    pixels.fill(96U);
    std::vector<FrameLumaSignature> reference;
    std::vector<FrameLumaSignature> target;
    for (std::int64_t frame = 0; frame < 12; ++frame) {
        reference.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
        target.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
    }
    const std::array anchors{
        ManualAlignmentAnchor{
            .canonicalFrameId = domain::FrameId{2},
            .sourceFrameId = domain::FrameId{4},
        },
        ManualAlignmentAnchor{
            .canonicalFrameId = domain::FrameId{7},
            .sourceFrameId = domain::FrameId{9},
        },
    };

    const auto result = alignFrameSequences(1U,
                                            reference,
                                            target,
                                            SequenceAlignmentOptions{
                                                .bandWidth = 4U,
                                            },
                                            anchors);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->entries[2U].sourceFrameId, domain::FrameId{4});
    EXPECT_EQ(result->entries[7U].sourceFrameId, domain::FrameId{9});
    for (std::size_t frame = 1U; frame < result->entries.size(); ++frame) {
        if (result->entries[frame - 1U].sourceFrameId.has_value() &&
            result->entries[frame].sourceFrameId.has_value()) {
            EXPECT_LT(*result->entries[frame - 1U].sourceFrameId,
                      *result->entries[frame].sourceFrameId);
        }
    }
}

TEST(AlignmentTests, SegmentConfidenceIsLocalInsteadOfAllOrNothing) {
    std::vector<std::int64_t> content;
    for (std::int64_t frame = 0; frame < 90; ++frame) {
        content.push_back(frame >= 30 && frame < 60 ? 500 : frame);
    }
    const auto reference = sequenceFromContent(content);
    const auto target = sequenceFromContent(content);

    const auto result = alignFrameSequences(1U,
                                            reference,
                                            target,
                                            SequenceAlignmentOptions{
                                                .bandWidth = 4U,
                                                .sceneCutDistance = 1.0F,
                                                .segmentLength = 30U,
                                                .maximumLowConfidenceRun = 4U,
                                            });

    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->segments.size(), 3U);
    EXPECT_EQ(result->segments[0U].state, AlignmentSegmentState::Accepted);
    EXPECT_EQ(result->segments[1U].state, AlignmentSegmentState::ReviewRequired);
    EXPECT_EQ(result->segments[2U].state, AlignmentSegmentState::Accepted);
    EXPECT_TRUE(result->autoApplicable);
}

TEST(AlignmentTests, SceneCutCreatesAnExplicitSegmentBoundary) {
    std::array<std::uint8_t, kAlignmentSignaturePixels> dark{};
    std::array<std::uint8_t, kAlignmentSignaturePixels> bright{};
    bright.fill(255U);
    std::vector<FrameLumaSignature> reference;
    std::vector<FrameLumaSignature> target;
    for (std::int64_t frame = 0; frame < 20; ++frame) {
        const auto& pixels = frame < 10 ? dark : bright;
        reference.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
        target.push_back(makeFrameLumaSignature(domain::FrameId{frame}, pixels));
    }

    const auto result = alignFrameSequences(1U,
                                            reference,
                                            target,
                                            SequenceAlignmentOptions{
                                                .sceneCutDistance = 0.20F,
                                                .segmentLength = 100U,
                                                .maximumLowConfidenceRun = 100U,
                                                .minimumSegmentP10Confidence = 0.0F,
                                            });

    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->segments.size(), 2U);
    EXPECT_EQ(result->segments[0U].lastCanonicalFrame, domain::FrameId{9});
    EXPECT_EQ(result->segments[1U].firstCanonicalFrame, domain::FrameId{10});
    EXPECT_TRUE(result->segments[1U].sceneCutProximity);
}

TEST(AlignmentTests, ManualAnchorsInterpolateMonotonicallyAndExtendBoundaryOffsets) {
    const SourceAlignmentAnchors anchors{
        .sourceId = 2U,
        .anchors =
            {
                ManualAlignmentAnchor{
                    .canonicalFrameId = domain::FrameId{2},
                    .sourceFrameId = domain::FrameId{3},
                },
                ManualAlignmentAnchor{
                    .canonicalFrameId = domain::FrameId{6},
                    .sourceFrameId = domain::FrameId{9},
                },
            },
    };
    ASSERT_TRUE(anchors.isValid());

    const auto before = mapFrameWithAnchors(anchors, domain::FrameId{0}, 12);
    ASSERT_TRUE(before.has_value());
    EXPECT_EQ(before->frames, 1);
    EXPECT_EQ(before->matchKind, FrameMatchKind::ManualAnchor);

    const auto between = mapFrameWithAnchors(anchors, domain::FrameId{4}, 12);
    ASSERT_TRUE(between.has_value());
    EXPECT_EQ(between->frames, 2);
    EXPECT_EQ(between->matchKind, FrameMatchKind::ManualAnchor);

    const auto beyond = mapFrameWithAnchors(anchors, domain::FrameId{9}, 12);
    ASSERT_TRUE(beyond.has_value());
    EXPECT_EQ(beyond->matchKind, FrameMatchKind::Missing);
}

TEST(AlignmentTests, ManualAnchorsRejectCrossingAndMalformedInput) {
    const SourceAlignmentAnchors crossing{
        .sourceId = 1U,
        .anchors =
            {
                ManualAlignmentAnchor{
                    .canonicalFrameId = domain::FrameId{2},
                    .sourceFrameId = domain::FrameId{5},
                },
                ManualAlignmentAnchor{
                    .canonicalFrameId = domain::FrameId{6},
                    .sourceFrameId = domain::FrameId{4},
                },
            },
    };
    EXPECT_FALSE(crossing.isValid());
    EXPECT_FALSE(mapFrameWithAnchors(crossing, domain::FrameId{3}, 12).has_value());
}

TEST(AlignmentTests, EverySmallSegmentPartitionMatchesTheLinearResolutionRule) {
    using domain::FrameId;
    const std::optional<domain::CanonicalTimeline> empty;
    const std::array fallback{SourceFrameOffset{1U, -2}, SourceFrameOffset{2U, 3}};
    SequenceAlignmentResult map{.sourceId = 2U};
    const FrameMappingContext context{
        nullptr, empty, fallback, AlignmentMode::FrameIndex, {&map, 1U}, {}, {}};
    // Each new frame starts one of three segment states or extends its predecessor.
    // Include the legacy empty segmentation, implicit missing entries and both ends.
    const std::array states{AlignmentSegmentState::Accepted,
                            AlignmentSegmentState::Rejected,
                            AlignmentSegmentState::ReviewRequired};
    for (std::int64_t i = 0; i < 5; ++i) {
        map.entries.push_back({FrameId{i},
                               i == 2 ? std::nullopt : std::optional{FrameId{i + 1}},
                               FrameMatchKind::AutoAligned,
                               0.75F});
    }
    for (int code = -1; code < 3 * 256; ++code) {
        SCOPED_TRACE(code);
        map.segments.clear();
        int digits = code;
        for (std::int64_t i = 0; code >= 0 && i < 5; ++i) {
            const int choices = i == 0 ? 3 : 4;
            const auto choice = static_cast<std::size_t>(digits % choices);
            digits /= choices;
            if (choice == states.size()) {
                map.segments.back().lastCanonicalFrame = FrameId{i};
            } else {
                map.segments.push_back({FrameId{i}, FrameId{i}, states[choice]});
            }
        }
        for (std::int64_t i = -1; i <= 5; ++i) {
            const FrameId frame{i};
            auto expected = fallback;
            const bool blocked = std::ranges::any_of(map.segments, [frame](const auto& segment) {
                return segment.firstCanonicalFrame <= frame &&
                       frame <= segment.lastCanonicalFrame &&
                       segment.state != AlignmentSegmentState::Accepted;
            });
            if (!blocked && i >= 0 && i < 5) {
                expected[1] = {2U,
                               i == 2 ? 0 : 1,
                               i == 2 ? FrameMatchKind::Missing : FrameMatchKind::AutoAligned,
                               0.75F};
            }
            EXPECT_TRUE(std::ranges::equal(resolveSourceFrameMappings(context, frame), expected))
                << i;
        }
    }
}

TEST(AlignmentTests, EveryIncreasingAnchorPairIsHonoredAndAnomaliesStayLocal) {
    const auto reference = sequence(6);
    const auto target = sequence(7, 1);
    SequenceAlignmentOptions options;
    options.segmentLength = 2U;
    options.maximumLowConfidenceRun = 2U;
    for (std::int64_t a = 0; a < 6; ++a) {
        for (auto b = a + 1; b < 6; ++b) {
            for (std::int64_t x = 0; x < 7; ++x) {
                for (auto y = x + 1; y < 7; ++y) {
                    const std::array anchors{
                        ManualAlignmentAnchor{domain::FrameId{a}, domain::FrameId{x}},
                        ManualAlignmentAnchor{domain::FrameId{b}, domain::FrameId{y}}};
                    const auto result =
                        alignFrameSequences(1U, reference, target, options, anchors);
                    ASSERT_TRUE(result) << a << ',' << b << " -> " << x << ',' << y;
                    for (const auto& anchor : anchors) {
                        EXPECT_EQ(result->entries
                                      .at(static_cast<std::size_t>(anchor.canonicalFrameId.value()))
                                      .sourceFrameId,
                                  anchor.sourceFrameId);
                    }
                    for (const auto& segment : result->segments) {
                        const auto count =
                            std::ranges::count_if(result->anomalies, [&](const auto& anomaly) {
                                return segment.firstCanonicalFrame <= anomaly.canonicalFrameId &&
                                       anomaly.canonicalFrameId <= segment.lastCanonicalFrame;
                            });
                        const auto length = segment.lastCanonicalFrame.value() -
                                            segment.firstCanonicalFrame.value() + 1;
                        EXPECT_FLOAT_EQ(segment.anomalyDensity,
                                        static_cast<float>(count) / static_cast<float>(length));
                    }
                }
            }
        }
    }
}

TEST(AlignmentTests, EstimatedEndAndAnchorRoundingStayDefinedNearInt64Max) {
    using domain::FrameId;
    using domain::MediaTime;
    constexpr auto max = std::numeric_limits<std::int64_t>::max();
    for (const auto last : {max / 2, max / 2 + 1, max - 1, max}) {
        const auto timeline = domain::FrameTimeline::create({MediaTime{0}, MediaTime{last}});
        ASSERT_TRUE(timeline);
        for (const auto time : {std::numeric_limits<std::int64_t>::min(), last - 1, last, max}) {
            EXPECT_EQ(canonicalTimeBeyondSourceTimeline(timeline.value(), MediaTime{time}),
                      time >= 0 && time / 2 >= last);
        }
    }
    const SourceAlignmentAnchors anchors{
        1U, {{FrameId{0}, FrameId{0}}, {FrameId{max - 1}, FrameId{1}}}};
    for (const auto frame : {max / 2 - 1, max / 2, max - 2}) {
        const auto mapped = mapFrameWithAnchors(anchors, FrameId{frame}, 2);
        ASSERT_TRUE(mapped);
        EXPECT_EQ(mapped->matchKind, FrameMatchKind::ManualAnchor);
        EXPECT_EQ(frame + mapped->frames, frame >= max / 2 ? 1 : 0);
    }
}

} // namespace dvs::application
