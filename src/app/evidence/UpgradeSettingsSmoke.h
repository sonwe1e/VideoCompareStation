// The --ui-upgrade-settings-smoke harness: opens two sources through the real desktop
// composition and proves that a preference written by an older build (wipe view mode with
// the 0/2 difference edge) is migrated to the current effective state on the surface.
// Moved out of Main.cpp with the first evidence-harness extraction; the flag surface and
// the stderr lines are unchanged.
#ifndef DVS_APP_EVIDENCE_UPGRADE_SETTINGS_SMOKE_H
#define DVS_APP_EVIDENCE_UPGRADE_SETTINGS_SMOKE_H

#include "evidence/EvidenceCommon.h"

namespace dvs::app::evidence {

[[nodiscard]] int runUpgradeSettingsSmoke(int& argc,
                                          char** argv,
                                          const SmokeSources& sources);

} // namespace dvs::app::evidence

#endif
