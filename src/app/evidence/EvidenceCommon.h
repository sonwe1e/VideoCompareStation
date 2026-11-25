// Shared helpers for the evidence and smoke harnesses. These used to live in the
// anonymous namespace of Main.cpp; they moved here with the first extracted harness
// (runUpgradeSettingsSmoke) so the remaining ones can follow one file at a time. The
// header is internal to the app target - nothing outside src/app includes it.
#ifndef DVS_APP_EVIDENCE_COMMON_H
#define DVS_APP_EVIDENCE_COMMON_H

#include "dvs/ui/ReviewController.h"

#include <QImage>
#include <QUrl>
#include <QtGlobal>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace dvs::app {
class ReviewRuntime;
}

namespace dvs::app::evidence {

// The source set every smoke harness is driven with: the primary material plus the
// optional second and third ones, exactly as the CLI arguments name them.
struct SmokeSources final {
    std::filesystem::path first;
    std::optional<std::filesystem::path> second;
    std::optional<std::filesystem::path> third;
};

// Tail-latency summary used by the T0 evidence baseline for display intervals and UI
// loop gaps. Shared because the image-folder and performance harnesses both report it.
struct TailSummary final {
    qint64 p50 = -1;
    qint64 p95 = -1;
    qint64 p99 = -1;
    qint64 maximum = -1;
};

// Writes to the process's standard error without pulling in iostream: the harnesses
// report their outcome on stderr so the scripts that drive them can read a stable line.
void writeStandardError(std::string_view message) noexcept;

// Whether any of the controller's error keys is set. The harnesses use it to tell a
// rejected open apart from a slow one.
[[nodiscard]] bool hasReviewError(const dvs::ui::ReviewController& controller);

[[nodiscard]] QUrl localFileUrl(const std::filesystem::path& path);

// Fraction of sampled pixels whose RGB sum reaches the bright floor, written out through
// sampledPixels so a capture can report how many pixels the ratio actually covers.
[[nodiscard]] double brightPixelRatio(const QImage& source, std::uint64_t& sampledPixels);

// Installs the playback trace sink when the environment names one. Shared by every harness
// that runs a ReviewRuntime.
void installPlaybackTrace(dvs::app::ReviewRuntime& runtime);

} // namespace dvs::app::evidence

#endif
