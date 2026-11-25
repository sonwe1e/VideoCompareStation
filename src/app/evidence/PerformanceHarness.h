// The --ui-performance harness: runs a real playback session for a bounded duration
// across the side/wipe/difference comparison modes (optionally under review load), and
// reports the presentation, latency, memory, thread and shutdown evidence the plan's
// performance gates read. Moved out of Main.cpp with the fifth and last evidence-harness
// extraction; the flag surface, the JSON keys and the stderr line are unchanged.
#ifndef DVS_APP_EVIDENCE_PERFORMANCE_HARNESS_H
#define DVS_APP_EVIDENCE_PERFORMANCE_HARNESS_H

#include "evidence/EvidenceCommon.h"

#include <chrono>
#include <optional>

namespace dvs::app::evidence {

enum class PerformanceComparisonMode : std::uint8_t {
    Side,
    Wipe,
    Difference,
};

struct PerformanceInvocation final {
    SmokeSources sources;
    std::chrono::seconds duration;
    PerformanceComparisonMode comparisonMode = PerformanceComparisonMode::Side;
    bool reviewLoad = false;
};

// Parses --ui-performance <one to three sources> --seconds <5-3600>
// [--mode side|wipe|diff] [--review-load]; nullopt on any malformed form.
[[nodiscard]] std::optional<PerformanceInvocation> parsePerformanceInvocation(const int argc,
                                                                              char** const argv);

[[nodiscard]] int runPerformance(int& argc,
                                 char** argv,
                                 const SmokeSources& sources,
                                 std::chrono::seconds duration,
                                 PerformanceComparisonMode comparisonMode,
                                 bool reviewLoad);

} // namespace dvs::app::evidence

#endif
