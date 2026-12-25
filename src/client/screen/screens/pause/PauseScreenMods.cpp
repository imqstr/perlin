#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/systems/bindings/KeyMapping.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/screen/PauseNavigation.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/ui/ModCardLayout.hpp"
#include "util/Paths.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::screen {
    namespace {
        std::string ModBadge(const mods::ModInfo& info, int& color) {
            std::string_view state = info.state;
            if (info.needsApproval)
                state = "approval";
            else if (!info.enabled)
                state = "disabled";
            if (state == "running") {
                color = ui::mod_badge::kRunning;
                return i18n::TrOr("perlin.mods.running", "Running");
            }
            if (state == "disabled") {
                color = ui::mod_badge::kDisabled;
                return i18n::TrOr("perlin.mods.disabled", "Disabled");
            }
            if (state == "loading") {
                color = ui::mod_badge::kLoading;
                return i18n::TrOr("perlin.mods.loading", "Loading");
            }
            color = ui::mod_badge::kAttention;
            if (state == "singleplayer")
                return i18n::TrOr("perlin.mods.singleplayer", "Singleplayer");
            if (state == "unsupported target")
                return i18n::TrOr("perlin.mods.unsupported_target", "Unsupported target");
            if (state == "approval")
                return i18n::TrOr("perlin.mods.approval", "Needs approval");
            if (state == "unresponsive")
                return i18n::TrOr("perlin.mods.stuck", "Stuck");
            return i18n::TrOr("perlin.mods.error", "Error");
        }

        void RefreshModTiming(PauseScreen::PackMenu& packUi, const mods::ModInfo& info,
                              PauseScreen::TimePoint now) {
            constexpr auto refreshInterval = std::chrono::seconds(1);
            if (packUi.modTimingName != info.name || now - packUi.modTimingAt >= refreshInterval) {
                packUi.modTimingName = info.name;
                packUi.modTimingAt = now;
                packUi.modTimingText.clear();
                if (info.observedEvents) {
                    char timing[180];
                    std::snprintf(
                        timing, sizeof timing,
                        "\n\nPerformance (host wait): %llu events\nLast %.3f ms | Average %.3f ms | Peak %.3f ms",
                        static_cast<unsigned long long>(info.observedEvents), info.lastEventMs,
                        info.averageEventMs, info.peakEventMs);
                    packUi.modTimingText = timing;
                }
            }
        }

        void AppendRequestedPermissions(std::string& body, const mods::ModInfo& info) {
            if (info.requested) {
                std::string asks;
                const auto add = [&](abi::Permission p, const char* text) {
                    if (info.requested & static_cast<uint32_t>(p))
                        asks += std::string(asks.empty() ? "" : ", ") + text;
                };
                add(abi::Permission::Network, "use the internet");
                add(abi::Permission::Files, "copy, move and download files");
                add(abi::Permission::Control, "act for you (chat, commands, movement, options)");
                add(abi::Permission::Packets, "send raw game packets");
                add(abi::Permission::Native, "read the game window and graphics-device handles");
                add(abi::Permission::Microphone, "listen to your microphone");
                add(abi::Permission::Clipboard, "read your clipboard");
                add(abi::Permission::Sockets, "keep connections to other computers open");
                add(abi::Permission::Window, "change the game window");
                add(abi::Permission::Gpu, "draw with its own shaders");
                body += "\n\n" + std::string(info.needsApproval ? "This mod asks to: " : "Allowed to: ") +
                        asks + ".";
                if (info.needsApproval)
                    body += " It stays off until you press Allow & Enable.";
            }
        }

        void AppendModFile(std::string& body, const mods::ModInfo& info) {
            const char* architecture = "";
            if (!info.arch.empty())
                architecture = info.arch == "wasm64" ? ", 64-bit" : ", 32-bit";
            body += "\n\n" + i18n::TrOr("perlin.mods.file", "File") + ": " + info.name + "/" +
                    std::filesystem::path(info.path).filename().string() + " (" + std::to_string(info.size) +
                    " bytes" + architecture + ")";
        }

        void AppendModList(std::string& body, const char* key, const char* fallback,
                           const std::vector<std::string>& values) {
            if (values.empty())
                return;
            body += "\n" + i18n::TrOr(key, fallback) + ": ";
            for (size_t i = 0; i < values.size(); ++i)
                body += (i ? ", " : "") + values[i];
        }

        void AppendModBindings(std::string& body, const mods::ModInfo& info,
                               const mods::ModManager& manager) {
            std::string commandsText;
            for (const mods::PluginCommand& command : manager.Commands())
                if (command.plugin == info.name)
                    commandsText += (commandsText.empty() ? "/" : ", /") + command.name;
            if (!commandsText.empty())
                body += "\n" + i18n::TrOr("perlin.mods.commands", "Commands") + ": " + commandsText;
            std::string keysText;
            for (const mods::PluginKey& key : manager.Keys()) {
                if (key.plugin != info.name)
                    continue;
                const std::string binding = Binding::Parse(key.binding).Serialize();
                const auto separator = binding.rfind('.');
                const size_t start = separator == std::string::npos ? 0 : separator + 1;
                keysText += (keysText.empty() ? "" : ", ") + key.label + " [" + binding.substr(start) + "]";
            }
            if (!keysText.empty())
                body += "\n" + i18n::TrOr("perlin.mods.keys", "Keys") + ": " + keysText;
        }

        void FillModDetail(ui::ModDetail& detail, const mods::ModInfo& info, const ui::ModEntry& entry,
                           const mods::ModManager& manager, PauseScreen::PackMenu& packUi,
                           PauseScreen::TimePoint now) {
            detail.valid = true;
            detail.name = entry.name;
            detail.badge = entry.badge;
            detail.badgeColor = entry.badgeColor;
            detail.icon = entry.icon;
            detail.version = info.version.empty() ? std::string() : "v" + info.version;
            detail.author =
                info.author.empty() ? std::string() : i18n::TrOr("perlin.mods.by", "By ") + info.author;
            detail.toggleEnabled = info.enabled;
            if (info.enabled)
                detail.toggleLabel = i18n::TrOr("perlin.mods.disable", "Disable");
            else if (info.needsApproval)
                detail.toggleLabel = i18n::TrOr("perlin.mods.allow", "Allow & Enable");
            else
                detail.toggleLabel = i18n::TrOr("perlin.mods.enable", "Enable");
            detail.reloadLabel = i18n::TrOr("perlin.mods.reload", "Reload");
            detail.hasSettings = info.hasSettings && info.enabled;
            detail.settingsLabel = i18n::TrOr("perlin.mods.settings", "Settings");
            std::string body = info.description.empty()
                                   ? i18n::TrOr("perlin.mods.noDescription", "A WebAssembly mod.")
                                   : info.description;
            AppendRequestedPermissions(detail.permissions, info);
            AppendModList(detail.permissions, "perlin.mods.permissions", "Permissions", info.permissions);
            detail.permissions.erase(0, detail.permissions.find_first_not_of("\n"));
            if (!info.error.empty())
                body += "\n\n" + i18n::TrOr("perlin.mods.errorLabel", "Error") + ": " + info.error;
            AppendModFile(body, info);
            AppendModList(body, "perlin.mods.hooks", "Hooks", info.hooks);
            AppendModList(body, "perlin.mods.permissions", "Permissions", info.permissions);
            AppendModBindings(body, info, manager);
            body += "\n" + i18n::TrOr("perlin.mods.loads", "Loads") + ": " + std::to_string(info.loads);
            RefreshModTiming(packUi, info, now);
            body += packUi.modTimingText;
            if (!info.website.empty())
                body += "\n\n" + info.website;
            detail.body = body;
        }
    }

    void PauseScreen::UpdateModsPage(PauseFrame& f, const PackMenuInput& in) {
        auto& assets = services.uiAssets;
        const auto now = f.now;
        auto& manager = services.manager;
        const std::vector<mods::ModInfo> all = manager.List();
        if (packUi.modIconStamp.find("*default") == packUi.modIconStamp.end()) {
            packUi.modIconStamp["*default"] = "1";
            Texture t;
            t.width = t.height = 16;
            const auto pixels = ui::DefaultModIcon();
            t.pixels.assign(pixels.begin(), pixels.end());
            assets.SetHead("mod:default", t);
        }
        auto& browser = packUi.browser;
        const std::string needle = str::Lower(packUi.modSearch);
        std::vector<const mods::ModInfo*> shown;
        for (const mods::ModInfo& info : all) {
            if (browser.filter && info.enabled != (browser.filter == 1))
                continue;
            if (!needle.empty() && !str::Lower(info.displayName).contains(needle) &&
                !str::Lower(info.name).contains(needle) && !str::Lower(info.description).contains(needle)) {
                bool match = str::Lower(info.author + " " + info.version + " " + info.state).contains(needle);
                if (!match && info.hasSettings)
                    for (const auto& def : manager.Settings(info.name))
                        if (str::Lower(def.label + " " + def.id + " " + def.description).contains(needle)) {
                            match = true;
                            break;
                        }
                if (!match)
                    continue;
            }
            shown.push_back(&info);
        }
        {
            const auto& favorites = services.options.favoriteMods;
            auto pinned = [&](const auto* m) {
                return std::ranges::find(favorites, m->name) != favorites.end();
            };
            auto name = [](const auto* m) {
                return str::Lower(m->displayName.empty() ? m->name : m->displayName);
            };
            std::stable_sort(shown.begin(), shown.end(), [&](auto* a, auto* b) {
                return mod_panel::Before(browser.sort, pinned(a), pinned(b), a->enabled, b->enabled, name(a),
                                         name(b));
            });
        }
        // Check file changes periodically, never stat every icon on every rendered frame.
        const bool checkIcons = now - packUi.modIconCheck >= std::chrono::seconds(1);
        if (checkIcons)
            packUi.modIconCheck = now;
        const auto iconFor = [&](const mods::ModInfo& info) {
            if (info.iconPath.empty())
                return std::string("mchead:mod:default");
            if (!checkIcons && packUi.modIconStamp.contains("mod:" + info.name) &&
                assets.HasHead("mod:" + info.name))
                return "mchead:mod:" + info.name;
            std::error_code error;
            const std::string stamp = std::to_string(static_cast<long long>(
                std::filesystem::last_write_time(info.iconPath, error).time_since_epoch().count()));
            std::string& seen = packUi.modIconStamp["mod:" + info.name];
            if (seen != stamp || !assets.HasHead("mod:" + info.name)) {
                seen = stamp;
                Texture t;
                if (LoadTexture(info.iconPath, t))
                    assets.SetHead("mod:" + info.name, t);
            }
            if (!assets.HasHead("mod:" + info.name))
                return std::string("mchead:mod:default");
            return "mchead:mod:" + info.name;
        };
        int selectedIndex = -1;
        for (size_t i = 0; i < shown.size(); i++)
            if (shown[i]->name == packUi.modSelected)
                selectedIndex = static_cast<int>(i);
        if (selectedIndex < 0 && !shown.empty()) {
            browser.Dismiss();
            packUi.modDetailScroll = 0;
            selectedIndex = 0;
            packUi.modSelected = shown[0]->name;
        }
        std::vector<ui::ModEntry> entries;
        for (const mods::ModInfo* info : shown) {
            ui::ModEntry entry;
            entry.name = info->displayName.empty() ? info->name : info->displayName;
            entry.desc = info->description.empty()
                             ? i18n::TrOr("perlin.mods.noDescription", "A WebAssembly mod.")
                             : info->description;
            entry.badge = ModBadge(*info, entry.badgeColor);
            entry.icon = iconFor(*info);
            entries.push_back(entry);
        }
        ui::ModDetail detail;
        if (selectedIndex >= 0) {
            const mods::ModInfo& info = *shown[static_cast<size_t>(selectedIndex)];
            FillModDetail(detail, info, entries[static_cast<size_t>(selectedIndex)], manager, packUi, now);
        }
        UpdateModPanel(f, in, shown, entries, selectedIndex, detail);
    }

}
