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
        bool reset = false, down = false, mod = false;
        explicit View(int w, int h) : layout(w, h), scroll(0), side(0) {}
        int RowY(int i) const {
            return layout.top + 2 + layout.row[i] - scroll;
        }
        int ControlX() const {
            return layout.right - 12 - layout.control;
        }
        int PackEnd() const {
            return layout.right - 12;
        }
        bool StackTools(bool binding = false) const {
            return layout.right - layout.split < (binding ? 390 : 265);
        }
        int ToolsWidth() const {
            return std::min(240, layout.right - layout.split - 28);
        }
        static constexpr int packButton = 56, packStep = 24, packTools = packButton + 2 * packStep;
        int ActionWidth() const {
            return ToolsWidth() < 216 ? 40 : 52;
        }
        int ActionStep() const {
            return ActionWidth() + 6;
        }
        int BindingWidth() const {
            return ToolsWidth() - 2 * ActionStep();
        }
        int ToolY(int y, int height, bool binding = false) const {
            return StackTools(binding) ? y + height - 26 : y + height / 2 - 10;
        }
        int Height(int i) const {
            return (i + 1 < int(layout.row.size()) ? layout.row[i + 1] : layout.height) - layout.row[i];
        }
        float Fraction(float x) const {
            return std::clamp((x - ControlX() - 6.f) / (layout.slider - 12.f), 0.f, 1.f);
        }
    };

    void DrawSwitch(ui::SceneBuilder&, int, int, bool, bool, bool);
    void DrawRows(ui::SceneBuilder&, const OptionsModel&, const State&, const View&);
    ui::SceneDoc Draw(const OptionsModel& model, const State& state, const View& view, int w, int h,
                      const std::string& searchText);
}
