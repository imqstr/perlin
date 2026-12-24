#pragma once

#include <charconv>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

// Reads what Linux tells about a process. Nothing here allocates.
namespace perlin::platform::proc {
    struct Mapping {
        uint64_t start = 0, end = 0, offset = 0;
        std::string_view path;
    };

    // "7f12a000-7f12c000 r-xp 00002000 fd:01 1234    /usr/lib/libc.so.6"
    inline std::optional<Mapping> ReadMapping(std::string_view line) {
        const auto hex = [&](uint64_t& out, char after) {
            const auto [end, error] = std::from_chars(line.data(), line.data() + line.size(), out, 16);
            const auto length = static_cast<size_t>(end - line.data());
            if (error != std::errc{} || length >= line.size() || line[length] != after)
                return false;
            line.remove_prefix(length + 1);
            return true;
        };
        const auto skipField = [&] {
            const size_t space = line.find(' ');
            line.remove_prefix(space == std::string_view::npos ? line.size() : space + 1);
        };
        Mapping mapping;
        if (!hex(mapping.start, '-') || !hex(mapping.end, ' '))
            return std::nullopt;
        skipField();
        if (!hex(mapping.offset, ' '))
            return std::nullopt;
        skipField();
        skipField();
        const size_t path = line.find_first_not_of(' ');
        if (path != std::string_view::npos)
            mapping.path = line.substr(path);
        return mapping;
    }

    struct ModuleStart {
        uint64_t start = 0;
        size_t path = 0;

        void Follow(const Mapping& mapping) {
            if (mapping.path.empty())
                return;
            const size_t next = std::hash<std::string_view>{}(mapping.path);
            if (next != path)
                start = mapping.start;
            path = next;
        }
    };

    inline bool HasTracer(std::string_view status) {
        constexpr std::string_view name = "TracerPid:";
        const size_t at = status.find(name);
        if (at == std::string_view::npos)
            return false;
        const size_t digit = status.find_first_not_of(" \t", at + name.size());
        return digit != std::string_view::npos && status[digit] != '0';
    }
}
