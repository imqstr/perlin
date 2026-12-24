#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace perlin::update {
    enum class Package { Archive, AppImage, Msi, Setup, Deb, Flatpak, Apk, Ipa, Xbox };

    std::string PackageAsset(Package package, std::string_view platformAsset);
    bool UsesInstaller(Package package);
    std::string LocalFileUrl(const std::filesystem::path& path);
    bool IsReleaseCommit(std::string_view commit);
    bool IsReleaseTag(std::string_view tag);
    constexpr bool AlreadyInstalled(bool switchingChannel, bool sameCommit, double run, int installedRun) {
        // Stable and nightly packages can share a commit, but have different feeds.
        return (!switchingChannel && sameCommit) || (installedRun > 0 && run > 0 && run <= installedRun);
    }
    bool SwapPackage(const std::filesystem::path& root, const std::filesystem::path& files,
                     const std::filesystem::path& backup, const std::filesystem::path& primary);
    bool VerifyPackage(const std::filesystem::path& path, std::string_view digest);
}
