#pragma once
#include "client/ui/SceneKit.hpp"
#include <algorithm>

namespace perlin::ui {
    inline void MenuIcon(SceneBuilder& b, const std::string& id, int x, int y, const std::string& src) {
        auto& button = kit::Button(b, id, x, y, 20, {});
        SceneBuilder children(button.children);
        kit::Image(children, 4, 4, 12, 12, src, "3");
    }

    struct PauseScreenText {
        std::string title, back, options, quit, advancements, stats, report, lan, players, world, mods;
        bool showReplay = false;
        bool showJavaStats = false;
        bool showAdvancements = false;
        bool replayRecording = false;
        std::string replayStart, replayStop;
        bool optionsEnabled = false;
        bool showPanel = false;
        std::string panelTitle, roleOperator, roleMember, roleVisitor;
        struct PanelRow {
            std::string name;
            int perm = -1;
        };
        std::vector<PanelRow> panel;
    };
    inline constexpr const char* kPauseResumeId = "resume";
    inline constexpr const char* kPauseOptionsId = "options";
    inline constexpr const char* kPauseQuitId = "quit";
    inline constexpr const char* kPauseReportId = "report";
    inline constexpr const char* kPauseScreenshotId = "screenshot";
    inline constexpr const char* kPausePlayersId = "players";
    inline constexpr const char* kPauseWorldId = "world";
    inline constexpr const char* kPauseWardrobeId = "wardrobe";
    inline constexpr const char* kPauseModsId = "mods";
    inline constexpr const char* kPauseReplayStartId = "replaystart";
    inline constexpr const char* kPauseReplayStopId = "replaystop";
    inline void AddExperimentMenu(SceneBuilder& b, const PauseScreenText& t, int width, int height) {
        const int center = t.showPanel && width < 516 ? (width - 156) / 2 : width / 2;
        const int half = std::clamp(center - 4, 56, 100);
        const int x = center - half;
        const int top = std::max(22, (height - 140) / 2);
        kit::Heading(b, width, std::max(4, top - 26), t.title);
        kit::Button(b, kPauseResumeId, x, top, half * 2, kit::Plain(t.back));
        kit::Button(b, kPauseOptionsId, x, top + 24, half - 2, kit::Plain(t.options));
        kit::Button(b, kPausePlayersId, center + 2, top + 24, half - 2, kit::Plain(t.players));
        kit::Button(b, kPauseModsId, x, top + 48, half * 2, kit::Plain(t.mods));
        kit::Button(b, kPauseReplayStartId, x, top + 72, half - 2, kit::Plain(t.replayStart),
                    !t.showReplay || t.replayRecording);
        kit::Button(b, kPauseReplayStopId, center + 2, top + 72, half - 2, kit::Plain(t.replayStop),
                    !t.showReplay || !t.replayRecording);
        kit::Button(b, kPauseQuitId, x, top + 96, half * 2, kit::Plain(t.quit));
        MenuIcon(b, kPauseReportId, center - 34, top + 120, "mcres:ui/menus/report.png");
        MenuIcon(b, kPauseScreenshotId, center - 10, top + 120, "mcres:ui/menus/camera.png");
        MenuIcon(b, kPauseWardrobeId, center + 14, top + 120, "mcres:ui/wardrobe/skins.png");
    }
}
