#include "server/player/PlayerEffects.hpp"

#include "network/session/Session.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/PlayerDamage.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/Health.hpp"

#include <algorithm>

namespace perlin::server {
    namespace effect = player::effect;

    PlayerEffects::PlayerEffects(const WorldClock& clock, PlayerDamage& damage)
        : clock(clock), damage(damage) {}

    void PlayerEffects::Tell(Session& who, int id, const player::Effect& effect, Change change) const {
        if (!who.InGame())
            return;
        proto::MobEffectPacket p;
        p.runtimeEntityId = who.Id();
        p.eventId = static_cast<proto::MobEffectPacketEventId>(change);
        p.effectId = id;
        p.amplifier = effect.amplifier;
        p.particles = effect.particles;
        p.duration = effect.ticks;
        p.ambient = effect.ambient;
        p.tick = clock.tick;
        who.Send(p);
    }

    void PlayerEffects::Add(Session& who, int id, int amplifier, int ticks, bool particles, bool ambient) {
        if (id <= 0 || ticks <= 0)
            return;
        if (id == effect::InstantHealth)
            return who.Heal(static_cast<float>(4 << std::clamp(amplifier, 0, 10)));
        if (id == effect::InstantDamage) {
            damage.Deal(who, static_cast<float>(6 << std::clamp(amplifier, 0, 10)), DamageCause::Magic,
                        who.X(), who.Z());
            return;
        }
        if (id == effect::Saturation)
            return who.SetFood(who.Food() + amplifier + 1,
                               who.Saturation() + static_cast<float>(amplifier + 1) * 2.0f);
        auto& active = who.Get<player::Effects>().active;
        const auto it = active.find(id);
        const bool fresh = it == active.end();
        if (!fresh && (it->second.amplifier > amplifier ||
                       (it->second.amplifier == amplifier && it->second.ticks > ticks)))
            return;
        const player::Effect& added = active[id] = {amplifier, ticks, particles, ambient};
        if (id == effect::Absorption) {
            auto& health = who.Get<player::Health>();
            health.absorption = std::max(health.absorption, 4.0f * static_cast<float>(amplifier + 1));
        }
        Tell(who, id, added, fresh ? Change::Added : Change::Modified);
        who.Put<player::AttributesChanged>();
    }

    bool PlayerEffects::Remove(Session& who, int id) {
        auto gone = who.Get<player::Effects>().active.extract(id);
        if (gone.empty())
            return false;
        Tell(who, id, gone.mapped(), Change::Removed);
        auto& health = who.Get<player::Health>();
        if (id == effect::Absorption)
            health.absorption = 0;
        if (id == effect::HealthBoost)
            health.value = std::min(health.value, who.MaxHealth());
        who.Put<player::AttributesChanged>();
        return true;
    }

    void PlayerEffects::Clear(Session& who) {
        const auto& active = who.Get<player::Effects>().active;
        while (!active.empty())
            Remove(who, active.begin()->first);
    }
}
