#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/bedrock/Overworld.hpp"

namespace perlin::server {
    BackendChoice CreateTerrainBackend(const ServerConfig& config) {
        BackendChoice out;
        if (config.generator == "bedrock" || config.generator == "vanilla") {
            std::string error;
            out.backend = bedrock::OverworldBackend::Create(config, error);
            out.note = out.backend ? "Bedrock overworld" : error;
        } else if (config.generator == "flat") {
            out.backend = std::make_unique<FlatCpuBackend>(config);
            out.note = "flat";
        } else {
            out.note = "unknown generator: " + config.generator;
        }
        return out;
    }
}
