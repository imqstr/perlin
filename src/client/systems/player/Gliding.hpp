#pragma once
#include <entt/entity/registry.hpp>

// Elytra flight on Bedrock. The structs are components. One without members is a flag that an actor has or
// does not have. Only the systems below start or end a glide that the server did not decide.
namespace perlin::movement {
    struct Gliding {
        int ticks = 0;
        bool lifting = false;

        // The key press that started the glide must not end it.
        bool hearsJump() const {
            return ticks > 10;
        }
    };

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

    void startGliding(entt::registry& actors);
    void stopGliding(entt::registry& actors);
    // In creative mode a held jump key climbs instead of ending the glide.
    void steerGliding(entt::registry& actors);
}
