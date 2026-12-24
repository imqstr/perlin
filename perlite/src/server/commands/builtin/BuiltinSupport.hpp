#pragma once

#include "util/Json.hpp"
#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/Config.hpp"
#include "server/commands/builtin/Builtins.hpp"
#include "server/player/PlayerList.hpp"
#include "util/Strings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace perlin::server {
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
