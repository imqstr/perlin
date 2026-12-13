#include "client/ui/engine/pch.hpp"
#include "client/ui/engine/util/JsonScan.hpp"

namespace perlin::ui::engine {
    JsonScan scanJson(const std::string_view text, const std::size_t maxDepth) {
        std::size_t depth = 0;
        bool quoted = false;
        bool escaped = false;
        for (const char c : text) {
            if (quoted) {
                if (escaped)
                    escaped = false;
                else if (c == '\\')
                    escaped = true;
                else if (c == '"')
                    quoted = false;
                continue;
            }
            if (c == '"') {
                quoted = true;
            } else if (c == '/') {
                return JsonScan::Comment;
            } else if (c == '{' || c == '[') {
                if (++depth > maxDepth) return JsonScan::TooDeep;
            } else if ((c == '}' || c == ']') && depth > 0) {
                --depth;
            }
        }
        return JsonScan::Ok;
    }

    std::string_view describeJsonScan(const JsonScan scan) noexcept {
        switch (scan) {
            case JsonScan::TooDeep: return "is nested too deeply";
            case JsonScan::Comment: return "contains a comment";
            case JsonScan::Ok: break;
        }
        return "is valid";
    }
} // namespace perlin::ui::engine
