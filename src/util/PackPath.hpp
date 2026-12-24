#pragma once

#include <filesystem>
#include <string>
#include <system_error>

namespace perlin::paths {
    // Pack names are persisted as UTF-8. Old Windows settings can also
    // contain bytes from the process code page. Never substitute a '?'.
    inline std::filesystem::path PackPath(const std::string& s) {
        if (s.find('\0') != std::string::npos)
            throw std::system_error(std::make_error_code(std::errc::invalid_argument));
#ifdef _WIN32
        try {
            return std::filesystem::path(std::u8string(s.begin(), s.end()));
        } catch (const std::system_error&) {
            return std::filesystem::path(s);
        }
#else
        return std::filesystem::path(s);
#endif
    }

    inline std::string PackName(const std::filesystem::path& p) {
        const auto bytes = p.generic_u8string();
        return std::string(bytes.begin(), bytes.end());
    }

    template <class Open>
    bool TryPack(const std::string& directory, const std::string& name, std::string& error, Open open) {
        try {
            auto path = PackPath(name);
            if (!directory.empty())
                path = std::filesystem::path(directory) / path;
            return open(path);
        } catch (const std::system_error& e) {
            error = "cannot open resource pack path (" + std::to_string(e.code().value()) + ")";
            return false;
        }
    }
}
