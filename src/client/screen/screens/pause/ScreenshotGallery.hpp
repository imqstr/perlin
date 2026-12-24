#pragma once
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/resources/SkinDownload.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/Scrollbar.hpp"
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace perlin::screen::screenshots {
    namespace fs = std::filesystem;
    struct Shot {
        std::string name, day;
        fs::file_time_type modified;
    };

    struct Catalog {
        fs::path directory;
        std::vector<Shot> shots;
        std::set<std::string> favorites;
        std::vector<int> filtered;
        std::string search, message;
        bool onlyFavorites = false, oldest = false, focus = false;
        int preview = -1, row = 0;
        void Scan(const fs::path& path);
        void Filter();
        void Toggle(int index);
        void Step(int direction);
        bool Back();
        bool Import(const fs::path& path);
        static bool Supported(const fs::path& path);
    };

    struct Picture {
        int index = -1, width = 0, height = 0;
        bool full = false;
        Texture pixels;
        std::string source;
    };

    using Run = std::function<bool(std::function<void()>)>;
    struct Gallery : Catalog {
        bool refresh = true;
        int previousX = -1, previousY = -1, previousWidth = 0, previousHeight = 0;
        bool dirty = true;
        ui::ScrollbarDrag drag;
        std::future<Picture> loading;
        std::future<std::string> exporting;
        platform::SkinResult saved;
        std::string exportName;
        std::map<int, Picture> ready;
        std::set<int> visible;
        std::string hit;
        int hitIndex = -1;
        void Clear();
        void Poll(const Run& run);
        void Export(const Run& run);
        ui::SceneDoc Draw(int width, int height, int mx, int my, bool pressed, bool down, float wheel);
    };
}
