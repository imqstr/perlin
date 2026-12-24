#include "plugin/api/Ops.hpp"

#include "plugin/PluginRecipes.hpp"
#include "plugin/WorldApiPolicy.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>

namespace perlin::server::api {
    using abi::Op;

    void AddRecipeOps(Ops& ops, PluginRecipes& recipes, const PlayerList& players) {
        ops.Handle<Op::ServerRecipeRegister>(
            [&](PluginCall& c, const abi::ServerRecipeSpec& r) -> Result<uint32_t> {
                if (players.Connections() > 0)
                    return Fail(Status::Unavailable);
                if (!worldapi::ContentId(r.id) || r.count == 0 || r.count > 64 || r.ingredients.empty() ||
                    r.ingredients.size() > 9 || (r.width == 0) != (r.height == 0) || r.width > 3 ||
                    r.height > 3 || (r.width && r.width * r.height != r.ingredients.size()) ||
                    recipes.All().size() >= 256)
                    return Fail(Status::BadArguments);
                if (recipes.All().contains(r.id))
                    return Fail(Status::Failed);
                CraftRecipe recipe;
                recipe.identifier = r.id;
                recipe.shaped = r.width != 0;
                recipe.width = r.width;
                recipe.height = r.height;
                auto& catalog = BlockCatalog::Instance();
                auto* output = catalog.ItemByName(FullName(r.output));
                if (!output || r.count > uint32_t(output->maxStack > 0 ? output->maxStack : 64))
                    return Fail(Status::BadArguments);
                recipe.output = output->name;
                recipe.outputId = output->networkId;
                recipe.outputCount = r.count;
                for (const auto& in : r.ingredients) {
                    if (in.empty()) {
                        if (!recipe.shaped)
                            return Fail(Status::BadArguments);
                        recipe.input.push_back({"", 1});
                        continue;
                    }
                    auto* item = catalog.ItemByName(FullName(in));
                    if (!item)
                        return Fail(Status::BadArguments);
                    auto name = item->name;
                    if (name.starts_with("minecraft:"))
                        name.erase(0, 10);
                    else
                        return Fail(Status::BadArguments);
                    recipe.input.push_back({name, 1});
                }
                if (std::ranges::none_of(recipe.input, [](const auto& in) {
                        return !in.item.empty();
                    }))
                    return Fail(Status::BadArguments);
                if (recipe.output.starts_with("minecraft:"))
                    recipe.output.erase(0, 10);
                else
                    return Fail(Status::BadArguments);
                const uint32_t id = recipes.Add(c.plugin, r, std::move(recipe));
                if (!id)
                    return Fail(Status::Failed);
                return id;
            });
        ops.Handle<Op::ServerRecipeList>([&](PluginCall& c) -> Result<abi::ServerRecipeListResponse> {
            abi::ServerRecipeListResponse out;
            for (const auto& [_, r] : recipes.All())
                if (r.first == c.plugin)
                    out.recipes.push_back(r.second);
            return out;
        });
        ops.Handle<Op::ServerRecipeRemove>(
            [&](PluginCall& c, const abi::ServerRecipeRemoveRequest& r) -> Result<void> {
                if (players.Connections() > 0)
                    return Fail(Status::Unavailable);
                const auto it = recipes.All().find(r.id);
                if (it == recipes.All().end() || it->second.first != c.plugin)
                    return Fail(Status::NotFound);
                if (!recipes.Remove(r.id))
                    return Fail(Status::Failed);
                return {};
            });
    }
}
