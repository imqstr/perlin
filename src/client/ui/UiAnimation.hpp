#pragma once

#include "client/ui/HudData.hpp"

#include <chrono>
#include <unordered_map>

namespace perlin::ui {
    using AnimationCache = std::unordered_map<std::string, json::Value>;

    inline json::Value ResolveAnimation(jsonui::engine::UiLibrary& library, AnimationCache& cache,
                                        const std::string& ref, const std::string& ns) {
        std::string full = ref;
        if (full.starts_with('@'))
            full.erase(0, 1);
        if (!full.contains('.'))
            full = ns + "." + full;
        if (auto cached = cache.find(full); cached != cache.end())
            return cached->second;
        BuildReport report;
        json::Value props = json::Value::MakeObject();
        if (auto node = BuildTree(library, full, EngineRootVariables(), report))
            props = node->props;
        cache.emplace(full, props);
        return props;
    }

    struct ContainerAnimations {
        using Clock = std::chrono::steady_clock;
        AnimHost host;
        AnimationCache definitions;

        void Bind(UiServices& services, jsonui::engine::UiLibrary& library) {
            services.anim = &host;
            services.animDef = [this, &library](const std::string& ref, const std::string& ns) {
                return ResolveAnimation(library, definitions, ref, ns);
            };
        }

        bool Active() const {
            // The engine also marks screen.entrance_push as activity on a static tree.
            return host.animating && !host.recs.empty();
        }

        bool NeedsFrame(Clock::time_point now = Clock::now()) const {
            return Active() && now - last >= std::chrono::duration<double>(1.0 / 60.0);
        }

        // Opens the screen again on a layout that is kept.
        void Restart(Clock::time_point now = Clock::now()) {
            Sample(now);
            host.Reopen();
        }

        void Sample(Clock::time_point now = Clock::now()) {
            last = now;
            host.now = std::chrono::duration<double>(now.time_since_epoch()).count();
        }

    private:
        Clock::time_point last{};
    };
}
