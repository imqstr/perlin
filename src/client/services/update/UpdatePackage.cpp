#include "client/services/update/UpdatePackage.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>
#include <fstream>
#include <memory>

namespace perlin::update {
    namespace {
        constexpr std::string_view kHex = "0123456789abcdef";

        bool IsHex(std::string_view text, size_t length) {
            return text.size() == length && text.find_first_not_of(kHex) == std::string_view::npos;
        }
    }

    std::string PackageAsset(Package package, std::string_view platformAsset) {
        if (package == Package::Flatpak)
            return "Perlin.flatpak";
        if (package == Package::Xbox)
            return "Perlin-xbox-x64.zip";
        if (package == Package::Ipa)
            return "Perlin.ipa";
        std::string_view suffix;
        switch (package) {
        case Package::AppImage:
            suffix = ".AppImage";
            break;
        case Package::Msi:
            suffix = ".msi";
            break;
        case Package::Setup:
            suffix = "-setup.exe";
            break;
        case Package::Deb:
            suffix = ".deb";
            break;
        default:
            return std::string(platformAsset);
        }
        if (!platformAsset.ends_with(".zip"))
            return {};
        return std::string(platformAsset.substr(0, platformAsset.size() - 4)) + std::string(suffix);
    }

    bool UsesInstaller(Package package) {
        return package == Package::Msi || package == Package::Setup || package == Package::Deb ||
               package == Package::Flatpak || package == Package::Apk;
    }

    std::string LocalFileUrl(const std::filesystem::path& path) {
        if (!path.is_absolute())
            return {};
        std::string url = "file://";
        for (const unsigned char ch : path.generic_u8string()) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                ch == '/' || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
                url += static_cast<char>(ch);
            } else {
                url += '%';
                url += kHex[ch >> 4];
                url += kHex[ch & 15];
            }
        }
        return url;
    }

    bool IsReleaseCommit(std::string_view commit) {
        return IsHex(commit, 40);
    }

    bool IsReleaseTag(std::string_view tag) {
        return tag == "nightly" ||
               (tag.size() > 1 && tag.starts_with('v') && tag.size() <= 128 &&
                tag.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") ==
                    std::string_view::npos);
    }

    bool SwapPackage(const std::filesystem::path& root, const std::filesystem::path& files,
                     const std::filesystem::path& backup, const std::filesystem::path& primary) {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (primary.empty() || primary.has_parent_path() || !fs::exists(files / primary, ec) ||
            !fs::exists(root / primary, ec) || fs::is_symlink(files, ec) || ec)
            return false;
        std::vector<fs::path> names;
        for (fs::directory_iterator it(files, ec), end; !ec && it != end; it.increment(ec)) {
            auto name = it->path().filename();
            if (primary.extension() == ".app" && name != primary)
                continue;
            auto lower = name.string();
            std::ranges::transform(lower, lower.begin(), [](unsigned char ch) {
                return static_cast<char>(std::tolower(ch));
            });
            // The portable data tree and updater state never belong to an application package.
            if (lower == "data" || lower == "portable.txt" || lower.starts_with(".perlin-"))
                return false;
            names.push_back(name);
        }
        if (ec || names.empty() || !fs::create_directories(backup, ec))
            return false;
        size_t installed = 0;
        for (const auto& name : names) {
            const bool existed = fs::exists(root / name, ec);
            if (ec)
                break;
            if (existed) {
                fs::rename(root / name, backup / name, ec);
                if (ec)
                    break;
            }
            fs::rename(files / name, root / name, ec);
            if (ec) {
                if (existed)
                    fs::rename(backup / name, root / name, ec);
                break;
            }
            ++installed;
        }
        if (installed == names.size())
            return true;
        // Put both versions back in reverse order. Never delete an original on failure.
        while (installed) {
            const auto& name = names[--installed];
            fs::rename(root / name, files / name, ec);
            if (!ec && fs::exists(backup / name, ec))
                fs::rename(backup / name, root / name, ec);
        }
        return false;
    }

    bool VerifyPackage(const std::filesystem::path& path, std::string_view digest) {
        if (!IsHex(digest, 64))
            return false;
        std::ifstream input(path, std::ios::binary);
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (!input || !hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1)
            return false;
        std::array<char, 64 * 1024> buffer;
        while (input.read(buffer.data(), buffer.size()) || input.gcount() > 0) {
            if (EVP_DigestUpdate(hash.get(), buffer.data(), static_cast<size_t>(input.gcount())) != 1)
                return false;
        }
        std::array<unsigned char, 32> bytes;
        unsigned int size = 0;
        if (input.bad() || !input.eof() || EVP_DigestFinal_ex(hash.get(), bytes.data(), &size) != 1 ||
            size != bytes.size())
            return false;
        for (size_t i = 0; i < bytes.size(); ++i)
            if (digest[i * 2] != kHex[bytes[i] >> 4] || digest[i * 2 + 1] != kHex[bytes[i] & 15])
                return false;
        return true;
    }
}
