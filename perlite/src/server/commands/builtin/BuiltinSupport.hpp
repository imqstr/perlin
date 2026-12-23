#pragma once

#include "server/commands/Commands.hpp"
#include "util/Json.hpp"
#include "common/Log.hpp"
#include "server/Server.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "protocol/Packets.hpp"
#include "util/Strings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace perlin::server {
    struct Server::CommandRegistrar {
        std::function<void(Session*, const std::string&)> say;
        std::function<void(Session*, const std::string&)> fail;
        std::function<void(std::vector<const char*>, const char*, bool, std::vector<std::string>,
                           std::function<void(CommandCtx&)>)>
            add;
    };

    namespace detail {

        inline std::string Fixed(double v) {
            char buf[48];
            std::snprintf(buf, sizeof buf, "%.2f", v);
            return buf;
        }

        inline const char* ModeName(int mode) {
            switch (mode) {
            case 1:
                return "Creative Mode";
            case 2:
                return "Adventure Mode";
            case 6:
                return "Spectator Mode";
            default:
                return "Survival Mode";
            }
        }

        inline const char* DifficultyName(int d) {
            switch (d) {
            case 0:
                return "Peaceful";
            case 2:
                return "Normal";
            case 3:
                return "Hard";
            default:
                return "Easy";
            }
        }

        inline void CollectText(json::View v, std::string& out) {
            if (v.isNumber()) {
                out += std::to_string(v.int64());
            }
            out += v.str();
            out += v["text"].str(v["translate"].str());
            for (json::View e : v.items()) {
                CollectText(e, out);
            }
            for (json::View e : v["extra"].items()) {
                CollectText(e, out);
            }
        }

        inline std::string PlainText(const std::string& raw) {
            const std::string t = str::Trim(raw);
            if (t.empty() || (t[0] != '{' && t[0] != '[' && t[0] != '"'))
                return t;
            const auto document = json::Document::Parse(t);
            const json::View v = json::Root(document);
            if (!document)
                return t;
            std::string out;
            CollectText(v, out);
            return out;
        }

        inline std::string BlockPosText(int x, int y, int z) {
            return std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z);
        }

    }
    using namespace detail;
}
