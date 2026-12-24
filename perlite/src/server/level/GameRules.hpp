#pragma once
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace perlin::server {
    class PlayerList;

    // The world's game rules, found by their lower-case name.
    class GameRules {
    public:
        struct Rule {
            std::string display;
            bool boolean = true;
            int value = 0;
        };

        explicit GameRules(const PlayerList& players);

        // 0 for a rule that does not exist.
        int Value(std::string_view name) const;
        const Rule* Find(std::string_view name) const;
        // Changes the rule and tells the players. False when there is no such rule.
        bool Set(std::string_view name, int value);
        // A value from the saved world; one of the wrong kind is ignored.
        void Restore(std::string_view name, bool boolean, int value);
        const std::map<std::string, Rule, std::less<>>& All() const {
            return rules;
        }

    private:
        const PlayerList& players;
        std::map<std::string, Rule, std::less<>> rules;
    };
}
