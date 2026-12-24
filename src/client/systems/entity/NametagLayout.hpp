#pragma once
#include "client/systems/gfx/RenderContext.hpp"
#include <string>
#include <vector>

namespace perlin::entity {
    struct NametagLayout {
        struct Key {
            uint32_t version, revision;
            bool javaMetrics, background, shadow;
            bool operator==(const Key&) const = default;
        };
        Key key{};
        std::string text, badge;
        std::vector<UiVertex> bgV, glyphV, badgeV;
        MeshSphere bgSphere, glyphSphere, badgeSphere;

        bool Matches(Key current, const std::string& label, const std::string& name) const {
            return !text.empty() && key == current && text == label && badge == name;
        }

        static constexpr float TextOpacity(bool sneaking, bool java, bool seeThrough) {
            return seeThrough || (sneaking && java) ? 32.0f / 255.0f : sneaking ? 127.0f / 255.0f : 1.0f;
        }
    };
}
