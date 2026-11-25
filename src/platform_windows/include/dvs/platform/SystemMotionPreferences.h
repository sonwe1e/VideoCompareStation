#pragma once

namespace dvs::platform {

// Whether Windows currently plays UI animations. This is the
// SPI_GETCLIENTAREAANIMATION setting - the "Show animations in windows" checkbox in
// Performance Options - and it is the reduced-motion signal a Windows user can actually
// reach: turning it off is an explicit request that applications stop animating chrome.
// Motion.qml collapses every animation duration to 0 when this returns false (DS-07).
//
// Read once per call and never cached: the value can change between calls, the call is a
// single SystemParametersInfo round trip, and a cached value would silently ignore a
// setting the user flipped after startup.
[[nodiscard]] bool systemAnimationsEnabled() noexcept;

} // namespace dvs::platform