#include "client/services/update/UpdatePackage.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <cstdio>
#include <fstream>

using namespace perlin::update;

TEST(UpdatePackage, PackageNames) {
    EXPECT_EQ(PackageAsset(Package::Msi, "Perlin-windows-x64.zip"), "Perlin-windows-x64.msi")
        << "x64 MSI must use an x64 MSI";
    EXPECT_EQ(PackageAsset(Package::Msi, "Perlin-windows-arm64.zip"), "Perlin-windows-arm64.msi")
        << "ARM64 MSI must use an ARM64 MSI";
    EXPECT_EQ(PackageAsset(Package::Setup, "Perlin-windows-arm64.zip"), "Perlin-windows-arm64-setup.exe")
        << "ARM64 Setup must use an ARM64 Setup executable";
    EXPECT_EQ(PackageAsset(Package::Deb, "Perlin-linux-arm64.zip"), "Perlin-linux-arm64.deb")
        << "Debian package architecture must match";
    EXPECT_EQ(PackageAsset(Package::AppImage, "Perlin-linux-x64.zip"), "Perlin-linux-x64.AppImage")
        << "AppImage must update as a single file";
    EXPECT_EQ(PackageAsset(Package::Flatpak, "Perlin-linux-x64.zip"), "Perlin.flatpak")
        << "Flatpak must use its bundle";
    EXPECT_EQ(PackageAsset(Package::Apk, "Perlin-android-arm32.apk"), "Perlin-android-arm32.apk")
        << "Android updates must retain the installed ABI";
    EXPECT_EQ(PackageAsset(Package::Apk, "Perlin-android-x64.apk"), "Perlin-android-x64.apk");
    EXPECT_EQ(PackageAsset(Package::Archive, "Perlin-openbsd-x64.zip"), "Perlin-openbsd-x64.zip")
        << "BSD updates must retain the OS";
    EXPECT_EQ(PackageAsset(Package::Archive, "Perlin-netbsd-x64.zip"), "Perlin-netbsd-x64.zip");
    EXPECT_EQ(PackageAsset(Package::Xbox, {}), "Perlin-xbox-x64.zip")
        << "Xbox and iOS should point to their own release artifacts";
    EXPECT_EQ(PackageAsset(Package::Ipa, {}), "Perlin.ipa");
    EXPECT_TRUE(UsesInstaller(Package::Msi)) << "Managed packages must use the installer path";
    EXPECT_TRUE(UsesInstaller(Package::Deb));
    EXPECT_TRUE(UsesInstaller(Package::Flatpak));
    EXPECT_FALSE(UsesInstaller(Package::Archive));
    EXPECT_FALSE(UsesInstaller(Package::AppImage));
    EXPECT_TRUE(IsReleaseCommit(std::string(40, 'a')))
        << "A commit used in a filesystem path must be a Git SHA";
    EXPECT_FALSE(IsReleaseCommit("../elsewhere"));
    EXPECT_TRUE(IsReleaseTag("nightly")) << "Only validated release tags may form asset URLs";
    EXPECT_TRUE(IsReleaseTag("v1.2.3-beta.1"));
    EXPECT_FALSE(IsReleaseTag("v1/../../unrelated"));
    EXPECT_FALSE(AlreadyInstalled(true, true, 11, 10))
        << "An explicit channel switch may repackage the same commit";
    EXPECT_TRUE(AlreadyInstalled(false, true, 11, 10));
    EXPECT_TRUE(AlreadyInstalled(true, false, 9, 10))
        << "Switching channels must not silently downgrade an installation";
    EXPECT_TRUE(AlreadyInstalled(false, false, 10, 10));
    EXPECT_TRUE(LocalFileUrl("relative/malicious.deb").empty()) << "File URLs require an absolute path";
#ifndef _WIN32
    EXPECT_EQ(LocalFileUrl("/tmp/perlin update/#test%.deb"), "file:///tmp/perlin%20update/%23test%25.deb")
        << "Package file URLs must quote path characters";
#endif
}

TEST(UpdatePackage, VerifiesPackages) {
    namespace fs = std::filesystem;
    const auto file = fs::temp_directory_path() /
                      ("perlin-update-selftest-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    constexpr auto expected = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    {
        std::ofstream out(file, std::ios::binary);
        out << "abc";
    }
    EXPECT_TRUE(VerifyPackage(file, expected)) << "Expected hash should pass";
    {
        std::ofstream out(file, std::ios::binary | std::ios::app);
        out << "x";
    }
    EXPECT_FALSE(VerifyPackage(file, expected)) << "Changed package contents must be rejected";
    fs::remove(file);
    EXPECT_FALSE(VerifyPackage(file, expected)) << "Missing packages must be rejected";
}

TEST(UpdatePackage, SwapsTheApplication) {
    namespace fs = std::filesystem;
    const auto file = fs::temp_directory_path() /
                      ("perlin-update-selftest-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    constexpr auto expected = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    const auto root = file / "install", staged = file / "staged", backup = file / "backup";
    fs::create_directories(root / "data");
    fs::create_directories(staged);
    std::ofstream(root / "Perlin") << "abc";
    std::ofstream(root / "data" / "world") << "abc";
    std::ofstream(staged / "Perlin") << "new";
    fs::create_directory(staged / "data");
    EXPECT_FALSE(SwapPackage(root, staged, backup, "Perlin")) << "Reject packages containing portable data";
    fs::remove(staged / "data");
    EXPECT_TRUE(SwapPackage(root, staged, backup, "Perlin")) << "Install staged application";
    EXPECT_TRUE(VerifyPackage(backup / "Perlin", expected)) << "Retain the original binary";
    EXPECT_TRUE(SwapPackage(root, backup, file / "replaced", "Perlin")) << "Restore the previous application";
    EXPECT_TRUE(VerifyPackage(root / "Perlin", expected)) << "Restore original bytes";
    EXPECT_TRUE(VerifyPackage(root / "data" / "world", expected)) << "Keep portable worlds unchanged";
    fs::remove_all(file);
}
