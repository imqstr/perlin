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
    for (auto [w, h] :
         {std::pair{948, 490}, std::pair{1920, 1080}, std::pair{96, 64}, std::pair{320, 180},
          std::pair{720, 1280}, std::pair{1365, 767}, std::pair{3840, 2160}, std::pair{1280, 720}}) {
        const int scale = JavaGuiScale(w, h, 0);
        std::array<int, 2> previous{};
        for (int i = 0; i <= int(StartupStage::Ready); ++i) {
            std::array<int, 2> fills{};
            int tracks = 0, gradients = 0;
            StartupScreen(w, h, StartupStage(i), [&](StartupRect r, uint32_t top, uint32_t bottom) {
                assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h);
                if (top != bottom) {
                    assert(top == 0x1d2230 && bottom == 0x101116 && r.w == w && r.h == h);
                    ++gradients;
                } else if (top == 0x05060a) {
                    assert(r.h == 5 * scale);
                    if (w == 1280)
                        assert(r.w == 720 && r.y == 318 + tracks * 126);
                    ++tracks;
                } else if (top == 0x62d26a) {
                    assert(tracks > 0 && tracks <= 2 && r.h == 3 * scale);
                    fills[tracks - 1] = r.w;
                }
            });
            assert(gradients == 1 && tracks == (w == 96 ? 1 : 2));
            for (int n = 0; n < tracks; ++n) {
                assert(fills[n] >= previous[n]);
                if (i == int(StartupStage::Ready))
                    assert(fills[n] == (std::min(240, w / scale - 40) - 2) * scale);
            }
            if (i <= int(StartupStage::Screens))
                assert(!fills[1]);
            previous = fills;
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

    Notifications overflow;
    for (int i = 0; i < 8; ++i) {
        overflow.Push("Pending", std::to_string(i), NoticeKind::Plugin);
    }
    assert(!overflow.Full());
    assert(overflow.Tick(t).card->body == "0");
    assert(overflow.Full());
    overflow.Push("Menu", "active", NoticeKind::Social);
    assert(overflow.Tick(t + 1s, title).card->body == "active");
    overflow.Push("HUD", "new");
    assert(overflow.Tick(t + 2s, title).remaining == .8f);
    overflow.ResetServer();
    assert(!overflow.Full());
    assert(overflow.Tick(t + 3s, title).remaining == .6f);
    for (int i = 0; i < 40; ++i) {
        overflow.Push("Menu", std::to_string(i), NoticeKind::Plugin);
    }
    assert(overflow.Tick(t + 4s, title).card->body == "active");
    assert(overflow.Tick(t + 6s, title).card->body == "9");
}
