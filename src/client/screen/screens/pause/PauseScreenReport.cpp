#include "client/screen/PauseNavigation.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "util/Platform.hpp"

#include <chrono>
#include <cmath>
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
        const auto arrange = [&] {
            return report_form::Arrange(f.guiW, f.guiH, services.reportSetup,
                                        status.state == report::State::Sent, raised,
                                        reportForm.SharingOpen());
        };
        auto layout = arrange();
        const bool wasSharing = reportForm.SharingOpen();
        const float x = f.mx / static_cast<float>(f.scale), y = f.my / static_cast<float>(f.scale);
        const bool pressed = f.down && !leftDown && f.clickReady;
        leftDown = f.down;
        const Target target = reportForm.Point(
            layout, {.x = x, .y = y, .wheel = host.inputManager.Scroll(), .pressed = pressed});
        if (reportForm.ApplySharingChoice(services.options.reportSharing, services.reportSetup.hasLog))
            services.options.Save();
        if (wasSharing != reportForm.SharingOpen())
            layout = arrange();
        const bool sent = status.state == report::State::Sent;
        if (target == Target::Mine) {
            CloseReport(f.hud);
            ShowReport(f.hud, pause_view::kMyReports);
            return;
        } else if (target == Target::Privacy) {
            services.openUrl(report_form::kPrivacyPage);
        } else if (sent && target == Target::Close) {
            services.reports.Write();
        } else if (target == Target::Close || (sent && target == Target::Send)) {
            CloseReport(f.hud);
            return;
        } else if (target == Target::Send || reportForm.TakeSubmit()) {
            SendReport();
        }
        const auto blink =
            std::chrono::duration_cast<std::chrono::milliseconds>(f.now - openedAt).count() / 500;
        ui::SceneDoc doc = reportForm.Draw(layout, status, f.guiW, f.guiH, true, blink % 2 == 0,
                                           services.options.reportSharing);
        if (doc.scene != reportScene || !f.hud.Overlay().HasOverlay()) {
            SubmitPackOverlay(f.hud, doc, "report");
            reportScene = std::move(doc.scene);
        }
        f.hud.Overlay().MouseMove(x, y);
        f.hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
    }

    void PauseScreen::ShowReport(ui::Hud& hud, int page) {
        view = page;
        leftDown = true;
        reportScene = {};
        hud.Overlay().ClearOverlay();
    }

    void PauseScreen::CloseMyReports(ui::Hud& hud) {
        if (myReports.open && myReports.news && services.reportHistory->MarkRead(services.reportSetup))
            services.saveReportHistory();
        myReports = {};
        signature.clear();
        ShowReport(hud, pause_view::kMenu);
    }

    void PauseScreen::UpdateMyReports(PauseFrame& f) {
        using my_reports::Target;
        if (!services.reportHistory)
            return CloseMyReports(f.hud);
        if (!myReports.open) {
            myReports.open = true;
            myReports.shown = services.reportHistory->News(services.reportSetup);
            myReports.news = !myReports.shown.empty();
            for (report::Past& past : myReports.shown)
                past.key.clear(); // the full list has the buttons to delete
        }
        if (!myReports.news)
            myReports.shown = services.reportHistory->Reports();

        const float x = f.mx / static_cast<float>(f.scale), y = f.my / static_cast<float>(f.scale);
        myReports.scroll -= host.inputManager.Scroll() * 20;
        const bool pressed = f.down && !leftDown && f.clickReady;
        const bool released = !f.down && leftDown && f.clickReady;
        if (pressed)
            myReports.grabbedY = myReports.lastY = y;
        else if (f.down && leftDown)
            myReports.scroll -= y - std::exchange(myReports.lastY, y);
        leftDown = f.down;

        const auto layout = my_reports::Arrange(f.guiW, f.guiH, myReports.shown, services.reportSetup,
                                                myReports.scroll, myReports.asked);
        myReports.scroll = layout.scroll;
        constexpr float dragged = 4;
        if (released && std::abs(y - myReports.grabbedY) < dragged) {
            const auto [target, row] = my_reports::Find(layout, x, y);
            const std::string asked = std::exchange(myReports.asked, {});
            if (target == Target::Ask && asked != myReports.shown[row].id)
                myReports.asked = myReports.shown[row].id;
            if (target == Target::Delete)
                services.deleteReport(myReports.shown[row].id);
            if (target == Target::Close)
                return CloseMyReports(f.hud);
            if (target == Target::Other && myReports.news) {
                CloseMyReports(f.hud);
                return ShowReport(f.hud, pause_view::kMyReports);
            }
            if (target == Target::Other || target == Target::Reply) {
                if (target == Target::Reply)
                    reportForm.draft = report::FollowUp(myReports.shown[row]);
                CloseMyReports(f.hud);
                ShowReport(f.hud, pause_view::kReport);
                if (target == Target::Reply)
                    reportForm.Focus(report_form::Field::Description);
                return;
            }
        }
        ui::SceneDoc doc = my_reports::Draw(layout, myReports.shown, services.reportSetup, myReports.news,
                                            f.guiW, f.guiH, true);
        if (doc.scene != reportScene || !f.hud.Overlay().HasOverlay()) {
            SubmitPackOverlay(f.hud, doc, "report");
            reportScene = std::move(doc.scene);
        }
        f.hud.Overlay().MouseMove(x, y);
        f.hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
    }
}
