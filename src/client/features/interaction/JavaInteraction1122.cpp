#include "client/features/interaction/JavaCombat.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/features/interaction/JavaInteraction.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"

#include <algorithm>

namespace perlin::interaction {
    namespace {
        class Java1122Interaction final : public JavaInteraction {
        public:
            Java1122Interaction(Player& hands, const Services& services)
                : JavaInteraction(java::Version::Release1122, physics::interact::java1122Rules, hands,
                                  services) {}

        private:
            void attack(java::GameSession& live, const entity::Entity& target, bool charged) override {
                const auto& held = services.player.Equipped().held();
                auto input = combat::describe(live, services.player, charged);
                input.sword = held.name.ends_with("_sword");
                int sharpness = 0;
                for (const auto& [id, level] : held.enchants) {
                    if (id == combat::Knockback) {
                        input.knockback += level;
                    }
                    if (id == combat::Sharpness) {
                        sharpness = level;
                    }
                }
                input.knockback = std::clamp(input.knockback, 0, 255);
                combat::attack(live, services.player, services.particles, target, input, sharpness > 0);
            }
        };
    }

    std::unique_ptr<JavaInteraction> makeJava1122(Player& hands, const JavaInteraction::Services& services) {
        return std::make_unique<Java1122Interaction>(hands, services);
    }
}
