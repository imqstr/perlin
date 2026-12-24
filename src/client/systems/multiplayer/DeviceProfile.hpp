#pragma once
#include "client/systems/input/InputDevice.hpp"
#include "util/DeviceOs.hpp"

#include <cstdint>
#include <string>

namespace perlin {
    // Bedrock's device class, sent as PlatformType.
    enum class DeviceClass : int { Desktop = 0, Mobile = 1, Console = 2 };

    constexpr DeviceClass ClassOf(DeviceOs os) {
        switch (os) {
        case DeviceOs::Android:
        case DeviceOs::Ios:
            return DeviceClass::Mobile;
        case DeviceOs::TvOs:
        case DeviceOs::Xbox:
            return DeviceClass::Console;
        default:
            return DeviceClass::Desktop;
        }
    }

    constexpr InputDevice DefaultInput(DeviceClass deviceClass) {
        switch (deviceClass) {
        case DeviceClass::Mobile:
            return InputDevice::Touch;
        case DeviceClass::Console:
            return InputDevice::Gamepad;
        default:
            return InputDevice::Mouse;
        }
    }

    // A random id, created on the first run and kept in device.json.
    std::string LoadDeviceId();

    std::string DeriveSelfSignedId(int64_t clientRandomId, const std::string& deviceId);
}
