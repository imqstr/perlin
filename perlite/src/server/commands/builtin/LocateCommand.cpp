#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/commands/LocateSearch.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/WorldSpawn.hpp"

#include <cmath>

namespace perlin::server {
    namespace {
        std::string Found(const std::string& name, const std::string& place, double dx, double dz) {
            return "The nearest " + name + " is at [" + place + "] (" +
                   std::to_string(static_cast<int>(std::lround(std::hypot(dx, dz)))) + " blocks away)";
        }

        LocateSearch::Job FindStructure(TerrainBackend& terrain, std::string name, int fromX, int fromZ) {
            return [&terrain, name = std::move(name), fromX, fromZ](const std::atomic<bool>&) {
                int x = 0, z = 0;
                bool available = true;
                if (terrain.LocateStructure(name, fromX, fromZ, 400, x, z, available))
                    return Found(name, std::to_string(x) + ", ~, " + std::to_string(z), x - fromX, z - fromZ);
                return "§cCould not find a structure of type \"" + name + "\"" +
                       (available ? " within 6400 blocks"
                                  : ": this world's generator does not place this structure");
            };
        }

        LocateSearch::Job FindBiome(TerrainBackend& terrain, int biome, std::string name, int fromX,
                                    int fromZ) {
            return
                [&terrain, biome, name = std::move(name), fromX, fromZ](const std::atomic<bool>& cancelled) {
                    int x = 0, y = 0, z = 0;
                    if (terrain.LocateBiome(biome, fromX, fromZ, 6400, cancelled, x, y, z))
                        return Found(name, BlockPosText(x, y, z), x - fromX, z - fromZ);
                    return "§cCould not find a biome of type \"" + name + "\" within 6400 blocks";
                };
        }
    }

    void RegisterLocateCommand(CommandRegistry& commands, const ServerConfig& config, Dimensions& dimensions,
                               const WorldSpawn& spawn, LocateSearch& search) {
        commands.Add({"locate"}, "Find the nearest biome or structure", true,
                     {"biome <biome:biome>", "structure <structure:string>"}, [&](CommandCtx& c) {
                         TerrainBackend& terrain = dimensions.World(CommandDimension(c.source)).Backend();
                         const bool structure = c.overload == 1;
                         const uint64_t id = c.source ? c.source->Id() : 0;
                         const std::string name = c[structure ? "structure" : "biome"].text;
                         if (!structure && !terrain.HasBiomes()) {
                             c.Fail("This world has no biomes to locate (it is a flat world)");
                             return;
                         }
                         if (search.Running(id)) {
                             c.Fail("A search is already running; it answers when it is done");
                             return;
                         }
                         if (structure && !config.generateStructures) {
                             c.Fail("Could not find a structure of type \"" + name +
                                    "\": structures are turned off in this world");
                             return;
                         }
                         const CommandOrigin* origin = ActiveOrigin();
                         const int x = static_cast<int>(std::floor(origin     ? origin->x
                                                                   : c.source ? c.source->X()
                                                                              : spawn.x));
                         const int z = static_cast<int>(std::floor(origin     ? origin->z
                                                                   : c.source ? c.source->Z()
                                                                              : spawn.z));
                         c.Say("Searching for " + name + " ...");
                         search.Start(id, structure ? FindStructure(terrain, name, x, z)
                                                    : FindBiome(terrain, c["biome"].index, name, x, z));
                     });
    }
}
