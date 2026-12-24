#include "client/systems/multiplayer/DeviceProfile.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"
#include "util/SystemInfo.hpp"

#include <gtest/gtest.h>
#include <fstream>

using namespace perlin;

namespace {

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

TEST(DeviceProfile, KnowsTheSystem) {
#if defined(_WIN32)
    EXPECT_EQ(CurrentDeviceOs(), DeviceOs::Win32) << "Windows reports Windows";
#elif defined(__APPLE__)
    EXPECT_EQ(CurrentDeviceOs(), DeviceOs::MacOs) << "macOS reports macOS";
#else
    EXPECT_EQ(CurrentDeviceOs(), DeviceOs::Linux) << "Linux and the BSDs report Linux";
#endif
}

TEST(DeviceProfile, HasAModelName) {
    const std::string model = sysinfo::DeviceModel();
    EXPECT_FALSE(model.empty()) << "the machine has a model name";
}

TEST(DeviceProfile, KeepsItsDeviceId) {
    const std::string model = sysinfo::DeviceModel();

    // Files from older versions also held an invented phone model.
    const std::string saved = "0123456789ab4def8123456789abcdef";
    const std::string path = paths::DataDir() + "/device.json";
    paths::EnsureDir(paths::DataDir());
    std::ofstream(path, std::ios::trunc) << "{\"id\":\"" << saved << "\",\"model\":\"GOOGLE Pixel 9\"}\n";
    EXPECT_EQ(LoadDeviceId(), saved) << "an existing device id is kept";
    EXPECT_EQ(sysinfo::DeviceModel(), model) << "an old saved model is not used";

    std::ofstream(path, std::ios::trunc) << "{}\n";
    const std::string created = LoadDeviceId();
    EXPECT_EQ(created.size(), 32) << "a missing device id is created";
    EXPECT_NE(created, saved);
    EXPECT_EQ(LoadDeviceId(), created) << "the created device id is saved";
}
