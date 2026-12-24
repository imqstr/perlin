#include "server/player/PlayerList.hpp"

#include "server/commands/Console.hpp"
#include "network/session/Session.hpp"
#include "util/Strings.hpp"

#include <algorithm>

namespace perlin::server {
    PlayerList::PlayerList(Console& console) : console(console) {}
    PlayerList::~PlayerList() = default;

    void PlayerList::Add(std::unique_ptr<Session> session) {
        const uint64_t id = session->Id();
        sessions[id] = std::move(session);
    }

    void PlayerList::ForgetClosed() {
        std::erase_if(sessions, [](const auto& entry) {
            return entry.second->IsClosed();
        });
    }

    void PlayerList::KickAll(const std::string& reason) {
        for (Session* s : Connected())
            s->Kick(reason);
        sessions.clear();
    }

    Session* PlayerList::Find(uint64_t id) const {
        const auto it = sessions.find(id);
        return it == sessions.end() ? nullptr : it->second.get();
    }

    Session* PlayerList::FindByName(const std::string& name) const {
        const std::string wanted = str::Lower(name);
        for (const auto& [id, s] : sessions)
            if (!s->Name().empty() && str::Lower(s->Name()) == wanted)
                return s.get();
        return nullptr;
    }

    Session* PlayerList::InWorld(uint64_t id) const {
        Session* s = Find(id);
        return s && s->InGame() ? s : nullptr;
    }

    std::vector<Session*> PlayerList::InGame() const {
        std::vector<Session*> out;
        for (const auto& [id, s] : sessions)
            if (s->InGame())
                out.push_back(s.get());
        return out;
    }

    std::vector<Session*> PlayerList::In(int dimension) const {
        std::vector<Session*> out;
        for (const auto& [id, s] : sessions)
            if (s->InGame() && s->DimensionId() == dimension)
                out.push_back(s.get());
        return out;
    }

    std::vector<Session*> PlayerList::Connected() const {
        std::vector<Session*> out;
        out.reserve(sessions.size());
        for (const auto& [id, s] : sessions)
            out.push_back(s.get());
        return out;
    }

    bool PlayerList::Over(size_t limit) const {
        const auto loggedIn = std::ranges::count_if(sessions, [](const auto& entry) {
            return !entry.second->IsClosed() && !entry.second->Name().empty();
        });
        return static_cast<size_t>(loggedIn) > limit;
    }

    void PlayerList::Say(const std::string& text) const {
        console.Say(text);
        for (Session* s : InGame())
            s->SendRaw(text);
    }

    void PlayerList::ShowArmor(const Session& wearer) const {
        for (Session* s : InGame())
            s->ShowArmor(wearer);
    }
}
