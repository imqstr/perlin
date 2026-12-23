#pragma once
#include "client/screen/OverlayScreen.hpp"
#include "client/screen/screens/connection/WorldTransition.hpp"
#include <chrono>
#include <string>
#include <vector>
#include "client/ui/Scene.hpp"
#include <string>
#include <vector>

namespace perlin::ui {
    struct LoadingScreenText {
        std::string title;
        std::string message;
        std::string detail;
        float progress = -1.0f;
        std::string cancel;
        std::string warning;

        bool panorama = false;
        int phase = 0;
    };
    inline constexpr const char* kLoadingCancelId = "cancel";

    struct DownloadRow {
        std::string label;
        std::string status;
        float progress = -1.0f;
        bool failed = false;
    };
    struct DownloadScreenText {
        std::string title, subtitle;
        std::vector<DownloadRow> rows;
        std::string retry, skip;
    };
    inline constexpr const char* kDownloadRetryId = "dl_retry";
    inline constexpr const char* kDownloadSkipId = "dl_skip";
    SceneDoc BuildDownloadScreen(const DownloadScreenText& text, int guiW, int guiH, double time);

    SceneDoc BuildLoadingScreen(const LoadingScreenText& text, int guiW, int guiH);
}

namespace perlin::screen {
    struct LoadingScreen : OverlayScreen {
        using OverlayScreen::OverlayScreen;
        bool textMode = false, done = false, modHidden = false;
        std::chrono::steady_clock::time_point startAt;
        int chunkBase = 0;
        WorldTransition transition;
    };
}
