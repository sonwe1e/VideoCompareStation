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

namespace {

// COLORREF is 0x00BBGGRR; the caller expects 0x00RRGGBB.
std::uint32_t toRgb(const COLORREF colour) noexcept {
    return (static_cast<std::uint32_t>(GetRValue(colour)) << 16) |
           (static_cast<std::uint32_t>(GetGValue(colour)) << 8) |
           static_cast<std::uint32_t>(GetBValue(colour));
}

} // namespace

std::uint32_t systemWindowColourRgb() noexcept {
    return toRgb(GetSysColor(COLOR_WINDOW));
}

std::uint32_t systemWindowTextColourRgb() noexcept {
    return toRgb(GetSysColor(COLOR_WINDOWTEXT));
}

} // namespace dvs::platform
