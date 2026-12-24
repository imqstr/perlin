#include "server/commands/LocateSearch.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server {
    void LocateSearch::Start(uint64_t player, Job job) {
        asking.insert(player);
        threads.emplace_back([this, player, job = std::move(job)] {
            std::string answer = job(cancelled);
            const std::lock_guard lock(mutex);
            answers.emplace_back(player, std::move(answer));
        });
    }

    void LocateSearch::SendAnswers(const PlayerList& players) {
        std::vector<std::pair<uint64_t, std::string>> done;
        {
            const std::lock_guard lock(mutex);
            done.swap(answers);
        }
        for (const auto& [player, answer] : done) {
            asking.erase(player);
            if (player == 0)
                Log("perlite", "{}", answer);
            else if (Session* s = players.InWorld(player))
                s->SendRaw(answer);
        }
    }

    void LocateSearch::Stop() {
        cancelled = true;
        for (std::thread& t : threads)
            t.join();
        threads.clear();
    }
}
