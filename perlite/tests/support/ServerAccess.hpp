#pragma once
#include "server/Server.hpp"

#include "world/level/block/BlockCatalog.hpp"

#include <expected>
#include <string>
#include <type_traits>

// Short ways for the tests to change a server and to call what plugins call.
namespace perlin::server::testaccess {
    template <abi::Op O>
    using Answer = std::conditional_t<std::is_same_v<typename abi::OpSpec<O>::Response, abi::Nothing>, void,
                                      typename abi::OpSpec<O>::Response>;

    // Calls an operation as a plugin does, through its bytes.
    template <abi::Op O>
    std::expected<Answer<O>, abi::Status> Call(Server& server, PluginCall& plugin,
                                               const typename abi::OpSpec<O>::Request& request = {}) {
        abi::Writer in, out;
        if constexpr (!std::is_same_v<typename abi::OpSpec<O>::Request, abi::Nothing>)
            in.write(request);
        const abi::Status status =
            server.plugins.Ops().Call(plugin, static_cast<uint32_t>(O), {in.Data(), in.Size()}, out, ~0u);
        if (status != abi::Status::Ok)
            return std::unexpected(status);
        if constexpr (!std::is_void_v<Answer<O>>) {
            abi::Reader reader(out.Data(), out.Size());
            return reader.read<Answer<O>>();
        } else {
            return {};
        }
    }

    inline bool Put(Server& server, int x, int y, int z, const std::string& block) {
        static const std::string name = "test", path;
        PluginCall plugin{name, path};
        return Call<abi::Op::SetBlock>(server, plugin, {x, y, z, block}).has_value();
    }

    // Empty where no chunk is loaded.
    inline std::string NameAt(Server& server, int x, int y, int z) {
        const auto block = server.blocks.Read({kOverworld, x, y, z});
        return block ? BlockRegistry::Instance().Name(*block) : std::string();
    }

    // How many of the items did not fit.
    inline int Give(Server& server, uint64_t player, const std::string& item, int count) {
        Session* s = server.players.InWorld(player);
        const CatalogItem* def = BlockCatalog::Instance().ItemByName("minecraft:" + item);
        if (!s || !def)
            return -1;
        const int left = s->Inventory().Give(def->networkId, count);
        s->SendInventory();
        return left;
    }
}
