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

    // Sent as MemoryTier.
    constexpr int MemoryTier(uint64_t bytes) {
        constexpr uint64_t gib = 1ull << 30;
        return bytes <= gib * 3 / 2 ? 0
               : bytes <= 2 * gib   ? 1
               : bytes <= 4 * gib   ? 2
               : bytes <= 8 * gib   ? 3
                                    : 4;
    }

    struct DeviceIds {
        std::string device;
        int64_t clientRandom = 0;
    };
    // The device id comes from the machine id. Without one it is random and kept in device.json.
    DeviceIds LoadDeviceIds(const std::string& machineId);

    std::string HashMachineId(const std::string& machineId);

    std::string DeriveSelfSignedId(int64_t clientRandomId, const std::string& deviceId);
}
