#pragma once
#include <algorithm>
#include <string_view>

namespace perlin::jshader {
    template <class F> void ForEachLine(std::string_view text, F&& fn) {
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            std::string_view line = text.substr(at, end - at);
            if (line.ends_with('\r'))
                line.remove_suffix(1);
            fn(line);
            at = end + 1;
        }
    }
}
