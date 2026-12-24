#include "world/level/block/BlockData.hpp"

#include "util/Log.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "world/level/block/Harvest.hpp"

#include <mutex>

namespace perlin {
    void LoadBlockData() {
        static std::once_flag once;
        std::call_once(once, [] {
            const std::string versions = resources::ReadText(resources::path::kBlockVersions);
            if (BlockRegistry::Instance().Load(resources::ReadText(resources::path::kBlockStates),
                                               versions)) {
                BlockPalette::Instance().LoadVersions(versions);
            } else {
                Log("blocks", "the bundled block states cannot be read");
            }
            blocks::LoadHarvest(resources::ReadText(resources::path::kBlockDestroy));
        });
    }
}
