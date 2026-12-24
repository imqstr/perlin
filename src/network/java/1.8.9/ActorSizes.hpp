#pragma once
#include <string_view>
#include <utility>

namespace perlin::java::v189 {
    struct ActorSize {
        std::string_view type;
        float width, height;
    };

    // The size of each mob in 1.8.9. Later versions changed several of them.
    inline constexpr ActorSize actorSizes[] = {
        {"minecraft:armor_stand", 0.5f, 1.975f},
        {"minecraft:bat", 0.5f, 0.9f},
        {"minecraft:blaze", 0.6f, 1.8f},
        {"minecraft:cave_spider", 0.7f, 0.5f},
        {"minecraft:chicken", 0.4f, 0.7f},
        {"minecraft:cow", 0.9f, 1.3f},
        {"minecraft:creeper", 0.6f, 1.8f},
        {"minecraft:enderman", 0.6f, 2.9f},
        {"minecraft:endermite", 0.4f, 0.3f},
        {"minecraft:ghast", 4.0f, 4.0f},
        {"minecraft:giant", 3.6000001f, 10.799999f},
        {"minecraft:guardian", 0.85f, 0.85f},
        {"minecraft:horse", 1.4f, 1.6f},
        {"minecraft:iron_golem", 1.4f, 2.9f},
        {"minecraft:magma_cube", 0.51000005f, 0.51000005f},
        {"minecraft:mooshroom", 0.9f, 1.3f},
        {"minecraft:ocelot", 0.6f, 0.7f},
        {"minecraft:pig", 0.9f, 0.9f},
        {"minecraft:rabbit", 0.6f, 0.7f},
        {"minecraft:sheep", 0.9f, 1.3f},
        {"minecraft:silverfish", 0.4f, 0.3f},
        {"minecraft:skeleton", 0.6f, 1.8f},
        {"minecraft:slime", 0.51000005f, 0.51000005f},
        {"minecraft:snow_golem", 0.7f, 1.9f},
        {"minecraft:spider", 1.4f, 0.9f},
        {"minecraft:squid", 0.95f, 0.95f},
        {"minecraft:villager", 0.6f, 1.8f},
        {"minecraft:witch", 0.6f, 1.95f},
        {"minecraft:wither", 0.9f, 3.5f},
        {"minecraft:wolf", 0.6f, 0.8f},
        {"minecraft:zombie", 0.6f, 1.95f},
        {"minecraft:zombie_pigman", 0.6f, 1.95f},
    };

    inline constexpr std::pair elderGuardianSize{1.9975f, 1.9975f};
    inline constexpr std::pair witherSkeletonSize{0.72f, 2.535f};

    // Zero for a type without a size of its own.
    constexpr std::pair<float, float> SizeOf(std::string_view type) {
        for (const auto& size : actorSizes) {
            if (size.type == type) {
                return {size.width, size.height};
            }
        }
        return {};
    }
}
