#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/screen/screens/pause/PauseScreen.hpp"
#include "client/services/discord/DiscordLaunch.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"
#include "util/PackPath.hpp"
#include "util/Strings.hpp"

#include <filesystem>
#include <string>

namespace perlin {
    void ClientApplication::importDroppedFiles() {
        namespace fsys = std::filesystem;
        for (const std::string& dropped : platform->TakeDropped()) {

            if (dropped.starts_with(discord::kLaunchUrlPrefix)) {
                if (const std::string server = discord::ServerFromUrl(dropped); !server.empty())
                    serverBrowser.JoinServer(server);
                continue;
            }
            std::error_code e;
            const bool galleryOpen =
                ui::UiExperiments() && pause.IsOpen() && pause.view == pause_view::kScreenshots;
            const auto src = galleryOpen ? paths::PackPath(dropped) : fsys::path(dropped);
            const std::string ext = str::Lower(src.extension().string());
            if (galleryOpen && screen::screenshots::Catalog::Supported(src)) {
                pause.gallery.dirty = true;
                if (pause.gallery.Import(src)) {
                    pause.gallery.refresh = true;
                    pause.gallery.message = "Image imported";
                } else
                    pause.gallery.message = "Could not import image";
                continue;
            }
            if (replayStudio.ImportMedia(dropped))
                continue;
            const bool onShaders = pause.IsOpen() && pause.view == pause_view::kOptions &&
                                   (pause.optionsUi.page == options_page::kShaderPacks ||
                                    (pause.panelSaved && pause.optionsUi.page == options_page::kMain &&
                                     pause.panel.page == screen::settings::Page::Shaders));
            const bool onWardrobe = pause.IsOpen() && pause.view == pause_view::kWardrobe && ext == ".png";
            const bool onMods = pause.IsOpen() && pause.view == pause_view::kMods;
            const bool wardrobePanel = onWardrobe && ui::UiExperiments();
            const bool dropIsCape = wardrobePanel
                                        ? pause.wardrobe.panel.tab == screen::wardrobe_ui::Tab::Capes
                                        : str::Lower(src.filename().string()).contains("cape");
            const char* sub = onWardrobe         ? (dropIsCape ? "capes" : "skins")
                              : ext == ".mcpack" ? "texturepacks"
                              : ext == ".wasm" || ext == ".perlinmod" || onMods ? "mods"
                              : onShaders                                       ? "shaderpacks"
                                                                                : "texturepacks";
            if (ext == ".perlinreplay") {
                replayLibrary.Import(dropped);
                continue;
            }
            if (!onWardrobe && ext != ".wasm" && ext != ".zip" && ext != ".mcpack" && ext != ".perlinmod" &&
                !fsys::is_directory(src, e))
                continue;
            fsys::path destDir = fsys::path(paths::DataDir()) / sub;
            if (ext == ".wasm")
                destDir /= src.stem();
            fsys::create_directories(destDir, e);
            auto destination = destDir / src.filename();
            if (wardrobePanel) {
                destination.replace_extension(".png");
                SkinConfig cfg;
                (dropIsCape ? cfg.capePath : cfg.skinPath) = src.string();
                LoadedSkin test;
                std::string error;
                if (!LoadSkinConfig(cfg, test, error)) {
                    pause.wardrobe.panel.message = dropIsCape ? "Invalid cape PNG" : "Invalid skin PNG";
                    continue;
                }
                const auto stem = src.stem().string();
                if (!fsys::equivalent(src, destination, e)) {
                    e.clear();
                    for (int i = 2; fsys::exists(destination, e); ++i)
                        destination = destDir / (stem + "_" + std::to_string(i) + ".png");
                    if (!e)
                        fsys::copy_file(src, destination, e);
                }
                if (e)
                    pause.wardrobe.panel.message = "Could not import PNG";
            } else
                fsys::copy(src, destination,
                           fsys::copy_options::overwrite_existing | fsys::copy_options::recursive, e);
            chat.AddMessage(e ? "Could not add " + src.filename().string()
                              : "Added " + src.filename().string() + " to " + sub,
                            hudAnim.ticks);
            pause.packUi.foundAt = {};
            pause.panel.scanResources = pause.panel.scanShaders = {};
            pause.panel.descriptions.clear();
            if (wardrobePanel && !e) {
                pause.wardrobe.imported = destination.generic_string();
                pause.wardrobe.panel.Open(dropIsCape ? screen::wardrobe_ui::Tab::Capes
                                                     : screen::wardrobe_ui::Tab::Skins);
            }
            pause.wardrobe.listedAt = {};
            pause.optionsUi.signature.clear();
        }
    }
}
