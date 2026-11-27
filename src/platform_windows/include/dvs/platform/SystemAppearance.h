#pragma once

#include <cstdint>

namespace dvs::platform {

// Whether Windows is in a high-contrast theme (SPI_GETHIGHCONTRAST, the "Turn on
// high contrast" switch in Settings > Accessibility > Contrast themes). The app draws its own
// palette and has never consulted this signal, so a user who turns high contrast on sees an
// interface that ignores their request entirely (DS-03).
//
// Read once per call and never cached, mirroring systemAnimationsEnabled: the call is one
// SystemParametersInfo round trip and the shell publishes the value at engine setup, so a
// setting flipped while the app runs is picked up on the next start.
//
// A failed read is treated as "no high contrast": the product's own palette is the designed
// default, and only an explicit user setting may take it over.
[[nodiscard]] bool highContrastEnabled() noexcept;

// The two colours a high-contrast theme is built on, packed as 0x00RRGGBB. This support library
// links no Qt, and its first two attempts to return a QString did not compile because of it; the
// caller formats the hex string. Qt's SystemPalette looked like the obvious source, but it is not
// resolvable inside a QML singleton, and this setting lives on the platform anyway.
[[nodiscard]] std::uint32_t systemWindowColourRgb() noexcept;
[[nodiscard]] std::uint32_t systemWindowTextColourRgb() noexcept;

} // namespace dvs::platform
