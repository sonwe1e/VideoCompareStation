#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace dvs::presentation {

enum class ViewMode : std::uint8_t {
    SideBySide = 0,
    ThreeUp = 1,
    ReferenceFocus = 2,
    Difference = 3,
    AnalysisGrid = 4,
    Wipe = 5,
    Single = 6,
    Fade = 7,
    // V01 "panorama + three same-ROI locals" task preset. The platform renderer keeps the
    // panorama (ThreeUp three-column layout so every source stays presented); the three
    // local windows are additional draws of the same presented frame set layered by the QML
    // viewport, so no extra decode path exists. The surface itself must not enter this mode
    // - ComparisonViewport maps it to ThreeUp and composes the local strip, because
    // D3d11ComparisonRenderer has no panel layout for it.
    RoiTriplet = 8,
    // V03 dual-reference difference layout: pairs GT−CandidateA on the left and GT−CandidateB
    // on the right in two columns, locking gain, threshold, color scale and ROI.
    DualDifference = 9,
};

enum class DifferenceMetric : std::uint8_t {
    RgbAbsolute = 0,
    Luma = 1,
    Chroma = 2,
    Heatmap = 3,
    ExactPlanes = 4,
    SignedSubtract = 5,
    Highlight = 6,
    Crossfade = 7,
};

enum class DifferenceGain : std::uint8_t {
    Gain1x = 0,
    Gain2x = 1,
    Gain4x = 2,
    Gain8x = 3,
    Gain16x = 4,
};

enum class DifferenceEdge : std::uint8_t {
    Edge0And1 = 0,
    Edge0And2 = 1,
    Edge1And2 = 2,
    Between0And1 = Edge0And1,
    Between0And2 = Edge0And2,
    Between1And2 = Edge1And2,
};

enum class DifferenceFilter : std::uint8_t {
    Nearest = 0,
    Bilinear = 1,
    Bicubic = 2,
};

enum class ThresholdPolicy : std::uint8_t {
    LumaOnly = 0,
    AnyChannel = 1,
    AllChannels = 2,
};

// Persisted QML/settings wire values (ADR 0001): never renumber existing enumerators.
static_assert(static_cast<std::uint8_t>(ViewMode::SideBySide) == 0U);
static_assert(static_cast<std::uint8_t>(ViewMode::ThreeUp) == 1U);
static_assert(static_cast<std::uint8_t>(ViewMode::ReferenceFocus) == 2U);
static_assert(static_cast<std::uint8_t>(ViewMode::Difference) == 3U);
static_assert(static_cast<std::uint8_t>(ViewMode::AnalysisGrid) == 4U);
static_assert(static_cast<std::uint8_t>(ViewMode::Wipe) == 5U);
static_assert(static_cast<std::uint8_t>(ViewMode::Single) == 6U);
static_assert(static_cast<std::uint8_t>(ViewMode::Fade) == 7U);
static_assert(static_cast<std::uint8_t>(ViewMode::RoiTriplet) == 8U);
static_assert(static_cast<std::uint8_t>(ViewMode::DualDifference) == 9U);

static_assert(static_cast<std::uint8_t>(DifferenceMetric::RgbAbsolute) == 0U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::Luma) == 1U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::Chroma) == 2U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::Heatmap) == 3U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::ExactPlanes) == 4U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::SignedSubtract) == 5U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::Highlight) == 6U);
static_assert(static_cast<std::uint8_t>(DifferenceMetric::Crossfade) == 7U);

static_assert(static_cast<std::uint8_t>(DifferenceGain::Gain1x) == 0U);
static_assert(static_cast<std::uint8_t>(DifferenceGain::Gain2x) == 1U);
static_assert(static_cast<std::uint8_t>(DifferenceGain::Gain4x) == 2U);
static_assert(static_cast<std::uint8_t>(DifferenceGain::Gain8x) == 3U);
static_assert(static_cast<std::uint8_t>(DifferenceGain::Gain16x) == 4U);

static_assert(static_cast<std::uint8_t>(DifferenceEdge::Between0And1) == 0U);
static_assert(static_cast<std::uint8_t>(DifferenceEdge::Between0And2) == 1U);
static_assert(static_cast<std::uint8_t>(DifferenceEdge::Between1And2) == 2U);

static_assert(static_cast<std::uint8_t>(DifferenceFilter::Nearest) == 0U);
static_assert(static_cast<std::uint8_t>(DifferenceFilter::Bilinear) == 1U);
static_assert(static_cast<std::uint8_t>(DifferenceFilter::Bicubic) == 2U);

static_assert(static_cast<std::uint8_t>(ThresholdPolicy::LumaOnly) == 0U);
static_assert(static_cast<std::uint8_t>(ThresholdPolicy::AnyChannel) == 1U);
static_assert(static_cast<std::uint8_t>(ThresholdPolicy::AllChannels) == 2U);

struct ComparisonModeDescriptor final {
    ViewMode mode = ViewMode::SideBySide;
    std::uint8_t minimumSourceCount = 2U;
    std::uint8_t maximumSourceCount = 3U;
    bool usesPair = false;
    bool supportsThreshold = false;

    [[nodiscard]] constexpr bool supportsSourceCount(const std::size_t sourceCount) const noexcept {
        return sourceCount >= minimumSourceCount && sourceCount <= maximumSourceCount;
    }

    [[nodiscard]] constexpr bool operator==(const ComparisonModeDescriptor&) const = default;
};

// Smallest positive normal float: all accepted scales survive the GUI double-to-float
// boundary, including tiny native-size ROIs. Fit is 1; this is a numeric safety floor,
// not an arbitrary user-visible zoom percentage.
// Parenthesized so the call survives TUs where a transitively included Windows
// header still defines the min macro.
inline constexpr float kMinimumViewportScale = (std::numeric_limits<float>::min)();
inline constexpr float kMaximumViewportScale = 64.0F;

struct ViewportState final {
    float centerX = 0.5F;
    float centerY = 0.5F;
    float scale = 1.0F;
    bool roiEnabled = false;
    float roiLeft = 0.0F;
    float roiTop = 0.0F;
    float roiRight = 1.0F;
    float roiBottom = 1.0F;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] bool operator==(const ViewportState&) const = default;
};

struct ComparisonViewConfig final {
    ViewMode mode = ViewMode::SideBySide;
    DifferenceMetric differenceMetric = DifferenceMetric::RgbAbsolute;
    DifferenceGain differenceGain = DifferenceGain::Gain1x;
    DifferenceEdge differenceEdge = DifferenceEdge::Between0And1;
    DifferenceFilter differenceFilter = DifferenceFilter::Bilinear;
    bool thresholdEnabled = false;
    float threshold = 0.0F;
    ThresholdPolicy thresholdPolicy = ThresholdPolicy::AnyChannel;
    float wipePosition = 0.5F;
    std::uint8_t referenceSlot = 0U;
    ViewportState viewport;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] bool operator==(const ComparisonViewConfig&) const = default;
};

[[nodiscard]] std::span<const ComparisonModeDescriptor> comparisonModeDescriptors() noexcept;
[[nodiscard]] const ComparisonModeDescriptor* comparisonModeDescriptor(ViewMode mode) noexcept;
[[nodiscard]] bool isViewModeAvailable(ViewMode mode, std::size_t sourceCount) noexcept;
[[nodiscard]] ViewMode effectiveViewMode(ViewMode requested, std::size_t sourceCount) noexcept;

} // namespace dvs::presentation
