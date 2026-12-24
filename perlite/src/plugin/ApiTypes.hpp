#pragma once
#include "plugin/PluginApi.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <expected>
#include <optional>
#include <string>

// Between the server's values and those of the plugin API.
namespace perlin::server::api {
    using abi::Status;
    template <class T> using Result = abi::host::Result<T>;

    inline std::unexpected<Status> Fail(Status status) {
        return std::unexpected(status);
    }

    // Names without a namespace are the game's own.
    std::string FullName(const std::string& name);
    std::string NumberText(double value);
    std::string StateText(const StateValue& v);
    StateValue ParseState(const std::string& s);
    abi::ServerItem ItemOf(const ItemStack& s);
    // Nothing for an item that does not exist.
    std::optional<ItemStack> StackOf(const abi::ServerItem& item);
    abi::ServerEntity EntityOf(const Mob& m, int dimension = kOverworld);
    abi::BlockInfo InfoOf(uint16_t block);
}
