#include "server/player/PlayerBody.hpp"

#include "network/session/GameplayRules.hpp"
#include "server/player/Healing.hpp"
#include "server/player/component/Air.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/Cooldowns.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/Experience.hpp"
#include "server/player/component/Fall.hpp"
#include "server/player/component/Flying.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/Gliding.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/ItemUse.hpp"
#include "server/player/component/LastWeapon.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/OnFire.hpp"
#include "server/player/component/Permissions.hpp"
#include "server/player/component/RaisedShield.hpp"
#include "server/player/component/Sleeping.hpp"
#include "server/player/component/Sneaking.hpp"
#include "server/player/component/Sprinting.hpp"
#include "server/player/component/StackAnswers.hpp"
#include "server/player/component/Stride.hpp"
#include "server/player/component/Swimming.hpp"
#include "server/player/component/WindLaunch.hpp"

#include <algorithm>

namespace perlin::server {
    PlayerBody::PlayerBody(entt::registry& world, Session& client) : world(world), self(world.create()) {
        Put(player::Client{&client});
        Put<player::Health>();
        Put<player::Food>();
        Put<player::Experience>();
        Put<player::Effects>();
        Put<player::Fall>();
        Put<player::Stride>();
        Put<player::Air>();
        Put<player::GameMode>();
        Put<player::Permissions>();
        Put<player::Cooldowns>();
        Put<player::Hits>();
        Put<player::LastWeapon>();
        Put<player::StackAnswers>();
    }

    PlayerBody::~PlayerBody() {
        world.destroy(self);
    }

    bool PlayerBody::Dead() const {
        return Is<player::Dead>();
    }
    float PlayerBody::Health() const {
        return Get<player::Health>().value;
    }
    float PlayerBody::MaxHealth() const {
        return Get<player::Effects>().MaxHealth();
    }
    float PlayerBody::Absorption() const {
        return Get<player::Health>().absorption;
    }
    int PlayerBody::Food() const {
        return Get<player::Food>().level;
    }
    float PlayerBody::Saturation() const {
        return Get<player::Food>().saturation;
    }
    int PlayerBody::XpLevel() const {
        return Get<player::Experience>().level;
    }
    float PlayerBody::XpProgress() const {
        return Get<player::Experience>().progress;
    }
    int PlayerBody::EffectLevel(int id) const {
        return Get<player::Effects>().Level(id);
    }
    bool PlayerBody::OnGround() const {
        return Get<player::Fall>().onGround;
    }
    float PlayerBody::FallDistance() const {
        return Get<player::Fall>().distance;
    }
    bool PlayerBody::Sprinting() const {
        return Is<player::Sprinting>();
    }
    bool PlayerBody::Sneaking() const {
        return Is<player::Sneaking>();
    }
    bool PlayerBody::Sleeping() const {
        return Is<player::Sleeping>();
    }
    bool PlayerBody::Operator() const {
        return Get<player::Permissions>().isOperator;
    }
    bool PlayerBody::Visitor() const {
        return Get<player::Permissions>().isVisitor;
    }

    const ItemStack& PlayerBody::LastAttackItem() const {
        return Get<player::LastWeapon>().item;
    }

    bool PlayerBody::Dropping() const {
        const auto& fall = Get<player::Fall>();
        return !fall.onGround && fall.distance > 0.0f && !Is<player::Swimming>() && !Is<player::Gliding>() &&
               !Is<player::Flying>();
    }

    int PlayerBody::ArmorValue() const {
        int points = 0;
        for (const ItemStack& piece : inventory.armor)
            if (!piece.Empty())
                points += ArmorPoints(piece.networkId);
        return points;
    }

    float PlayerBody::KnockbackResistance() const {
        float resistance = 0;
        for (const ItemStack& piece : inventory.armor)
            if (!piece.Empty())
                resistance += server::KnockbackResistance(piece.networkId);
        return std::clamp(resistance, 0.0f, 1.0f);
    }

    void PlayerBody::Heal(float amount) {
        if (!Dead() && player::Heal(Get<player::Health>(), Get<player::Effects>(), amount))
            Put<player::AttributesChanged>();
    }

    void PlayerBody::SetFood(int value, float saturation) {
        auto& food = Get<player::Food>();
        food.level = std::clamp(value, 0, player::Food::kFull);
        food.saturation = std::clamp(saturation, 0.0f, static_cast<float>(food.level));
        SetSprinting(Sprinting());
        Put<player::AttributesChanged>();
    }

    void PlayerBody::Exhaust(float amount) {
        if (!Get<player::GameMode>().Untouchable() && !Dead())
            player::Exhaust(Get<player::Food>(), amount);
    }

    void PlayerBody::SetSprinting(bool on) {
        on = on && gameplay::CanSprint(Food(), GameMode(), Dead(), Sneaking(), Is<player::Swimming>());
        if (Sprinting() == on)
            return;
        Set<player::Sprinting>(on);
        Put<player::AttributesChanged>();
        Put<player::LookChanged>();
    }

    void PlayerBody::SetOnFire(int seconds) {
        const auto* fire = Find<player::OnFire>();
        Put(player::OnFire{std::max(fire ? fire->ticks : 0, seconds * 20)});
        Put<player::LookChanged>();
    }

    void PlayerBody::StopFalling() {
        Get<player::Fall>().distance = 0;
        Drop<player::WindLaunch>();
    }

    void PlayerBody::StopUsing() {
        if (Is<player::ItemUse>())
            Put<player::LookChanged>();
        Drop<player::ItemUse>();
    }

    void PlayerBody::LowerShield() {
        if (Is<player::RaisedShield>())
            Put<player::LookChanged>();
        Drop<player::RaisedShield>();
    }
}
