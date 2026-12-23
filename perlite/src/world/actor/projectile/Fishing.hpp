#pragma once
#include <random>
namespace perlin::server {
    class Server;
    class Session;
    class ActorManager;
    struct Mob;
    namespace fishing {
        constexpr int Hook = 6; // projectile kind, not a network actor type
        bool IsHook(const Mob& mob);
        bool UseRod(Server& server, Session& player);
        bool Tick(Server& server, ActorManager& actors, Mob& hook, std::mt19937& rng);
    }
}
