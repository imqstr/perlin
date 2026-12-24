#include "client/systems/multiplayer/session/ScoreboardRanking.hpp"
#include <gtest/gtest.h>
#include <random>
#include <string>
#include <vector>

TEST(ScoreboardRanking, SortsLikeTheReference) {
    using namespace perlin::session;
    using Entry = ScoreboardRanking::Entry;

    std::mt19937 random(812);
    constexpr std::array names{"Alpha", "ALPHA", "alpha", "Beta", "B", "", "123", "Z"};
    for (auto order : {ScoreTieBreak::EntryId, ScoreTieBreak::PlayerName}) {
        for (bool descending : {false, true}) {
            for (int size = 0; size < 400; ++size) {
                ScoreboardRanking ranking(descending, order);
                std::vector<Entry> expected;
                for (int id = 0; id < size; ++id) {
                    Entry entry{names[random() % names.size()], static_cast<int>(random() % 7) - 3, id};
                    ranking.consider(entry);
                    expected.push_back(entry);
                }

                std::ranges::stable_sort(expected, [&](const Entry& a, const Entry& b) {
                    if (a.score != b.score) {
                        return descending ? a.score > b.score : a.score < b.score;
                    }
                    if (order == ScoreTieBreak::EntryId) {
                        return a.id < b.id;
                    }
                    const auto lower = [](std::string_view text) {
                        std::string result(text);
                        for (auto& ch : result) {
                            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        }
                        return result;
                    };
                    return lower(a.name) < lower(b.name);
                });
                expected.resize(std::min<std::size_t>(15, expected.size()));
                ASSERT_TRUE(std::ranges::equal(expected, ranking.visible(), {}, &Entry::id, &Entry::id));
            }
        }
    }
}
