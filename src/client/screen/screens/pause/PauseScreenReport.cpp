#include "client/screen/PauseNavigation.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "util/Platform.hpp"

#include <chrono>
#include <utility>

namespace perlin::screen {
    bool PauseScreen::OnReport() const {
        return view == pause_view::kReport ||
               (view == pause_view::kOptions && optionsUi.page == options_page::kReport);
    }

    void PauseScreen::CloseReport(ui::Hud& hud) {
        reportForm.Focus(report_form::Field::None);
        if (services.reports.Update().state == report::State::Sent)
            services.reports.Write();
        if (view == pause_view::kReport)
            view = pause_view::kMenu;
        else
            optionsUi.page = panelSaved ? options_page::kMain : options_page::kPerlin;
        signature.clear();
        optionsUi.signature.clear();
        reportScene = {};
        hud.Overlay().ClearOverlay();
    }

    void PauseScreen::SendReport() {
        reportTried = reportForm.draft;
        services.reports.Send(reportForm.draft);
    }

    void PauseScreen::UpdateReportPage(PauseFrame& f) {
        using report_form::Target;
        if (services.reports.Update().state == report::State::Failed && reportForm.draft != reportTried)
            services.reports.Write();
        report::Status status = services.reports.Update();
        reportForm.Follow(status);

        const auto raised = platform::kMobile ? reportForm.Focused() : report_form::Field::None;
        const auto layout = report_form::Arrange(f.guiW, f.guiH, services.reportSetup,
                                                 status.state == report::State::Sent, raised);
        const float x = f.mx / static_cast<float>(f.scale), y = f.my / static_cast<float>(f.scale);
        const bool pressed = f.down && !leftDown && f.clickReady;
        leftDown = f.down;
        const Target target = reportForm.Point(
            layout, {.x = x, .y = y, .wheel = host.inputManager.Scroll(), .pressed = pressed});
        const bool sent = status.state == report::State::Sent;
        if (sent && target == Target::Close) {
            services.reports.Write();
        } else if (target == Target::Close || (sent && target == Target::Send)) {
            CloseReport(f.hud);
            return;
        } else if (target == Target::Send || reportForm.TakeSubmit()) {
            SendReport();
        }
        const auto blink =
            std::chrono::duration_cast<std::chrono::milliseconds>(f.now - openedAt).count() / 500;
        ui::SceneDoc doc =
            reportForm.Draw(layout, status, f.guiW, f.guiH, ui::UiExperiments(), blink % 2 == 0);
        if (doc.scene != reportScene || !f.hud.Overlay().HasOverlay()) {
            SubmitPackOverlay(f.hud, doc, "report");
            reportScene = std::move(doc.scene);
        }
        f.hud.Overlay().MouseMove(x, y);
        f.hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
    }
}
