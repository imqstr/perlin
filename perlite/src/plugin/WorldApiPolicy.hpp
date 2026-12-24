#pragma once
#include <cstdint>
#include <string_view>
namespace perlin::server::worldapi {
    inline bool Cell(int x, int y, int z, int lo, int hi) {
        return x >= -29999984 && x <= 29999984 && z >= -29999984 && z <= 29999984 && y >= lo && y <= hi;
    }
    inline bool Region(int x, int y, int z, uint32_t w, uint32_t h, uint32_t d, int lo, int hi) {
        if (!w || !h || !d || w > 4096 || h > 4096 || d > 4096 || uint64_t(w) * h * d > 4096 ||
            !Cell(x, y, z, lo, hi))
            return false;
        return int64_t(x) + w - 1 <= 29999984 && int64_t(y) + h - 1 <= hi && int64_t(z) + d - 1 <= 29999984;
    }
    inline bool ContentId(std::string_view id) {
        if (id.size() > 128 || id.starts_with("minecraft:") || id.starts_with("perlin:") ||
            id.starts_with("perlite:"))
            return false;
        auto colon = id.find(':');
        if (colon == 0 || colon == id.npos || colon + 1 == id.size() || id.find(':', colon + 1) != id.npos)
            return false;
        for (char c : id)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' ||
                  c == ':'))
                return false;
        return true;
    }
}
