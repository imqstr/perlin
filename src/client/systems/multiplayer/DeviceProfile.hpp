#pragma once
#include "client/systems/input/InputDevice.hpp"

#include <cstdint>
#include <string>

namespace perlin {
    // Bedrock's number for each system, sent as DeviceOS.
    enum class DeviceOs : int {
        Android = 1,
        Ios = 2,
        MacOs = 3,
        Win32 = 8,
        TvOs = 10,
        Xbox = 13,
        Linux = 15
    };

    // Bedrock's device class, sent as PlatformType.
    enum class DeviceClass : int { Desktop = 0, Mobile = 1, Console = 2 };

    DeviceOs CurrentDeviceOs();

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
