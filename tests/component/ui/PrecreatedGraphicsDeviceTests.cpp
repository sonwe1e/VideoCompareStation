#include "dvs/ui/PrecreatedGraphicsDevice.h"

#include <gtest/gtest.h>

// C4-a unit test for the pre-created-device injection decision. The D3D11 device itself cannot
// be faked or forced to fail in a unit test (D3D11CreateDevice succeeds on a real machine), so
// this pins the pure failure / timeout / absence -> fallback semantics: the injection happens
// only when the worker produced a device within budget. The adopted (injected) path has no
// automated coverage - real-session behaviour is verified by the --ui-performance allHardware
// gate and the same-day A/B (see the C4-a commit message).
using dvs::ui::shouldInjectPrecreatedGraphicsDevice;

namespace {

// Opaque non-null stand-ins; the decision only checks pointer presence, never dereferences.
ID3D11Device* const kDevice = reinterpret_cast<ID3D11Device*>(0x1);
ID3D11DeviceContext* const kContext = reinterpret_cast<ID3D11DeviceContext*>(0x1);

} // namespace

TEST(PrecreatedGraphicsDeviceTests, InjectsWhenWorkerReadyAndDevicePresent) {
    EXPECT_TRUE(shouldInjectPrecreatedGraphicsDevice(true, kDevice, kContext));
}

TEST(PrecreatedGraphicsDeviceTests, FallsBackWhenWorkerNotReady) {
    // Timeout / still-running worker: no injection, Qt creates its own device.
    EXPECT_FALSE(shouldInjectPrecreatedGraphicsDevice(false, kDevice, kContext));
}

TEST(PrecreatedGraphicsDeviceTests, FallsBackWhenDeviceOrContextMissing) {
    EXPECT_FALSE(shouldInjectPrecreatedGraphicsDevice(true, nullptr, kContext));
    EXPECT_FALSE(shouldInjectPrecreatedGraphicsDevice(true, kDevice, nullptr));
    EXPECT_FALSE(shouldInjectPrecreatedGraphicsDevice(true, nullptr, nullptr));
}
