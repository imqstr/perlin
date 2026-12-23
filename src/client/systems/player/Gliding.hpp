#pragma once
#include <entt/entity/registry.hpp>

namespace perlin::movement {
    struct Gliding {
        int ticks = 0;
        bool lifting = false;

        // The key press that started the glide must not end it.
        bool hearsJump() const {
            return ticks > 10;
        }
    };

    enum class GlideRequest { Start, Stop };

    struct JumpInput {
        bool held = false, pressed = false;
    };

    struct ArmorFlyEnabled {};
    struct Climbing {};
    struct Flying {};
    struct Instabuild {};
    struct Passenger {};

    template <class Flag> void setFlag(entt::registry& actors, entt::entity actor, bool on) {
        if (on == actors.all_of<Flag>(actor)) {
            return;
        }
        if (on) {
            actors.emplace<Flag>(actor);
        } else {
            actors.remove<Flag>(actor);
        }
    }

    void requestGliding(entt::registry& actors);
    void applyGlideRequests(entt::registry& actors);
    void steerGliding(entt::registry& actors);
}
