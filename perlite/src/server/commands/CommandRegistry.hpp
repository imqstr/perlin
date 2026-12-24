#pragma once
#include "server/commands/Commands.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace perlin::server {
    class PluginEvents;
    class PluginHost;

    struct CommandDef {
        std::string name;
        std::string description;
        std::vector<OverloadSpec> overloads;
        std::string plugin;
        bool operatorOnly = false;
        std::function<void(CommandCtx&)> handler;
    };

    // The commands of the server and of its plugins, by name.
    class CommandRegistry {
    public:
        CommandRegistry(const CommandScope& scope, Console& console, PluginHost& host, PluginEvents& events);

        void Add(std::vector<const char*> names, const char* description, bool operatorOnly,
                 const std::vector<std::string>& overloads, std::function<void(CommandCtx&)> handler);
        void AddForPlugin(const std::string& plugin, const std::string& name, const std::string& description);
        void RemoveForPlugin(const std::string& plugin, const std::string& name);

        // Runs a line for a player, or for the console.
        void Run(Session* from, const std::string& line);
        // Runs a line of /execute, which an operator may have started for another player.
        void RunElevated(Session* from, const std::string& line, bool allowed);

        const std::map<std::string, CommandDef>& All() const {
            return commands;
        }

    private:
        CommandScope scope;
        Console& console;
        PluginHost& host;
        PluginEvents& events;
        std::map<std::string, CommandDef> commands;
        bool elevated = false;
    };
}
