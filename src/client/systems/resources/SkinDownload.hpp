#pragma once
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

namespace perlin::platform {
    enum class SkinSave { Pending, Saved, Downloads, PrivateDownloads, Offered, Cancelled, Failed };
    using SkinResult = std::shared_ptr<std::atomic<SkinSave>>;
    SkinResult DownloadSkin(std::string name, std::string png);
    SkinResult DownloadScreenshot(std::string name, std::string png);

    // Use exclusive creation for automatic downloads, including concurrent requests.
    inline bool SaveSkinCopy(const std::filesystem::path& downloads, const std::filesystem::path& name,
                             const std::string& png, bool screenshot = false) {
        namespace fs = std::filesystem;
        if (name.empty() || name != name.filename() || png.empty() || downloads.empty())
            return false;
        const auto dir = downloads / (screenshot ? "screenshots" : "skins");
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec)
            return false;
        for (int i = 1; i <= 10000; ++i) {
            auto target = dir / name;
            if (i > 1) {
                target.replace_extension();
                target += "_" + std::to_string(i) + ".png";
            }
#ifdef _WIN32
            auto* out = _wfopen(target.c_str(), L"wbx");
#else
            auto* out = std::fopen(target.c_str(), "wbx");
#endif
            if (!out) {
                if (errno == EEXIST)
                    continue;
                return false;
            }
            const auto written = std::fwrite(png.data(), 1, png.size(), out);
            if (std::fclose(out) == 0 && written == png.size())
                return true;
            fs::remove(target, ec);
            return false;
        }
        return false;
    }
}
