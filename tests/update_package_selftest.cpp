#include "client/services/update/UpdatePackage.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>

using namespace perlin::update;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };
    check(PackageAsset(Package::Msi, "Perlin-windows-x64.zip") == "Perlin-windows-x64.msi",
          "x64 MSI must use an x64 MSI");
    check(PackageAsset(Package::Msi, "Perlin-windows-arm64.zip") == "Perlin-windows-arm64.msi",
          "ARM64 MSI must use an ARM64 MSI");
    check(PackageAsset(Package::Setup, "Perlin-windows-arm64.zip") == "Perlin-windows-arm64-setup.exe",
          "ARM64 Setup must use an ARM64 Setup executable");
    check(PackageAsset(Package::Deb, "Perlin-linux-arm64.zip") == "Perlin-linux-arm64.deb",
          "Debian package architecture must match");
    check(PackageAsset(Package::AppImage, "Perlin-linux-x64.zip") == "Perlin-linux-x64.AppImage",
          "AppImage must update as a single file");
    check(PackageAsset(Package::Flatpak, "Perlin-linux-x64.zip") == "Perlin.flatpak",
          "Flatpak must use its bundle");
    check(PackageAsset(Package::Apk, "Perlin-android-arm32.apk") == "Perlin-android-arm32.apk" &&
              PackageAsset(Package::Apk, "Perlin-android-x64.apk") == "Perlin-android-x64.apk",
          "Android updates must retain the installed ABI");
    check(PackageAsset(Package::Archive, "Perlin-openbsd-x64.zip") == "Perlin-openbsd-x64.zip" &&
              PackageAsset(Package::Archive, "Perlin-netbsd-x64.zip") == "Perlin-netbsd-x64.zip",
          "BSD updates must retain the OS");
    check(PackageAsset(Package::Xbox, {}) == "Perlin-xbox-x64.zip" &&
              PackageAsset(Package::Ipa, {}) == "Perlin.ipa",
          "Xbox and iOS should point to their own release artifacts");
    check(UsesInstaller(Package::Msi) && UsesInstaller(Package::Deb) && UsesInstaller(Package::Flatpak) &&
              !UsesInstaller(Package::Archive) && !UsesInstaller(Package::AppImage),
          "Managed packages must use the installer path");
    check(IsReleaseCommit(std::string(40, 'a')) && !IsReleaseCommit("../elsewhere"),
          "A commit used in a filesystem path must be a Git SHA");
    check(IsReleaseTag("nightly") && IsReleaseTag("v1.2.3-beta.1") && !IsReleaseTag("v1/../../unrelated"),
          "Only validated release tags may form asset URLs");
    check(!AlreadyInstalled(true, true, 11, 10) && AlreadyInstalled(false, true, 11, 10),
          "An explicit channel switch may repackage the same commit");
    check(AlreadyInstalled(true, false, 9, 10) && AlreadyInstalled(false, false, 10, 10),
          "Switching channels must not silently downgrade an installation");
    check(LocalFileUrl("relative/malicious.deb").empty(), "File URLs require an absolute path");
#ifndef _WIN32
    check(LocalFileUrl("/tmp/perlin update/#test%.deb") == "file:///tmp/perlin%20update/%23test%25.deb",
          "Package file URLs must quote path characters");
#endif

    namespace fs = std::filesystem;
    const auto file = fs::temp_directory_path() /
                      ("perlin-update-selftest-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    constexpr auto expected = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    {
        std::ofstream out(file, std::ios::binary);
        out << "abc";
    }
    check(VerifyPackage(file, expected), "Expected hash should pass");
    {
        std::ofstream out(file, std::ios::binary | std::ios::app);
        out << "x";
    }
    check(!VerifyPackage(file, expected), "Changed package contents must be rejected");
    fs::remove(file);
    check(!VerifyPackage(file, expected), "Missing packages must be rejected");
    const auto root = file / "install", staged = file / "staged", backup = file / "backup";
    fs::create_directories(root / "data");
    fs::create_directories(staged);
    std::ofstream(root / "Perlin") << "abc";
    std::ofstream(root / "data" / "world") << "abc";
    std::ofstream(staged / "Perlin") << "new";
    fs::create_directory(staged / "data");
    check(!SwapPackage(root, staged, backup, "Perlin"), "Reject packages containing portable data");
    fs::remove(staged / "data");
    check(SwapPackage(root, staged, backup, "Perlin"), "Install staged application");
    check(VerifyPackage(backup / "Perlin", expected), "Retain the original binary");
    check(SwapPackage(root, backup, file / "replaced", "Perlin"), "Restore the previous application");
    check(VerifyPackage(root / "Perlin", expected), "Restore original bytes");
    check(VerifyPackage(root / "data" / "world", expected), "Keep portable worlds unchanged");
    fs::remove_all(file);
    return failures != 0;
}
