// The --ui-popup-pixels harness: opens real media through the real open path, then opens
// each workspace menu and captures the popup window, proving the VcsMenu background is
// opaque at the edges (the Popup.Window transparency defect this gate was built for).
// Moved out of Main.cpp with the second evidence-harness extraction; the flag surface,
// the JSON keys and the stderr line are unchanged.
#ifndef DVS_APP_EVIDENCE_POPUP_PIXEL_PROBE_H
#define DVS_APP_EVIDENCE_POPUP_PIXEL_PROBE_H

#include "evidence/EvidenceCommon.h"

namespace dvs::app::evidence {

[[nodiscard]] int runPopupPixelProbe(int& argc, char** argv, const SmokeSources& sources);

} // namespace dvs::app::evidence

#endif
