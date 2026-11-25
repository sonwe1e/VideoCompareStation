// The --ui-video-evidence harness: opens REAL media through the real open path, waits
// for real presented frames, then captures window screenshots of the review states the
// QML contract harness cannot render (it has no decode pipeline, so its stage stays
// black). Each capture is validated against a bright-pixel floor so "the shot exists"
// never masquerades as "the footage is there", and the captured states double as
// geometry probes for the OSC/chrome measurements. The negative-control modes perturb
// one comparison baseline so the pixel-readout gate itself must fail honestly.
// Moved out of Main.cpp with the third evidence-harness extraction; the flag surface,
// the JSON keys and the stderr lines are unchanged.
#ifndef DVS_APP_EVIDENCE_VIDEO_EVIDENCE_H
#define DVS_APP_EVIDENCE_VIDEO_EVIDENCE_H

#include "evidence/EvidenceCommon.h"

#include <filesystem>
#include <optional>

namespace dvs::app::evidence {

struct VideoEvidenceInvocation final {
    std::filesystem::path outputDirectory;
    SmokeSources sources;
    // Negative-control perturbation for the pixel-readout gate itself (001 B): the mode
    // shifts one comparison baseline the gate uses, and the run must then fail honestly
    // with the failure fields showing exactly which check refused. "none" is the normal
    // acceptance run.
    enum class NegativeControl : std::uint8_t {
        None,
        // Pretend the issued request id is one past what the samples carry: a stale
        // request must not pass as current.
        StaleRequest,
        // Pretend the expected hover position sits one pixel right: a sample taken at the
        // old cursor position must not pass as current.
        StalePosition,
        // Demand one source more than the session has: a missing slot must stay
        // "unknown"/failing instead of being silently skipped.
        MissingSource,
    };
    NegativeControl negativeControl = NegativeControl::None;
};

// Parses --ui-video-evidence <outputDir> <source1> [source2] [source3]
// [--negative stale-request|stale-position|missing-source]; nullopt on any malformed form.
[[nodiscard]] std::optional<VideoEvidenceInvocation>
parseVideoEvidenceInvocation(const int argc, char** const argv);

[[nodiscard]] int
runVideoEvidence(int& argc, char** argv, const VideoEvidenceInvocation& invocation);

} // namespace dvs::app::evidence

#endif
