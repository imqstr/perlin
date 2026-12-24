#include "server/commands/CommandRegistry.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "plugin/PluginHost.hpp"
#include "server/commands/Console.hpp"
#include "util/Strings.hpp"

#include <utility>

namespace perlin::server {
    void CommandCtx::Say(const std::string& text) const {
        if (source)
            source->SendRaw(text);
        else
            console.Say(text);
    }

    CommandRegistry::CommandRegistry(const CommandScope& scope, Console& console, PluginHost& host,
                                     PluginEvents& events)
        : scope(scope), console(console), host(host), events(events) {}

    void CommandRegistry::Add(std::vector<const char*> names, const char* description, bool operatorOnly,
                              const std::vector<std::string>& overloads,
                              std::function<void(CommandCtx&)> handler) {
        CommandDef def;
        def.description = description;
        def.operatorOnly = operatorOnly;
        def.handler = std::move(handler);
        for (const std::string& notation : overloads) {
            OverloadSpec spec;
            std::string error;
            if (ParseOverload(notation, spec, &error))
                def.overloads.push_back(std::move(spec));
            else
                LogError("perlite", "command {}: bad overload \"{}\": {}", names.front(), notation, error);
        }
        for (const char* name : names) {
            def.name = name;
            commands[name] = def;
        }
    }

    void CommandRegistry::AddForPlugin(const std::string& plugin, const std::string& name,
                                       const std::string& description) {
        CommandDef def;
        def.name = str::Lower(name);
        def.description = description;
        def.plugin = plugin;
        commands[def.name] = std::move(def);
    }

    void CommandRegistry::RemoveForPlugin(const std::string& plugin, const std::string& name) {
        const auto it = commands.find(str::Lower(name));
        if (it != commands.end() && it->second.plugin == plugin)
            commands.erase(it);
    }

    void CommandRegistry::RunElevated(Session* from, const std::string& line, bool allowed) {
        const bool before = std::exchange(elevated, elevated || allowed);
        Run(from, line);
        elevated = before;
    }

    void CommandRegistry::Run(Session* from, const std::string& line) {
        std::string amended = line;
        if (events.ServerCommand(from, amended))
            return;
        std::string text = str::Trim(amended);
        if (text.starts_with('/'))
            text.erase(0, 1);
        if (text.empty())
            return;
        // The console sees what a player's command did.
        CommandCtx context{.source = from, .console = console};
        const auto fail = [&](const std::string& message) {
            context.Fail(message);
            if (from)
                console.Say("[" + from->Name() + ": " + message + "]");
        };
        const size_t space = text.find(' ');
        const std::string name = str::Lower(text.substr(0, space));
        const std::string args = space == std::string::npos ? "" : str::Trim(text.substr(space + 1));
        const auto it = commands.find(name);
        if (it == commands.end() || (it->second.operatorOnly && from && !from->Operator() && !elevated)) {
            fail("Unknown or incomplete command, see below for error");
            fail("/" + name + "<--[HERE]");
            return;
        }
        const CommandDef& def = it->second;
        if (!def.plugin.empty()) {
            host.DispatchCommand(def.plugin, from ? from->Id() : 0, name, args);
            return;
        }
        MatchResult match = MatchCommand(scope, from, name, def.overloads, args);
        if (!match.ok) {
            fail(match.error);
            if (!match.context.empty())
                fail(match.context);
            return;
        }
        context.raw = args;
        context.overload = match.overload;
        context.values = std::move(match.values);
        def.handler(context);
    }
}
