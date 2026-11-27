#include "dvs/platform/SystemAppearance.h"

#include <Windows.h>

namespace dvs::platform {

bool highContrastEnabled() noexcept {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(HIGHCONTRASTW);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(HIGHCONTRASTW), &contrast, 0) == FALSE) {
        return false;
    }
    return (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0U;
}

} // namespace dvs::platform
