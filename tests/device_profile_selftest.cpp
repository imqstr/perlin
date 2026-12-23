#include "client/systems/multiplayer/DeviceProfile.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"
#include "util/SystemInfo.hpp"

#include <cstdio>
#include <fstream>

using namespace perlin;

namespace {
    int failures = 0;

    void Check(bool condition, const char* message) {
        if (!condition) {
            std::fprintf(stderr, "FAIL: %s\n", message);
            ++failures;
        }
    }

    // The class and default input Bedrock gives each system.
    static_assert(ClassOf(DeviceOs::Win32) == DeviceClass::Desktop);
    static_assert(ClassOf(DeviceOs::MacOs) == DeviceClass::Desktop);
    static_assert(ClassOf(DeviceOs::Linux) == DeviceClass::Desktop);
    static_assert(ClassOf(DeviceOs::Android) == DeviceClass::Mobile);
    static_assert(ClassOf(DeviceOs::Ios) == DeviceClass::Mobile);
    static_assert(ClassOf(DeviceOs::Xbox) == DeviceClass::Console);
    static_assert(DefaultInput(DeviceClass::Desktop) == InputDevice::Mouse);
    static_assert(DefaultInput(DeviceClass::Mobile) == InputDevice::Touch);
    static_assert(DefaultInput(DeviceClass::Console) == InputDevice::Gamepad);
}

int main() {
#if defined(_WIN32)
    Check(CurrentDeviceOs() == DeviceOs::Win32, "Windows reports Windows");
#elif defined(__APPLE__)
    Check(CurrentDeviceOs() == DeviceOs::MacOs, "macOS reports macOS");
#else
    Check(CurrentDeviceOs() == DeviceOs::Linux, "Linux and the BSDs report Linux");
#endif
    const std::string model = sysinfo::DeviceModel();
    Check(!model.empty(), "the machine has a model name");

    // Files from older versions also held an invented phone model.
    const std::string saved = "0123456789ab4def8123456789abcdef";
    const std::string path = paths::DataDir() + "/device.json";
    paths::EnsureDir(paths::DataDir());
    std::ofstream(path, std::ios::trunc) << "{\"id\":\"" << saved << "\",\"model\":\"GOOGLE Pixel 9\"}\n";
    Check(LoadDeviceId() == saved, "an existing device id is kept");
    Check(sysinfo::DeviceModel() == model, "an old saved model is not used");

    std::ofstream(path, std::ios::trunc) << "{}\n";
    const std::string created = LoadDeviceId();
    Check(created.size() == 32 && created != saved, "a missing device id is created");
    Check(LoadDeviceId() == created, "the created device id is saved");

    if (failures == 0)
        std::printf("device_profile_selftest: ok (%s)\n", model.c_str());
    return failures == 0 ? 0 : 1;
}
