#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/ui/Notifications.hpp"
#include "client/ui/StartupScreen.hpp"
#include <array>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <string_view>

int main() {
    using namespace std::chrono_literals;
    using namespace perlin::ui;
    const auto* flag = std::getenv("PERLIN_UI_EXPERIMENTS");
    assert(UiExperiments() == (flag && std::string_view(flag) == "1"));
    for (auto [w, h] : {std::pair{1920, 1080}, std::pair{96, 64}, std::pair{320, 180}, std::pair{720, 1280}, std::pair{1365, 767}, std::pair{3840, 2160}}) {
        int last = 0;
        for (int percent = 0; percent <= 100; ++percent) {
            std::array<StartupRect, 5> rects{};
            int n = 0, left = w, right = 0, bottom = 0;
            const int base = percent ? 5 : 4;
            StartupScreen(w, h, percent, [&](StartupRect r, bool white, bool logo) {
                assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h);
                assert(logo == (n == 1) && white == (n == 2 || n >= 4));
                if (n < base)
                    rects[n] = r;
                else {
                    assert(r.y >= rects[2].y + rects[2].h + 6 * std::max(1, std::min(w, h) / 200));
                    left = std::min(left, r.x);
                    right = std::max(right, r.x + r.w);
                    bottom = std::max(bottom, r.y + r.h);
                }
                ++n;
            });
            assert(n > base && std::abs(left + right - w) <= 1);
            assert(std::abs(2 * rects[1].y + rects[1].h - h) <= 1);
            assert(std::abs(2 * rects[1].x + rects[1].w - w) <= 1);
            assert(bottom < h);
            const int chars = percent == 100 ? 4 : percent >= 10 ? 3 : 2;
            assert(right - left == (chars * 6 - 1) * std::max(1, std::min(w, h) / 200));
            assert(rects[1].w == rects[1].h && rects[1].y + rects[1].h < rects[2].y);
            assert(rects[1].w == std::min(w, h) / 5);
            if (h >= 100)
                assert(std::abs(rects[2].y + rects[2].h / 2 - h * 0.71) <= 0.5);
            assert(rects[4].w >= last);
            last = rects[4].w;
            if (percent == 100)
                assert(rects[4].w == rects[2].w - 2 * (rects[4].x - rects[2].x));
        }
    }
    Notifications q;
    const Notifications::Clock::time_point t{};
    assert(!q.Tick(t).card);
    q.Push("Older server", "A", NoticeKind::Warning);
    q.Push("Discord", "B", NoticeKind::Social);
    auto initial = q.Tick(t);
    assert(initial.card && initial.offset == 1 && initial.remaining == 1);
    assert(q.Tick(t + 120ms).offset == 0.125f);
    assert(q.Tick(t + 240ms).offset == 0);
    assert(q.Tick(t + 2s).remaining == 0.5f);
    assert(q.Tick(t + 3915ms).offset == 0.125f);
    auto next = q.Tick(t + 4s);
    assert(next.card->title == "Discord" && next.remaining == 1);
    q.Push("Drop", "server");
    q.ResetServer();
    assert(q.Tick(t + 6s).remaining == .5f);
    assert(!q.Tick(t + 8s).card);
    q.Push("Plugin", "short", NoticeKind::Plugin, 100);
    assert(q.Tick(t + 9s).card);
    for (int i = 0; i < 20; ++i)
        q.Push("Queued", std::to_string(i));
    assert(q.Full() && q.Tick(t + 9050ms).card->body == "short");
    assert(q.Tick(t + 9100ms).card->body == "13");
    q.ResetServer();
    assert(!q.Tick(t + 10s).card);

    q.Push("First", "Dismiss me");
    q.Push("Second", "Keep me");
    auto serial = q.Tick(t).card->serial;
    q.dismiss = {serial, 15, 20, 150, 16};
    assert(!q.DismissAt(14, 20) && !q.DismissAt(165, 21) && !q.DismissAt(20, 36));
    assert(q.DismissAt(15, 20) && !q.DismissAt(15, 20));
    auto second = q.Tick(t + 1s);
    assert(second.card->title == "Second" && second.remaining == 1);
    q.dismiss = {serial, 15, 20, 150, 16};
    assert(!q.DismissAt(16, 21));
}
