#pragma once
#include "OptionsModel.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/Scrollbar.hpp"

namespace perlin::screen::settings {
    struct View {
        Layout layout;
        int dropX = 0, dropY = 0, dropW = 0, visible = 0, hot = -1;
        int scroll, side, hover = -1, navHover = -1, hint = -1;
        ui::Scrollbar bar, sideBar;
        bool reset = false, down = false, mod = false;
        explicit View(int w, int h) : layout(w, h), scroll(0), side(0) {}
        // Places the rows and breaks their titles and notes into lines.
        void Arrange(std::vector<OptRow>& rows);
        int RowY(int i) const {
            return layout.top + 2 + layout.row[i] - scroll;
        }
        int ControlX() const {
            return layout.End() - layout.control;
        }
        bool Tools(const OptRow& r) const {
            return r.clearKey || (!mod && !r.icon.empty());
        }
        bool StackTools(bool binding = false) const {
            return layout.End() - layout.TextX() < (binding ? 340 : 230);
        }
        bool Stacked(const OptRow& r) const {
            return Tools(r) && StackTools(bool(r.clearKey));
        }
        int ToolsWidth() const {
            return std::min(240, layout.End() - layout.TextX());
        }
        static constexpr int packButton = 56, packStep = 24, packTools = packButton + 2 * packStep;
        static constexpr int gear = 20;
        static bool Gear(const OptRow& r) {
            return r.configure && !r.selection && !r.clearKey;
        }
        // Where the gear begins, counted from the end of the row.
        static int GearOffset(const OptRow& r) {
            return (r.packIndex >= 0 ? packTools : packButton) + packStep;
        }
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
            return StackTools(binding) ? y + height - 25 : y + height / 2 - 10;
        }
        int Height(int i) const {
            return (i + 1 < int(layout.row.size()) ? layout.row[i + 1] : layout.height - layout.tail) -
                   layout.row[i];
        }
        int TitleX(const OptRow& r) const {
            return layout.TextX() + (r.icon.empty() ? 0 : 34);
        }
        // Where the control of a row begins, and its title has to end.
        int ControlLeft(const OptRow& r) const;
        bool Switch(const OptRow& r) const {
            return r.toggle ||
                   (!mod && r.fraction < 0 && !r.action && !r.choice && !r.selection && !Tools(r) &&
                    (r.value == options_detail::OnOff(true) || r.value == options_detail::OnOff(false)));
        }
        // Nothing to aim at: a tap anywhere on such a row runs it.
        bool Whole(const OptRow& r) const {
            return r.fraction < 0 && r.value.empty() && !(mod && r.action) && !r.toggle && !r.selection &&
                   !Tools(r) && r.items.empty();
        }
        // A finger has no hover. On the title it asks for the description, elsewhere it uses the control.
        bool OnLabel(int i, const OptRow& r, float x, float y) const {
            if (Stacked(r))
                return y < ToolY(RowY(i), Height(i), bool(r.clearKey));
            return Whole(r) || x < (Switch(r) ? ControlX() : ControlLeft(r));
        }
        // Picks the row to explain. Returns true when a finger lifted from a row that runs as a whole.
        bool Explain(RowHint& state, const std::vector<OptRow>& rows, RowHint::Clock::time_point now,
                     RowHint::Pointer pointer);
        // The touch asked for the description of the hovered row and must not change the setting.
        bool Asks(const std::vector<OptRow>& rows, float x, float y) const {
            return hover >= 0 && !rows[hover].description.empty() && OnLabel(hover, rows[hover], x, y);
        }
        float Fraction(float x) const {
            return std::clamp((x - ControlX() - 6.f) / (layout.slider - 12.f), 0.f, 1.f);
        }
    };

    void DrawSwitch(ui::SceneBuilder&, int, int, bool, bool, bool);
    void DrawRows(ui::SceneBuilder&, const OptionsModel&, const State&, const View&);
    void DrawHint(ui::SceneBuilder&, const OptionsModel&, const View&, int w, int h);
    ui::SceneDoc Draw(const OptionsModel& model, const State& state, const View& view, int w, int h,
                      const std::string& searchText);
}
