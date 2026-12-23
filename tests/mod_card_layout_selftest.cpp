#include "client/ui/ModCardLayout.hpp"
#include "client/screen/screens/pause/ModPanel.hpp"

#include <cstddef>
#include <cstdlib>
#include <iostream>

namespace {
    void Check(bool ok) {
        if (!ok)
            std::abort();
    }

    std::size_t CheckHeaderBounds() {
        constexpr float left = 7;
        std::size_t count = 0;
        for (int width = 0; width <= 1500; ++width) {
            for (int badgeWidth : {0, 1, 10, 30, 100, 300, 10000}) {
                const auto header = perlin::ui::PlaceModHeader(left, static_cast<float>(width),
                                                               static_cast<float>(badgeWidth));
                Check(header.titleX == left && header.titleW >= 0 && header.badgeW >= 0);
                Check(header.titleX + header.titleW <= header.badgeX);
                Check(header.badgeX + header.badgeW <= left + width);
                ++count;
            }
        }
        return count;
    }

    void CheckDefaultIcon() {
        constexpr auto icon = perlin::ui::DefaultModIcon();
        constexpr int side = 16, channels = 4;
        static_assert(icon.size() == side * side * channels);
        int whitePixels = 0;
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                const int pixel = (y * side + x) * channels;
                const int opposite = (side * side - 1) * channels - pixel;
                for (int channel = 0; channel < channels; ++channel)
                    Check(icon[pixel + channel] == icon[opposite + channel]);
                const bool white = icon[pixel] == 255 && icon[pixel + 1] == 255;
                whitePixels += white;
                const bool barRow = (y >= 3 && y <= 4) || (y >= 7 && y <= 8) || (y >= 11 && y <= 12);
                Check(white == (x >= 3 && x <= 12 && barRow));
                Check(icon[pixel + 2] == 255 && icon[pixel + 3] == 255);
            }
        }
        Check(whitePixels == 60);
    }
}

int main() {
    const auto count = CheckHeaderBounds();
    CheckDefaultIcon();
    using namespace perlin::screen::mod_panel;
    for (int w = 320; w <= 1500; w++) {
        Layout layout(w, w * 9 / 16);
        Check(layout.body + 27 + 18 < layout.bottom);
        Check(layout.Filter(2).x + layout.Filter(2).w < layout.right);
        Check(layout.Category(2).x + layout.Category(2).w <= layout.end);
        Check(layout.SortBox().y + 20 + 72 <= layout.bottom);
        for (int i = 1; i < 4; i++)
            Check(layout.Action(i - 1).x + layout.Action(i - 1).w < layout.Action(i).x);
    }
    Check(Before(0, true, false, false, true, "z", "a"));
    Check(Before(1, false, true, false, true, "z", "a"));
    Check(Before(2, false, true, true, false, "z", "a"));
    Check(Before(3, false, true, false, true, "a", "z"));
    State state;
    const auto reload = Layout(640, 360).Action(2);
    Check(!state.ButtonClick(reload, "a", true, true));
    Check(!state.ButtonClick(reload, "b", false, false));
    Check(!state.ButtonClick(reload, "a", true, true));
    Check(state.ButtonClick(reload, "a", false, false));
    Check(!state.ButtonClick(reload, "a", false, false));
    state.popup = Approve;
    state.target = "old";
    state.dropdown = 2;
    state.drag = 1;
    state.Select(Details);
    Check(state.popup == None && state.target.empty() && state.dropdown < 0 && state.drag < 0);

    std::cout << count << " mod title/badge layout combinations and centered icon passed\n";
}
