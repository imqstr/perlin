#include "world/actor/projectile/Shooters.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Definition.hpp"
#include "world/actor/component/Shooter.hpp"

namespace perlin::server::actor {
    Attribution Shooters::of(const Shooter& shooter) const {
        Attribution out;
        out.id = shooter.id;
        out.fromPlayer = (shooter.id && shooter.id < kFirstActorId) || !shooter.account.empty();
        if (out.fromPlayer) {
            out.player = world->ctx().get<Level>().player(shooter.id);
        }
        if (out.player) {
            out.name = out.player->Name();
        } else if (const auto mob = world->ctx().get<Roster>().find(shooter.id); mob != entt::null) {
            out.name = world->get<Definition>(mob).def->id;
        }
        return out;
    }

    bool Shooters::mayHarm(const Attribution& shooter, const Session& player) const {
        return !shooter.fromPlayer || player.Id() == shooter.id || world->ctx().get<Level>().rule("pvp");
    }
}
