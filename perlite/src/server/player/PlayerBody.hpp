#pragma once
#include "server/player/component/Client.hpp"
#include "server/player/component/GameMode.hpp"
#include "world/inventory/Inventory.hpp"

#include <entt/entity/registry.hpp>

#include <utility>
#include <vector>

namespace perlin::server {
    // A player as an entity: the components, and the questions and changes that need nothing else.
    class PlayerBody {
    public:
        PlayerBody(entt::registry& world, Session& client);
        ~PlayerBody();
        PlayerBody(const PlayerBody&) = delete;
        PlayerBody& operator=(const PlayerBody&) = delete;

        template <class T> T& Get() {
            return world.get<T>(self);
        }
        template <class T> const T& Get() const {
            return std::as_const(world).get<T>(self);
        }
        template <class T> const T* Find() const {
            return std::as_const(world).try_get<T>(self);
        }
        template <class T> bool Is() const {
            return world.all_of<T>(self);
        }
        template <class T> void Put(T value = {}) {
            world.emplace_or_replace<T>(self, std::move(value));
        }
        template <class T> void Drop() {
            world.remove<T>(self);
        }
        template <class T> void Set(bool on) {
            if (on)
                Put<T>();
            else
                Drop<T>();
        }

        bool Dead() const;
        float Health() const;
        float MaxHealth() const;
        float Absorption() const;
        int Food() const;
        float Saturation() const;
        int XpLevel() const;
        float XpProgress() const;
        int EffectLevel(int id) const;
        bool OnGround() const;
        float FallDistance() const;
        bool Sprinting() const;
        bool Sneaking() const;
        bool Sleeping() const;
        bool Operator() const;
        bool Visitor() const;
        int GameMode() const {
            return Get<player::GameMode>().id;
        }
        bool Creative() const {
            return GameMode() == player::GameMode::Creative;
        }
        bool Spectator() const {
            return GameMode() == player::GameMode::Spectator;
        }
        int FlySpeedLevel() const {
            return Get<player::GameMode>().flySpeed;
        }
        // Falls through the air, so that a blow is critical.
        bool Dropping() const;
        const ItemStack& LastAttackItem() const;
        // The points of the armour.
        int ArmorValue() const;
        float KnockbackResistance() const;

        void Heal(float amount);
        void SetFood(int value, float saturation);
        void Exhaust(float amount);
        void SetSprinting(bool on);
        void SetOnFire(int seconds);
        void StopFalling();
        void StopUsing();
        void LowerShield();

        PlayerInventory& Inventory() {
            return inventory;
        }
        const PlayerInventory& Inventory() const {
            return inventory;
        }

    protected:
        PlayerInventory inventory;

    private:
        entt::registry& world;
        const entt::entity self;
    };
}
