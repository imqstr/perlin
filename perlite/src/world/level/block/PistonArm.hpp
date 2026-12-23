#pragma once
#include "world/level/block/Blocks.hpp"
#include "protocol/NbtWriter.hpp"
#include <array>
#include <functional>
#include <optional>

namespace perlin::server {
    struct PistonBlock {
        int x, y, z;
        bool sticky, head;
    };
    inline std::optional<PistonBlock> DecodePiston(uint16_t id) {
        if (!id)
            return {};
        struct Entry {
            int32_t hash;
            PistonBlock info;
        };
        static const auto types = [] {
            constexpr int dirs[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
            std::array<Entry, 24> out{};
            int i = 0;
            for (bool sticky : {false, true})
                for (bool head : {false, true})
                    for (int d = 0; d < 6; ++d) {
                        const char* n =
                            sticky
                                ? (head ? "minecraft:sticky_piston_arm_collision" : "minecraft:sticky_piston")
                                : (head ? "minecraft:piston_arm_collision" : "minecraft:piston");
                        out[i++] = {BlockNetworkHash(n, {{"facing_direction", int32_t(d)}}),
                                    {dirs[d][0], dirs[d][1], dirs[d][2], sticky, head}};
                    }
            return out;
        }();
        const auto hash = BlockRegistry::Instance().Hash(id);
        for (const auto& e : types)
            if (hash == e.hash)
                return e.info;
        return {};
    }
    inline bool MatchingPistonHead(const PistonBlock& base, uint16_t id) {
        const auto h = DecodePiston(id);
        return h && h->head && h->sticky == base.sticky && h->x == base.x && h->y == base.y && h->z == base.z;
    }
    // Stable endpoint data captured from BDS 1.26.65.1 LevelDB block actors.
    // This is not the MovingBlock/transition animation representation.
    inline void WritePistonArm(nbt::Writer& w, int x, int y, int z, bool sticky, bool extended) {
        w.BeginRoot();
        w.PutString("id", "PistonArm");
        w.PutInt("x", x);
        w.PutInt("y", y);
        w.PutInt("z", z);
        w.PutByte("isMovable", !extended);
        w.PutInt("BlockEntityVersion", 0);
        w.BeginList("AttachedBlocks", nbt::End, 0);
        w.BeginList("BreakBlocks", nbt::End, 0);
        w.PutFloat("LastProgress", extended ? 1.f : 0.f);
        w.PutFloat("Progress", extended ? 1.f : 0.f);
        w.PutByte("NewState", extended ? 2 : 0);
        w.PutByte("State", extended ? 2 : 0);
        w.PutByte("Sticky", sticky);
        w.EndCompound();
    }
    class ChunkColumn;
    // Global-coordinate read, so the head may reside in the adjoining loaded chunk.
    void AppendBlockActorsWithLookup(const ChunkColumn& column, std::vector<uint8_t>& out, int cx, int cz,
                                     int dimension, const std::function<uint16_t(int, int, int)>& lookup);
}
