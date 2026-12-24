#include "server/GameData.hpp"

#include "server/vanilla/BedrockData.hpp"
#include "util/Log.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/mob/VanillaEntities.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/VoxelShapes.hpp"
#include "world/loot/Loot.hpp"

#include <mutex>

namespace perlin::server {
    bool LoadGameData(const std::string& blockDataDir, std::string& error) {
        // A client prepares the data on one thread and may start a world on another meanwhile.
        static std::mutex loading;
        static bool loaded = false;
        std::lock_guard lock(loading);
        if (loaded) {
            return true;
        }
        BlockCatalog& catalog = BlockCatalog::Instance();
        if (!catalog.Load(blockDataDir, error)) {
            return false;
        }
        Log("perlite", "Game data: {} block states, {} items, {} data-driven blocks",
            BlockRegistry::Instance().Vanilla().size(), catalog.Items().size(),
            BedrockData::Instance().BlockProperties().size());
        VanillaEntities& mobs = VanillaEntities::Instance();
        mobs.LoadBuiltin();
        MobRegistry::Instance().ApplyVanilla(mobs);
        VoxelShapes::Instance().LoadBuiltin();
        Recipes::Instance().Load();
        loaded = true;
        return true;
    }

    void ResetGameContent() {
        MobRegistry& mobs = MobRegistry::Instance();
        mobs.ClearContent();
        mobs.ApplyVanilla(VanillaEntities::Instance());
        LootTables::Instance().ResetOverrides();
        BlockCatalog::Instance().ClearContentAliases();
    }
}
