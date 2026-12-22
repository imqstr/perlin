#pragma once
#include "OptionsModel.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/Scrollbar.hpp"

namespace perlin::screen::settings {
    struct View {
        Layout layout;
        int dropX = 0, dropY = 0, dropW = 0, visible = 0, hot = -1;
        int scroll, side, hover = -1, navHover = -1;
        ui::Scrollbar bar, sideBar;
        bool reset = false, down = false;
        explicit View(int w, int h) : layout(w, h), scroll(0), side(0) {}
        int RowY(int i) const { return layout.top + 2 + layout.row[i] - scroll; }
        int ControlX() const { return layout.right - 12 - layout.control; }
        float Fraction(float x) const {
            return std::clamp((x - ControlX() - 6.f) / (layout.slider - 12.f), 0.f, 1.f);
        }
    };

    ui::SceneDoc Draw(const OptionsModel& model, const State& state, const View& view, int w, int h,
                      const std::string& searchText);
}
