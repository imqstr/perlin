#pragma once
#include "client/ui/Scene.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

namespace perlin::mods {
    inline bool showPluginStats = false;

    struct MovementOverride {
        float gravity = 1, jump = 1, speed = 1;
        bool noClip = false;
        bool operator==(const MovementOverride&) const = default;
    };

    struct WidgetOverride {
        std::string theme, id;
        bool hidden = false;
        float dx = 0, dy = 0;
        std::string text;
        bool operator==(const WidgetOverride&) const = default;
    };

    inline constexpr std::array<std::string_view, 21> kSceneThemes = {
        "none",      "title",    "list",  "options", "keybinds",   "menu",    "pause",
        "inventory", "creative", "chest", "death",   "disconnect", "loading", "download",
        "credits",   "bed",      "form",  "hud",     "replay",     "plugin",  "server"};
    static_assert(kSceneThemes.size() == static_cast<size_t>(ui::Theme::Server) + 1);

    struct WidgetOverrides {
        using Rules = std::vector<WidgetOverride>;
        std::map<std::string, Rules> owners;

        void Apply(ui::Scene& scene) const {
            auto theme = kSceneThemes[static_cast<size_t>(scene.theme)];
            auto apply = [&](auto& self, std::vector<ui::SceneNode>& nodes) -> void {
                std::erase_if(nodes, [&](ui::SceneNode& node) {
                    if (!node.id.empty()) {
                        for (const auto& [plugin, rules] : owners)
                            for (const auto& patch : rules) {
                                if (patch.id != node.id || (patch.theme != "*" && patch.theme != theme))
                                    continue;
                                if (patch.hidden)
                                    return true;
                                node.x += patch.dx;
                                node.y += patch.dy;
                                if (!patch.text.empty() &&
                                    (node.kind == ui::SceneNode::Text || node.kind == ui::SceneNode::Label)) {
                                    node.runs.resize(1);
                                    node.runs[0].text = patch.text;
                                    node.runs[0].colored.clear();
                                }
                            }
                    }
                    if (!node.children.empty())
                        self(self, node.children);
                    return false;
                });
            };
            apply(apply, scene.nodes);
            for (auto& [key, nodes] : scene.lists)
                apply(apply, nodes);
        }
    };

    class PresentationOverrides {
    public:
        static PresentationOverrides& Get() {
            static PresentationOverrides state;
            return state;
        }

        void SetWidgets(const std::string& owner, WidgetOverrides::Rules rules) {
            std::lock_guard lock(mutex);
            auto it = widgets.owners.find(owner);
            if (rules.empty()) {
                if (!widgets.owners.erase(owner))
                    return;
            } else {
                if (it != widgets.owners.end() && it->second == rules)
                    return;
                widgets.owners[owner] = std::move(rules);
            }
            published = widgets.owners.empty() ? nullptr : std::make_shared<const WidgetOverrides>(widgets);
            revision.fetch_add(1, std::memory_order_release);
        }

        uint64_t Revision() const {
            return revision.load(std::memory_order_acquire);
        }

        std::shared_ptr<const WidgetOverrides> Widgets() const {
            std::lock_guard lock(mutex);
            return published;
        }

        void SetMovement(const std::string& owner, MovementOverride profile, bool enabled) {
            std::lock_guard lock(mutex);
            if (enabled)
                movement[owner] = profile;
            else
                movement.erase(owner);
            hasMovement.store(!movement.empty(), std::memory_order_release);
        }

        template <class Input, class Attributes>
        void ApplyMovement(Input& input, Attributes& attributes) const {
            if (!hasMovement.load(std::memory_order_acquire))
                return;
            std::lock_guard lock(mutex);
            if (movement.empty())
                return;
            auto& profile = movement.begin()->second;
            input.gravityScale = profile.gravity;
            input.jumpScale = profile.jump;
            input.noClip |= profile.noClip && input.flying;
            attributes.speed *= profile.speed;
        }

    private:
        mutable std::mutex mutex;
        std::map<std::string, MovementOverride> movement;
        WidgetOverrides widgets;
        std::shared_ptr<const WidgetOverrides> published;
        std::atomic<uint64_t> revision{0};
        std::atomic<bool> hasMovement{false};
    };
}
