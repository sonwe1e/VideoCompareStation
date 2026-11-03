#pragma once

// C4-a startup optimization (docs/plans/startup-optimization-2026-11.md §5): the composition
// root pre-creates the D3D11 device on a worker thread (overlapping the QML load) and injects
// it into Qt Quick via QQuickWindow::setGraphicsDevice before show(). This header holds the
// pure injection decision so the failure / timeout -> fallback semantics are unit-testable
// without a live D3D11 device or window.
//
// Forward declarations only: the header stays free of <d3d11.h> so any translation unit can
// include it (the device pointers are opaque here).
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace dvs::ui {

// Returns true only when the worker produced a device within budget. Any failure, timeout or
// absence returns false, and the caller then lets Qt create its own device (the fallback), so
// a slow or failed pre-creation can never break startup.
[[nodiscard]] constexpr bool
shouldInjectPrecreatedGraphicsDevice(const bool workerReady,
                                     ID3D11Device* const device,
                                     ID3D11DeviceContext* const context) noexcept {
    return workerReady && device != nullptr && context != nullptr;
}

} // namespace dvs::ui
