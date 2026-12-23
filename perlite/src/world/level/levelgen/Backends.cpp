#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/levelgen/end/EndBackend.hpp"
#include "world/level/levelgen/nether/NetherBackend.hpp"

namespace perlin::server {
    std::unique_ptr<TerrainBackend> CreateTerrainBackend(const ServerConfig& config, int dimension) {
        if (dimension == kNether) {
            return std::make_unique<nether::NetherBackend>(config);
        }
        if (dimension == kEnd) {
            return std::make_unique<theend::EndBackend>(config);
        }
        if (config.generator == "flat") {
            return std::make_unique<FlatCpuBackend>(config);
        }
        if (config.generator == "bedrock" || config.generator == "vanilla") {
            std::string error;
            return bedrock::OverworldBackend::Create(config, error);
        }
        return nullptr;
    }
}
