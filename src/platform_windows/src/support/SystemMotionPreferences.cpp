#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "dvs/platform/SystemMotionPreferences.h"

#include <Windows.h>

namespace dvs::platform {

bool systemAnimationsEnabled() noexcept {
    // A failed read is treated as "animations on": the product's default motion is the
    // designed one, and only an explicit user setting may take it away.
    BOOL animationsEnabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0) == FALSE) {
        return true;
    }
    return animationsEnabled != FALSE;
}

} // namespace dvs::platform