#pragma once
#include "world/level/BiomeWeather.hpp"
#include "client/systems/blocks/BiomeTints.hpp"
#include "client/systems/javashaders/Biomes.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace perlin {
    inline BiomeWeather ResolveWeatherClimateByName(const std::optional<BiomeWeather>& server,
                                                    const BiomeTints* tints, const std::string& name,
                                                    bool java) {
        if (!java && server)
            return *server;
        const auto& biome = jshader::JavaBiomes()[jshader::JavaBiomeId(name)];
        if (!java) {
            float temperature = 0, downfall = 0;
            if (tints && tints->Ready() && tints->Climate(name, temperature, downfall))
                return {temperature, downfall, downfall > 0};
        }
        // Java uses its own table. It also covers missing Bedrock climate data.
        return {biome.temperature, biome.downfall, biome.precipitation != 0};
    }

    inline BiomeWeather ResolveWeatherClimate(const std::optional<BiomeWeather>& server,
                                              const BiomeTints* tints, uint8_t id, bool java) {
        if (!java && server)
            return *server;
        return ResolveWeatherClimateByName(server, tints, tints ? tints->NameForId(id) : "minecraft:plains",
                                           java);
    }
}
