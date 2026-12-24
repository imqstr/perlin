#pragma once
#include <random>
namespace perlin::server {
    class ActorSurroundings;
    class Session;
    class ActorManager;
    struct Mob;
    namespace fishing {
        constexpr int Hook = 6; // projectile kind, not a network actor type
        bool IsHook(const Mob& mob);
        bool UseRod(ActorSurroundings& server, Session& player);
        bool Tick(ActorSurroundings& server, ActorManager& actors, Mob& hook, std::mt19937& rng);
    }
}
