#pragma once

#include "dvs/platform/GraphicsDeviceBroker.h"

#include <d3d11.h>
#include <gtest/gtest.h>
#include <memory>
#include <wrl/client.h>

namespace dvs::media {

struct HardwareVideoDevice final {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;

    [[nodiscard]] HRESULT create() {
        return D3D11CreateDevice(nullptr,
                                 D3D_DRIVER_TYPE_HARDWARE,
                                 nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT |
                                     D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
                                 nullptr,
                                 0U,
                                 D3D11_SDK_VERSION,
                                 device.GetAddressOf(),
                                 nullptr,
                                 context.GetAddressOf());
    }
};

class SoftwareDecoderHardwareTests : public testing::Test {
protected:
    void SetUp() override {
        if (FAILED(original.create())) {
            GTEST_SKIP() << "No hardware D3D11 video device is available.";
        }
        ASSERT_EQ(broker->adoptQtDevice(original.device.Get(), original.context.Get()),
                  platform::GraphicsDeviceBrokerResult::Ready);
    }

    HardwareVideoDevice original;
    std::shared_ptr<platform::GraphicsDeviceBroker> broker =
        std::make_shared<platform::GraphicsDeviceBroker>();
};

} // namespace dvs::media
