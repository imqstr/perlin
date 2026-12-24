#pragma once

#include <algorithm>
#include <array>

namespace perlin::physics {
    inline constexpr float kChestLidStep = 0.1f;

    // How a version moves the lid of a shulker box.
    struct ShulkerLidRules {
        // The part of the way that it moves in one tick.
        float step = 0.1f;
        // Slows down before it stops.
        bool eases = false;
        // The solid box follows one tick behind the lid.
        bool boxTrails = false;
    };

    inline constexpr ShulkerLidRules bedrockShulkerLid{.step = 0.05f, .eases = true, .boxTrails = true};

    inline float EasedLid(float progress) {
        const float left = 1.0f - progress;
        return 1.0f - left * left * left;
    }

    // The way of a lid from closed (0) to open (1), at the last two ticks.
    struct Lid {
        bool open = false;
        float before = 0, progress = 0;

        void tick(float step) {
            before = progress;
            progress = open ? std::min(1.0f, progress + step) : std::max(0.0f, progress - step);
        }
        bool closed() const {
            return before == 0 && progress == 0;
        }
        float at(float partialTick) const {
            return (progress - before) * partialTick + before;
        }
    };

    // A shulker box that is not closed. Its lid is as solid as the block.
    struct ShulkerLid {
        std::array<int, 3> cell{};
        // 0 down, 1 up, 2 north, 3 south, 4 west, 5 east.
        int face = 1;
        float before = 0, progress = 0;
        // How far the lid sticks out of the block.
        float reach = 0;
    };

    inline ShulkerLid OpenShulkerLid(std::array<int, 3> cell, int face, const Lid& lid,
                                     const ShulkerLidRules& rules) {
        const float way = rules.boxTrails ? lid.before : lid.progress;
        return {cell, face, lid.before, lid.progress, (rules.eases ? EasedLid(way) : way) * 0.5f};
    }
}
