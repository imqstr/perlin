#pragma once
#include <algorithm>
#include <string>

namespace perlin::paths {
    void RememberExecutablePath(const char* argv0);
    std::string ExePath();
    std::string ExeDir();
    std::string DataDir();
    std::string RelocateIosDataPath(const std::string& old, const std::string& root);
    void EnsureDir(const std::string& dir);

    // Library links preserve spaces and existing escapes for the platform URL handler.
    inline std::string FileUrl(std::string path) {
        std::ranges::replace(path, '\\', '/');
        return "file:///" + (path.starts_with('/') ? path.substr(1) : path);
    }
}
