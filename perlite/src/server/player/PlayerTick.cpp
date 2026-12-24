#include "server/player/PlayerTick.hpp"

#include "server/player/system/BreathSystem.hpp"
#include "server/player/system/ContactSystem.hpp"
#include "server/player/system/EffectSystem.hpp"
#include "server/player/system/FireSystem.hpp"
#include "server/player/system/HitSystem.hpp"
#include "server/player/system/HungerSystem.hpp"
#include "server/player/system/ItemUseSystem.hpp"
#include "server/player/system/RecoverySystem.hpp"
#include "server/player/system/ShowSystem.hpp"
#include "server/player/system/SurveySystem.hpp"

namespace perlin::server::player {
    namespace {
        // The hits of each group are dealt before the next one, so that the dead do not go on.
        constexpr System kSystems[]{
            system<recoverFromHurt>, system<surveyBlocks>,   system<fallOutOfWorld>, system<dealHits>,

            system<tickEffects>,     system<dealHits>,       system<endEffects>,

            system<getHungry>,       system<recoverInPeace>, system<healOrStarve>,   system<dealHits>,
            system<stopWearySprint>,

            system<breathe>,         system<catchFire>,      system<putOutFire>,     system<burn>,
            system<touchBlocks>,     system<suffocate>,      system<dealHits>,

            system<useItems>,        system<showLook>,       system<showAttributes>,
        };
    }

    void prepare(entt::registry& players, const World& world, const Actions& actions) {
        players.ctx().emplace<World>(world);
        players.ctx().emplace<Actions>(actions);
    }

    void tick(entt::registry& players) {
        run(kSystems, players);
    }
}
