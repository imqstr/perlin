#include "plugin/api/Ops.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/commands/CommandRegistry.hpp"
#include "server/commands/Console.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server::api {
    using abi::Op;

    void AddCommandOps(Ops& ops, CommandRegistry& commands, Console& console, const PlayerList& players) {
        ops.Handle<Op::CommandRegister>(
            [&](PluginCall& c, const abi::CommandRegisterRequest& r) -> Result<void> {
                const std::string name = r.name.starts_with('/') ? r.name.substr(1) : r.name;
                if (name.empty())
                    return Fail(Status::BadArguments);
                commands.AddForPlugin(c.plugin, name, r.description);
                return {};
            });
        ops.Handle<Op::CommandUnregister>([&](PluginCall& c, const abi::CommandUnregisterRequest& r) {
            commands.RemoveForPlugin(c.plugin, r.name);
        });
        ops.Handle<Op::PlayerRunCommand>(
            [&](PluginCall&, const abi::PlayerRunCommandRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                commands.Run(s, r.line);
                return {};
            });
        ops.Handle<Op::RunCommand>(
            [&](PluginCall& c, const abi::RunCommandRequest& r) -> Result<abi::RestText> {
                Log("perlite", "[{}] ran /{}", c.plugin, r.line);
                abi::RestText out;
                out.value = console.Collect([&] {
                    commands.Run(nullptr, r.line);
                });
                return out;
            });
    }
}
