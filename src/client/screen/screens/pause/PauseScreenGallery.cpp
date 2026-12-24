#include "client/systems/sprites/UiAssets.hpp"
#include "PauseFrame.hpp"
#include "PauseScreen.hpp"
#include "util/PackPath.hpp"
#include "util/Paths.hpp"

namespace perlin::screen {
    void PauseScreen::UpdateGallery(PauseFrame& f) {
        auto& backend = f.hud.Overlay();
        auto& g = gallery;
        if (g.refresh) {
            g.refresh = false;
            g.dirty = true;
            g.loading = {};
            g.ready.clear();
            g.visible.clear();
            g.Scan(paths::PackPath(paths::DataDir()) / "screenshots");
        }
        const int x = int(f.mx / f.scale), y = int(f.my / f.scale);
        const bool pressed = f.down && !leftDown && f.clickReady;
        const float wheel = host.inputManager.Scroll();
        const bool idle = !g.dirty && !f.down && !leftDown && !wheel && !g.loading.valid() &&
                          !g.exporting.valid() && !g.saved && g.previousX == x && g.previousY == y &&
                          g.previousWidth == f.guiW && g.previousHeight == f.guiH && backend.HasOverlay();
        leftDown = f.down;
        if (idle) {
            backend.MouseMove(x, y);
            f.hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
            return;
        }
        g.previousX = x;
        g.previousY = y;
        g.previousWidth = f.guiW;
        g.previousHeight = f.guiH;
        g.dirty = false;
        // A preview or overlay reset can release textures before the next input event.
        std::erase_if(g.ready, [&](const auto& entry) {
            const auto& key = entry.second.source;
            return !key.empty() && !services.uiAssets.HasHead(key.substr(7));
        });
        auto doc = g.Draw(f.guiW, f.guiH, x, y, pressed, f.down, wheel);
        const auto before = g.message;
        const bool loading = g.loading.valid();
        g.Poll(services.runWardrobeTask);
        bool changed = before != g.message || (loading && !g.loading.valid());
        for (auto& [index, pic] : g.ready)
            if (pic.source.empty() && !pic.pixels.pixels.empty()) {
                pic.source = backend.AddGalleryImage(std::move(pic.pixels));
                changed = true;
            }
        if (changed)
            doc = g.Draw(f.guiW, f.guiH, x, y, false, f.down, 0);
        if (pressed) {
            g.dirty = true;
            const auto& id = g.hit;
            g.focus = id == "search";
            g.message.clear();
            if (id == "done") {
                g.Clear();
                view = pause_view::kMenu;
                backend.ClearOverlay();
                return;
            }
            if (id == "all" || id == "favorites" || id == "clear" || id == "sort") {
                if (id == "sort")
                    g.oldest = !g.oldest;
                else if (id == "clear")
                    g.search.clear();
                else
                    g.onlyFavorites = id == "favorites";
                g.Filter();
            } else if (id == "folder") {
                std::error_code ec;
                const auto folder = std::filesystem::absolute(g.directory, ec);
                if (!ec)
                    services.openUrl(paths::FileUrl(paths::PackName(folder)));
            } else if (id == "import") {
                if (!services.pickFile("screenshot"))
                    g.message = "Drop PNG, JPEG or BMP images here";
            } else if (id == "open") {
                g.preview = g.hitIndex;
            } else if (id == "star") {
                g.Toggle(g.filtered[g.preview < 0 ? g.hitIndex : g.preview]);
            } else if (id == "prev" || id == "next") {
                g.Step(id == "prev" ? -1 : 1);
            } else if (id == "back") {
                g.Back();
            } else if (id == "download") {
                g.Export(services.runWardrobeTask);
            }
        }
        if (pressed)
            doc = g.Draw(f.guiW, f.guiH, x, y, false, f.down, 0);
        SubmitPackOverlay(f.hud, doc, "screenshots");
        backend.MouseMove(x, y);
        f.hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
    }
}
