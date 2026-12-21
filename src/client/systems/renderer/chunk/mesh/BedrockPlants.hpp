#pragma once

#include "world/movement/PerlinBlockOffset.hpp"
#include <string_view>

namespace perlin::mesh_detail {
    enum class PlantPlacement : uint8_t { None, Grass, Flower, Double, Sunflower };

    constexpr PlantPlacement BedrockPlant(std::string_view name) {
        if (!name.starts_with("minecraft:"))
            return PlantPlacement::None;
        name.remove_prefix(10);
        if (name == "short_grass" || name == "tallgrass" || name == "fern" || name == "short_dry_grass" ||
            name == "tall_dry_grass")
            return PlantPlacement::Grass;
        if (name == "tall_grass" || name == "large_fern" || name == "lilac" || name == "rose_bush" ||
            name == "peony")
            return PlantPlacement::Double;
        if (name == "sunflower")
            return PlantPlacement::Sunflower;
        if (name == "poppy" || name == "blue_orchid" || name == "allium" || name == "azure_bluet" ||
            name == "red_tulip" || name == "orange_tulip" || name == "white_tulip" || name == "pink_tulip" ||
            name == "oxeye_daisy" || name == "cornflower" || name == "lily_of_the_valley" ||
            name == "dandelion" || name == "golden_dandelion" || name == "wither_rose" ||
            name == "torchflower" || name == "open_eyeblossom" || name == "closed_eyeblossom" ||
            name == "crimson_roots" || name == "warped_roots" || name == "nether_sprouts" ||
            name == "hanging_roots")
            return PlantPlacement::Flower;
        return PlantPlacement::None;
    }

    inline physics::bds::Float3 BedrockPlantOffset(PlantPlacement kind, int x, int y, int z) {
        using namespace physics::bds;
        constexpr BlockOffsetAxis horizontal{-0.25f, 0.25f, 16};
        constexpr BlockRandomOffset flat{{horizontal, {}, horizontal}};
        constexpr BlockRandomOffset grass{{horizontal, {-0.2f, 0.0f, 16}, horizontal}};
        const BlockPosition position{x, y, z};
        if (kind != PlantPlacement::Grass)
            return GenerateBlockOffset(flat, position);
        auto delta = GenerateBlockOffset(grass, position);
        // The cross renderer sinks grass by another 0–3 texels. Hash the cell
        // containing the displaced origin, including when it crosses zero.
        uint32_t hash = 0;
        for (float axis : {static_cast<float>(x) + delta.x, static_cast<float>(y) + delta.y,
                           static_cast<float>(z) + delta.z}) {
            const auto coord = static_cast<uint32_t>(static_cast<int32_t>(std::floor(axis)));
            uint32_t part = 0x84222325u;
            for (int shift = 0; shift < 32; shift += 8)
                part = (part ^ ((coord >> shift) & 255u)) * 435u;
            hash ^= part + 0x9e3779b9u + (hash >> 2);
        }
        delta.y -= static_cast<float>(hash & 3u) / 16.0f;
        return delta;
    }
}
