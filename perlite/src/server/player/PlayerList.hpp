#pragma once
#include <entt/entity/registry.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace perlin::server {
    class Console;
    class Session;

    class PlayerList {
    public:
        explicit PlayerList(Console& console);
        ~PlayerList();

        // The players as entities.
        entt::registry& Bodies() {
            return bodies;
        }
        void Add(std::unique_ptr<Session> session);
        void ForgetClosed();
        void KickAll(const std::string& reason);

        Session* Find(uint64_t id) const;
        Session* FindByName(const std::string& name) const;
        // The player with this id who is in the world, or null.
        Session* InWorld(uint64_t id) const;
        std::vector<Session*> InGame() const;
        std::vector<Session*> In(int dimension) const;
        // Everyone connected, also those who are still joining.
        std::vector<Session*> Connected() const;
        size_t Connections() const {
            return sessions.size();
        }
        // More players have logged in than the limit allows.
        bool Over(size_t limit) const;

        // A line for the console and every player.
        void Say(const std::string& text) const;
        void ShowArmor(const Session& wearer) const;

    private:
        Console& console;
        entt::registry bodies; // before the sessions, which take their entity out of it
        std::unordered_map<uint64_t, std::unique_ptr<Session>> sessions;
    };
}
