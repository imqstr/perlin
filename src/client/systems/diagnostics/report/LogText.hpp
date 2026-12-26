#pragma once

#include <cstddef>
#include <filesystem>
#include <istream>
#include <string>
#include <string_view>

namespace perlin::report {
    struct Report;
    struct Sharing;
    inline constexpr size_t kLogLimit = 1024 * 1024;
    inline constexpr size_t kLogHead = 64 * 1024;

    // The whole log, or its start and its end when it is longer. Secrets are masked.
    std::string ReadLog(std::istream& in);
    std::string ReadLog(const std::filesystem::path& path);

    // Leaves out the chat of others and hides sign-in tokens, passwords in commands, device ids and the name of
    // the user's folder.
    std::string MaskPrivate(std::string_view log);

    // Prepares the outgoing report, including both logs and the system fields.
    void ApplySharing(Report& report, const Sharing& sharing);
}
