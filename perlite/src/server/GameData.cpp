#include "server/GameData.hpp"

#include "protocol/Packets.hpp"
#include "server/vanilla/BedrockData.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/mob/VanillaEntities.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/VoxelShapes.hpp"
#include "world/loot/Loot.hpp"
#include "util/Log.hpp"

#include <filesystem>
#include <mutex>
#include <utility>
#include <vector>

namespace perlin::server {
    namespace {
        void LoadBlocks(BlockCatalog& catalog, const std::string& dir) {
            const std::string states = BlockCatalog::FindFile(dir, "block_states.json");
            const std::string names = BlockCatalog::FindFile(dir, "block_destroy.tsv");
            const std::string extra = BlockCatalog::FindFile(dir, "extra_items.txt");
            std::string error;
            if (!states.empty() && catalog.Load(states, names, error, extra)) {
                Log("perlite", "Block data: {} states, {} items", catalog.StateCount(),
                    catalog.Items().size());
                return;
            }
            catalog.LoadBuiltin();
            LogWarn(
                "perlite",
                "block data not found{}: using the built-in list of {} blocks; set block_data_dir to a folder with block_states.json and block_destroy.tsv",
                error.empty() ? std::string() : " (" + error + ")", catalog.Items().size());
        }

        bool LoadVanillaData(BedrockData& vanilla, const std::string& dataDir) {
            const std::filesystem::path dir = BedrockData::Find(dataDir);
            std::string error;
            if (!dir.empty()) {
                if (vanilla.Load(dir, error)) {
                    return true;
                }
                LogWarn("perlite", "Vanilla item data in {} is unusable ({}): using the built-in copy",
                        dir.string(), error);
            }
            if (vanilla.LoadBuiltin(error)) {
                return true;
            }
            LogWarn(
                "perlite",
                "Vanilla item data not found ({}): Bedrock clients will not be able to join; set PERLITE_BEDROCK_DATA to the data/bedrock folder",
                error);
            return false;
        }

        void UseVanillaItems(BlockCatalog& catalog, const BedrockData& vanilla) {
            std::vector<CatalogItem> items;
            items.reserve(vanilla.Items().size());
            for (const VanillaItem& v : vanilla.Items()) {
                items.push_back({.name = v.name,
                                 .networkId = v.networkId,
                                 .version = v.version,
                                 .componentBased = v.componentBased,
                                 .maxStack = v.maxStack,
                                 .maxDurability = v.maxDurability});
            }
            catalog.UseVanillaItems(items);
            Log("perlite", "Vanilla data: {} items, {} data-driven blocks", catalog.Items().size(),
                vanilla.BlockProperties().size());
        }
    }

    void LoadGameData(const std::string& blockDataDir) {
        // A client prepares the data on one thread and may start a world on another meanwhile.
        static std::mutex loading;
        static std::string loadedFrom;
        const std::string source = BlockCatalog::FindFile(blockDataDir, "block_states.json") + "|" +
                                   BedrockData::Find(blockDataDir).string();
        std::lock_guard lock(loading);
        if (loadedFrom == source) {
            return;
        }
        BlockCatalog& catalog = BlockCatalog::Instance();
        BedrockData& vanilla = BedrockData::Instance();
        LoadBlocks(catalog, blockDataDir);
        if (LoadVanillaData(vanilla, blockDataDir)) {
            UseVanillaItems(catalog, vanilla);
        }
        VanillaEntities& mobs = VanillaEntities::Instance();
        mobs.LoadBuiltin();
        MobRegistry::Instance().ApplyVanilla(mobs);
        VoxelShapes::Instance().LoadBuiltin();
        Recipes::Instance().Load();
        loadedFrom = source;
    }

    void ResetGameContent() {
        MobRegistry& mobs = MobRegistry::Instance();
        mobs.ClearContent();
        mobs.ApplyVanilla(VanillaEntities::Instance());
        LootTables::Instance().ResetOverrides();
        BlockCatalog::Instance().ClearContentAliases();
    }
}
