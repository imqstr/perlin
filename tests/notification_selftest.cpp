#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/Screen.hpp"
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
    Notifications custom;
    const auto start = Notifications::Clock::time_point{};
    custom.Push("Title", "Body");
    assert(custom.Tick(start, {}, true, 10000).card);
    assert(custom.Tick(start + 5s, {}, true, 10000).remaining == .5f);
    assert(!custom.Tick(start + 10s, {}, true, 10000).card);
    StartupMeter meter;
    auto now = std::chrono::steady_clock::time_point{};
    assert(meter.Sample(StartupStage::Window, now) == 0);
    int value = meter.Sample(StartupStage::Screens, now + 5s);
    assert(value > 0 && value < 5);
    now += 5s;
    for (int i = 0; i < 150; ++i) {
        now += 8ms;
        int next = meter.Sample(i < 70 ? StartupStage::Screens : StartupStage::Ready, now);
        assert(next >= value && next - value <= 3);
        if (i < 70)
            assert(next <= 66);
        value = next;
    }
    assert(value == 100);
    for (auto [w, h] : {std::pair{948, 490}, std::pair{1920, 1080}, std::pair{96, 64}, std::pair{320, 180},
                        std::pair{720, 1280}, std::pair{1365, 767}, std::pair{3840, 2160}}) {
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
                    assert(r.y >= rects[2].y + rects[2].h + 6 * std::max(1, std::min(w, h) / 220));
                    left = std::min(left, r.x);
                    right = std::max(right, r.x + r.w);
                    bottom = std::max(bottom, r.y + r.h);
                }
                ++n;
            });
            assert(n > base && std::abs(left + right - w) <= 1);
            assert(std::abs(rects[1].y + bottom - h) <= 1);
            assert(std::abs(2 * rects[1].x + rects[1].w - w) <= 1);
            assert(bottom < h);
            const int chars = percent == 100 ? 4 : percent >= 10 ? 3 : 2;
            assert(right - left == (chars * 6 - 1) * std::max(1, std::min(w, h) / 220));
            assert(rects[1].w == rects[1].h && rects[1].y + rects[1].h < rects[2].y);
            assert(rects[1].w == std::min(w, h) / 6);
            assert(std::abs(2 * rects[2].x + rects[2].w - w) <= 1);
            assert(rects[2].y - rects[1].y - rects[1].h == std::min(w, h) / 15);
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
    q.Push("Second server message", "B");
    auto initial = q.Tick(t);
    assert(initial.card && initial.offset == 1 && initial.remaining == 1);
    assert(q.Tick(t + 120ms).offset == 0.125f);
    assert(q.Tick(t + 240ms).offset == 0);
    assert(q.Tick(t + 2500ms).remaining == 0.5f);
    assert(q.Tick(t + 4s).card->serial == initial.card->serial);
    assert(q.Tick(t + 4915ms).offset == 0.125f);
    auto next = q.Tick(t + 5s);
    assert(next.card->title == "Second server message" && next.remaining == 1);
    q.Push("Drop", "server");
    assert(q.Tick(t + 7500ms).remaining == .5f);
    q.ResetServer();
    assert(!q.Tick(t + 10s).card);
    q.Push("Plugin", "short", NoticeKind::Plugin, 100);
    assert(q.Tick(t + 11s).card);
    for (int i = 0; i < 20; ++i)
        q.Push("Queued", std::to_string(i));
    assert(q.Full() && q.Tick(t + 11050ms).card->body == "short");
    assert(q.Tick(t + 11100ms).card->body == "13");
    q.ResetServer();
    assert(!q.Tick(t + 12s).card);

    const NoticeScope title{perlin::screen::Id::Title};
    const NoticeScope servers{perlin::screen::Id::Title, 1};
    const NoticeScope inventory{perlin::screen::Id::Inventory, 0, 0, true};
    q.Push("First", "Dismiss me", NoticeKind::Social);
    q.Push("Second", "Keep me", NoticeKind::Plugin);
    auto serial = q.Tick(t, title).card->serial;
    q.dismiss = {serial, 15, 20, 150, 16};
    assert(!q.DismissAt(14, 20) && !q.DismissAt(165, 21) && !q.DismissAt(20, 36));
    assert(q.DismissAt(15, 20) && !q.DismissAt(15, 20));
    auto second = q.Tick(t + 1s, title);
    assert(second.card->title == "Second" && second.remaining == 1);
    q.dismiss = {serial, 15, 20, 150, 16};
    assert(!q.DismissAt(16, 21));

    q.Push("HUD", "server warning", NoticeKind::Warning);
    assert(!q.Tick(t + 2s, servers).card);
    assert(q.Tick(t + 3s).card->title == "HUD");
    q.dismiss = {q.Tick(t + 3s).card->serial, 0, 0, 100, 20};
    assert(!q.DismissAt(5, 5));
    q.Push("Inventory", "inventory only", NoticeKind::Plugin);
    assert(q.Tick(t + 4s, inventory).card->title == "Inventory");
    assert(!q.Tick(t + 5s, servers).card);
    assert(q.Tick(t + 20s).remaining == .8f);
    assert(!q.Tick(t + 21s, {}, false).card);
    assert(q.Tick(t + 50s).remaining == .6f);
    assert(q.Tick(t + 51s, inventory).remaining == .8f);
    q.ResetServer();
    assert(!q.Tick(t + 52s, inventory).card);
    assert(!q.Tick(t + 53s).card);
    assert(q.Tick(t + 54s, title).remaining == .8f);
}
