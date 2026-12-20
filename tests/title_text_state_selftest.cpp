#include "client/systems/multiplayer/TitleTextState.hpp"
#include <iostream>
#include <chrono>
using perlin::TitleTextState;
using namespace std::chrono_literals;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << "failed line " << __LINE__ << ": " #x "\n";                                         \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
int main() {
    TitleTextState s;
    const auto t = TitleTextState::Time{} + 10s;
    s.SetSubtitle("queued", t);
    CHECK(s.TitleRemaining(t) == 0 && s.subtitle == "queued");
    s.SetTitle("main", t + 1s);
    CHECK(s.TitleRemaining(t + 1s) == 100 && s.subtitle == "queued");
    s.SetSubtitle("changed", t + 2s);
    CHECK(s.TitleRemaining(t + 2s) == 80 && s.subtitle == "changed");
    s.SetAction("bar", t + 2s);
    CHECK(s.ActionRemaining(t + 2s) == 60 && s.TitleRemaining(t + 2s) == 80);
    CHECK(s.Snapshot(t + 5s).actionBar.empty() && s.Snapshot(t + 5s).title == "main");
    CHECK(s.Snapshot(t + 6s).title.empty() && s.Snapshot(t + 6s).subtitle.empty());
    s.SetTitle("next", t + 7s);
    CHECK(s.subtitle.empty());
    s.Durations(0, 20, 0, t + 7s);
    CHECK(s.TitleRemaining(t + 7500ms) == 10);
    s.SetAction("independent", t + 7s);
    s.Clear(t + 7500ms);
    CHECK(s.TitleRemaining(t + 7500ms) == 0 && s.ActionRemaining(t + 7500ms) == 50);
    s.SetSubtitle("pending", t + 8s);
    s.Reset(t + 8s);
    CHECK(s.subtitle.empty() && s.Total() == 100);
    s.Durations(-1, 0, 0, t + 9s);
    CHECK(s.fadeIn == 10 && s.stay == 0 && s.fadeOut == 0);
    const auto first = s.Snapshot(t + 9s);
    for (int i = 0; i < 40; ++i)
        s.SetTitle(std::to_string(i), t + 9s);
    CHECK(!first.recentTitles && s.recentTitles && s.recentTitles->size() == 32);
    CHECK(s.recentTitles->front() == "8" && s.recentTitles->back() == "39");
    const auto burst = s.Snapshot(t + 9s);
    s.Clear(t + 9s);
    CHECK(!s.recentTitles && burst.recentTitles && burst.recentTitles->size() == 32);
    s.SetTip("geyseropt:cooldown:crs:8", t + 10s);
    CHECK(s.TipRemaining(t + 10s) == 40 && s.actionBar.empty() && s.title.empty());
    CHECK(s.Snapshot(t + 12s).TipRemaining(t + 12s) == 0);
    CHECK(s.Snapshot(t + 12s).tip == "geyseropt:cooldown:crs:8");
    std::cout << "Title/subtitle/action bar packet lifetimes, expiry, clear, durations and reset passed\n";
}
