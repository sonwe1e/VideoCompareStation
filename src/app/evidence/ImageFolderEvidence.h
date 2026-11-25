// The --ui-image-folder harness: loads two folders, walks every paired row, and records
// the committed image state (paths, sizes, hashes, generation, error text), the synchronous
// open cost, and the UI event-loop gaps caused by GUI-thread decoding. Corrupt / missing /
// different-size / alpha-only fixtures intentionally expose the current behavior - including
// a stale previous pair surviving a failed open - so the "wrong object" symptom is
// reproducible evidence before T1/T2 change any behavior. Moved out of Main.cpp with the
// fourth evidence-harness extraction; the flag surface, the JSON keys and the stderr lines
// are unchanged.
#ifndef DVS_APP_EVIDENCE_IMAGE_FOLDER_EVIDENCE_H
#define DVS_APP_EVIDENCE_IMAGE_FOLDER_EVIDENCE_H

#include "evidence/EvidenceCommon.h"

#include <filesystem>
#include <optional>
#include <string>

namespace dvs::app::evidence {

struct ImageFolderInvocation final {
    std::filesystem::path left;
    std::filesystem::path right;
};

// Parses --ui-image-folder <leftFolder> <rightFolder>; nullopt on any other form.
[[nodiscard]] std::optional<ImageFolderInvocation> parseImageFolderInvocation(const int argc,
                                                                              char** const argv);

[[nodiscard]] int
runImageFolderEvidence(int& argc, char** argv, const ImageFolderInvocation& invocation);

} // namespace dvs::app::evidence

#endif
