#include "client/systems/config/UiExperiments.hpp"
#include "client/screen/screens/pause/options/SettingsPanel.hpp"
#include "util/Resources.hpp"
#include "client/screen/screens/title/WardrobeController.hpp"

#include "client/systems/i18n/Lang.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/ui/SkinPreview.hpp"
#include "client/systems/resources/ClientAssets.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include "util/FileIo.hpp"
#include "client/ui/TextFieldRuns.hpp"
#include "client/ui/TextEdit.hpp"

namespace perlin::screen {
    namespace fsys = std::filesystem;

    namespace {
        using i18n::TrOr;

        std::string StampOf(const std::string& path) {
            std::error_code e;
            return std::to_string(static_cast<unsigned long long>(fsys::file_size(path, e))) + ":" +
                   std::to_string(
                       static_cast<long long>(fsys::last_write_time(path, e).time_since_epoch().count()));
        }

        std::string Stem(const std::string& path) {
            return fsys::path(path).stem().string();
        }

        std::vector<std::string> ListPngs(const std::string& dir) {
            std::vector<std::string> out;
            std::error_code e;
            for (const auto& entry : fsys::directory_iterator(dir, e))
                if (entry.is_regular_file(e) && (entry.path().extension() == ".png" ||
                                                 (ui::UiExperiments() && entry.path().extension() == ".PNG")))
                    out.push_back(entry.path().generic_string());
            std::ranges::sort(out);
            return out;
        }
    }

    bool WardrobeController::Inside(float x, float y, float w, float h) const {
        return in.gx >= x && in.gx < x + w && in.gy >= y && in.gy < y + h;
    }

    void WardrobeController::InitState() {
        if (state.init)
            return;
        state.init = true;
        if (ui::UiExperiments()) {
            state.panel = {};
            state.panel.favorites = deps.options.wardrobeFavorites;
            state.panel.names = deps.options.wardrobeNames;
            state.panel.baseCape = deps.options.cape;
            state.collection.clear();
            state.yaw = -27;
            state.pitch = 7;
            state.drag = false;
            state.listedAt = {};
            state.previewSource.clear();
            RegisterPanelIcons();
        }
        state.skin = deps.options.skin;
        state.cape = deps.options.cape;
        state.slim = deps.options.skinSlim;
        state.previewKey.clear();
        state.skinOpen = true;
        state.capeOpen = true;
        StartJava();
    }

    // Reads the Java account's capes in the background and caches their textures.
    void WardrobeController::StartJava() {
        const std::string path = deps.javaAuthPath ? deps.javaAuthPath() : std::string();
        if (path.empty()) {
            state.java.reset();
            return;
        }
        if (state.java && state.java->authPath == path) {
            std::lock_guard lock(state.java->mutex);
            if (!state.java->ready)
                return;
        }
        auto java = std::make_shared<JavaWardrobe>();
        java->authPath = path;
        // Only a choice made in the wardrobe changes the Mojang profile.
        {
            std::error_code e;
            const long long stamp =
                deps.options.skin.empty()
                    ? 0
                    : fsys::last_write_time(deps.options.skin, e).time_since_epoch().count();
            java->uploadedSkin = deps.options.skin + "|" + std::to_string(stamp) + "|" +
                                 std::to_string(deps.options.slimArms ? 1 : 0);
            java->baseCape = deps.options.cape;
        }
        state.java = java;
        const std::string dir = paths::DataDir() + "/java-capes";
        if (deps.loadJavaWardrobe)
            deps.loadJavaWardrobe(java, path, dir);
    }

    void WardrobeController::RefreshListing() {
        if (state.listedAt == decltype(state.listedAt){} ||
            in.now - state.listedAt > std::chrono::milliseconds(1000)) {
            std::error_code ec;
            fsys::create_directories(skinDir, ec);
            fsys::create_directories(capeDir, ec);
            state.listedAt = in.now;
            state.skins = ListPngs(skinDir);
            state.capes = ListPngs(capeDir);
        }
    }

    bool WardrobeController::SlimOf(const std::string& path) const {
        if (const auto it = state.slim.find(path); it != state.slim.end())
            return it->second;
        if (const auto it = state.slimGuess.find(path); it != state.slimGuess.end())
            return it->second;
        return false;
    }

    void WardrobeController::RenderCard(const std::string& key, const std::vector<unsigned char>* skin,
                                        int sw, int sh, bool slim, const std::vector<unsigned char>* cape,
                                        int cw, int ch, float yaw) {
        if (ui::UiExperiments() && cape) {
            auto icon = wardrobe_ui::CapeThumbnail(*cape, cw, ch);
            if (!icon.pixels.empty())
                deps.uiAssets.SetHead(key, std::move(icon));
            return;
        }
        ui::SkinView v;
        v.studioLighting = ui::UiExperiments();
        v.skin = skin;
        v.skinW = sw;
        v.skinH = sh;
        v.cape = cape;
        v.capeW = cw;
        v.capeH = ch;
        v.slim = slim;
        v.yaw = yaw;
        if (ui::UiExperiments()) {
            v.pitch = 6;
            auto portrait = ui::RenderSkin3D(v, 72, 162);
            portrait.height = 72;
            portrait.pixels.resize(72 * 72 * 4);
            deps.uiAssets.SetHead(key, std::move(portrait));
        } else
            deps.uiAssets.SetHead(key, ui::RenderSkin3D(v, 108, 156));
    }

    void WardrobeController::EnsureSkin(const std::string& path) {
        const std::string stamp = StampOf(path);
        auto& slot = state.stamp["skin:" + path];
        if (slot == stamp)
            return;
        slot = stamp;
        SkinConfig cfg;
        cfg.skinPath = path;
        LoadedSkin loaded;
        std::string err;
        if (!LoadSkinConfig(cfg, loaded, err))
            return;
        state.slimGuess[path] = DetectSlimSkin(loaded.skinRgba, loaded.skinWidth, loaded.skinHeight);
        if (ui::UiExperiments()) {
            const auto& models = deps.options.wardrobeAuto;
            if (auto it = models.find(stamp + "|" + Stem(path)); it != models.end())
                state.slimGuess[path] = it->second;
        }
        RenderCard("skin:" + path, &loaded.skinRgba, loaded.skinWidth, loaded.skinHeight, SlimOf(path),
                   nullptr, 0, 0, -32.0f);
    }

    void WardrobeController::EnsureCape(const std::string& path) {
        const std::string stamp = StampOf(path);
        auto& slot = state.stamp["cape:" + path];
        if (slot == stamp || (!haveSteve && !ui::UiExperiments()))
            return;
        slot = stamp;
        Texture t;
        if (LoadTexture(path, t))
            RenderCard("cape:" + path, &steve.pixels, steve.width, steve.height, false, &t.pixels, t.width,
                       t.height, 180.0f);
    }

    void WardrobeController::EnsureDefaultCards() {
        if (state.stamp.find("default") != state.stamp.end() || !haveSteve)
            return;
        state.stamp["default"] = "1";
        RenderCard("skin:default", &steve.pixels, steve.width, steve.height, false, nullptr, 0, 0, -32.0f);
        if (ui::UiExperiments())
            return;
        RenderCard("cape:none", &steve.pixels, steve.width, steve.height, false, nullptr, 0, 0, 180.0f);
    }

    bool WardrobeController::Commit() {
        Options& options = deps.options;
        SkinConfig cfg = MakeSkinConfig(state.skin, state.cape, state.slim);
        if (ui::UiExperiments() && state.slimGuess.contains(state.skin)) {
            cfg.autoSlim = false;
            cfg.slimArms = SlimOf(state.skin);
        }
        LoadedSkin loaded;
        std::string err;
        if (!LoadSkinConfig(cfg, loaded, err)) {
            Log("wardrobe", "{}", err);
            state.panel.message = "Could not load skin or cape";
            return false;
        }
        options.skin = state.skin;
        options.cape = state.cape;
        options.skinSlim = state.slim;
        deps.setSkin(deps.activeAccountId(), options.skin, options.cape);
        options.slimArms = loaded.slimArms;
        options.Save();
        const bool appliedSlim = loaded.slimArms;
        const bool javaCompatible =
            options.skin.empty() || wardrobe_ui::JavaSize(loaded.skinWidth, loaded.skinHeight);
        if (deps.live && (deps.live->gameEdition() == SessionEdition::Bedrock || javaCompatible)) {
            if (deps.live->gameEdition() == SessionEdition::Bedrock)
                ApplyDefaultSkin(loaded, deps.uiAssets.VanillaRoot());
            loaded.perlinBadge = deps.live->Connection().skin.perlinBadge;
            deps.live->Connection().skin = std::move(loaded);
            deps.live->SendSkinUpdate();
        }
        // A Java account's skin and cape live on its Minecraft profile: upload the chosen skin
        // and switch or hide the Mojang cape. Custom capes stay Perlin/Bedrock only.
        if (state.java) {
            std::string capeId;
            bool javaCape = false;
            {
                std::lock_guard lock(state.java->mutex);
                for (const auto& c : state.java->capes)
                    if (c.file == options.cape) {
                        capeId = c.id;
                        javaCape = true;
                    }
            }
            const bool hideCape = options.cape.empty();
            std::error_code stampError;
            const long long stamp =
                options.skin.empty()
                    ? 0
                    : fsys::last_write_time(options.skin, stampError).time_since_epoch().count();
            const std::string skinKey =
                options.skin + "|" + std::to_string(stamp) + "|" + std::to_string(appliedSlim ? 1 : 0);
            bool uploadSkin = false, capeChanged = false;
            {
                std::lock_guard lock(state.java->mutex);
                uploadSkin = javaCompatible && state.java->uploadedSkin != skinKey;
                if (uploadSkin)
                    state.java->uploadedSkin = skinKey;
                capeChanged = (hideCape || javaCape) && state.java->baseCape != options.cape;
                state.java->baseCape = options.cape;
            }
            std::string skinPath = options.skin;
            // A Java reset chooses the UUID's default, not necessarily the selected model.
            if (uploadSkin && skinPath.empty() && ui::UiExperiments()) {
                const auto root = deps.uiAssets.VanillaRoot();
                if (!root.empty())
                    skinPath =
                        root + (appliedSlim ? "/textures/entity/alex.png" : "/textures/entity/steve.png");
            }
            const bool slim = appliedSlim;
            const std::string authPath = state.java->authPath;
            auto java = state.java;
            if (deps.applyJavaWardrobe && (uploadSkin || capeChanged))
                deps.applyJavaWardrobe(java, authPath,
                                       {skinPath, capeId, slim, javaCape, hideCape, uploadSkin, capeChanged});
        }
        return true;
    }

    WardrobeController::Cards WardrobeController::BuildCards(const std::string& defaultName) {
        Cards cards;
        cards.skins.push_back({defaultName, "mchead:skin:default", state.skin.empty()});
        cards.skinPaths.push_back("");
        for (const std::string& path : state.skins) {
            EnsureSkin(path);
            cards.skins.push_back({Stem(path), "mchead:skin:" + path, state.skin == path});
            cards.skinPaths.push_back(path);
        }
        cards.capes.push_back(
            {TrOr("perlin.wardrobe.noCape", "No Cape"), "mchead:cape:none", state.cape.empty()});
        cards.capePaths.push_back("");
        if (state.java) {
            std::lock_guard lock(state.java->mutex);
            for (const auto& c : state.java->capes) {
                EnsureCape(c.file);
                cards.capes.push_back({c.name, "mchead:cape:" + c.file, state.cape == c.file});
                cards.capePaths.push_back(c.file);
            }
        }
        for (const std::string& path : state.capes) {
            EnsureCape(path);
            cards.capes.push_back({Stem(path), "mchead:cape:" + path, state.cape == path});
            cards.capePaths.push_back(path);
        }
        if (!state.skin.empty())
            EnsureSkin(state.skin);
        return cards;
    }

    ui::WardrobeLayout WardrobeController::LayoutFor(const Cards& cards) const {
        return ui::ComputeWardrobeLayout(static_cast<int>(cards.skins.size()),
                                         static_cast<int>(cards.capes.size()), state.skinOpen, state.capeOpen,
                                         state.line, in.guiW, in.guiH);
    }

    void WardrobeController::ScrollList(const ui::WardrobeLayout& layout) {
        if (in.gx >= layout.listX && in.gx < layout.listX + layout.listW + 6.0f && in.gy >= layout.listTop &&
            in.gy < layout.listBottom) {
            if (in.scroll > 0.0f)
                state.line--;
            else if (in.scroll < 0.0f)
                state.line++;
        }
        state.line = std::clamp(state.line, 0, layout.maxFirst);
    }

    void WardrobeController::DragPreview(const ui::WardrobeLayout&, bool overPreview) {
        if (in.click && overPreview) {
            state.drag = true;
            state.dragX = in.gx;
            state.dragY = in.gy;
        }
        if (!in.down)
            state.drag = false;
        if (state.drag) {
            state.yaw += (in.gx - state.dragX) * 1.6f;
            state.pitch = std::clamp(state.pitch + (in.gy - state.dragY) * 1.2f, -85.0f, 85.0f);
            state.dragX = in.gx;
            state.dragY = in.gy;
        }
        state.yaw = std::fmod(state.yaw, 360.0f);
    }

    std::string WardrobeController::PreviewKey(bool slimNow) const {
        const auto& parts = deps.options.skinParts;
        return state.skin + "|" + state.cape + "|" + std::to_string(slimNow) + "|" +
               std::to_string(static_cast<int>(state.yaw)) + "|" +
               std::to_string(static_cast<int>(state.pitch)) + "|" + state.stamp["skin:" + state.skin] + "|" +
               state.stamp["cape:" + state.cape] + "|" + std::to_string(parts.cape) +
               std::to_string(parts.jacket) + std::to_string(parts.leftSleeve) +
               std::to_string(parts.rightSleeve) + std::to_string(parts.leftPants) +
               std::to_string(parts.rightPants) + std::to_string(parts.hat) + (state.drag ? "d" : "s");
    }

    void WardrobeController::RefreshPreview(const std::string& previewKey, bool slimNow,
                                            const ui::WardrobeLayout& layout) {
        if (previewKey == state.previewKey)
            return;
        state.previewKey = previewKey;
        SkinConfig cfg;
        cfg.skinPath = state.skin;
        cfg.capePath = state.cape;
        const std::string source = state.skin + "|" + state.cape + "|" + state.stamp["skin:" + state.skin] +
                                   "|" + state.stamp["cape:" + state.cape];
        if (state.previewSource != source) {
            state.previewSource = source;
            state.previewLoaded = {};
            std::string err;
            if (!LoadSkinConfig(cfg, state.previewLoaded, err))
                state.previewLoaded = {};
        }
        const auto& parts = deps.options.skinParts;
        const LoadedSkin& loaded = state.previewLoaded;
        deps.uiAssets.EraseHead("ward:cur" + std::to_string(state.previewSerial));
        state.previewSerial++;
        ui::SkinView v;
        v.studioLighting = ui::UiExperiments();
        v.skin = state.skin.empty() ? &steve.pixels : &loaded.skinRgba;
        v.skinW = state.skin.empty() ? steve.width : loaded.skinWidth;
        v.skinH = state.skin.empty() ? steve.height : loaded.skinHeight;
        v.cape = loaded.capeRgba.empty() || !parts.cape ? nullptr : &loaded.capeRgba;
        v.capeW = loaded.capeWidth;
        v.capeH = loaded.capeHeight;
        v.slim = slimNow;
        v.yaw = state.yaw;
        v.pitch = state.pitch;
        v.jacket = parts.jacket;
        v.leftSleeve = parts.leftSleeve;
        v.rightSleeve = parts.rightSleeve;
        v.leftPants = parts.leftPants;
        v.rightPants = parts.rightPants;
        v.hat = parts.hat;
        const float q = state.drag ? 1.5f : 3.0f;
        deps.uiAssets.SetHead(
            "ward:cur" + std::to_string(state.previewSerial),
            ui::RenderSkin3D(v, static_cast<int>(layout.prevW * q), static_cast<int>(layout.prevH * q)));
    }

    void WardrobeController::ShowOverlay(const Cards& cards, const ui::WardrobeLayout& layout,
                                         const std::string& previewKey, const std::string& defaultName,
                                         bool slimNow) {
        ui::WardrobeText wt;
        wt.title = i18n::TrHeading("perlin.wardrobe", "Wardrobe");
        wt.skins = TrOr("perlin.wardrobe.skins", "Skins");
        wt.capes = TrOr("perlin.wardrobe.capes", "Capes");
        if (state.java)
            wt.capes += " - custom capes only show for others on Bedrock";
        wt.addSkin = "    " + TrOr("perlin.wardrobe.addSkin", "Add Skin");
        wt.addCape = "    " + TrOr("perlin.wardrobe.addCape", "Add Cape");
        wt.slim = TrOr("perlin.wardrobe.slim", "Slim Arms");
        wt.slimOn = TrOr("options.on", "ON");
        wt.slimOff = TrOr("options.off", "OFF");
        wt.done = TrOr("gui.done", "Done");
        wt.dropHint = TrOr("perlin.wardrobe.drop", "Drop .png files here to add skins and capes");
        wt.dragHint = TrOr("perlin.wardrobe.drag", "Drag to rotate");
        const std::string previewName = state.skin.empty() ? defaultName : Stem(state.skin);
        const std::string signature =
            std::to_string(in.guiW) + "x" + std::to_string(in.guiH) + "w" + std::to_string(layout.firstLine) +
            "|" + previewKey + "|" + std::to_string(state.previewSerial) + "|" +
            std::to_string(cards.skins.size()) + "," + std::to_string(cards.capes.size()) + "|" + state.skin +
            state.cape + std::to_string(state.skinOpen) + std::to_string(state.capeOpen);
        if (signature != deps.overlaySignature || !deps.hud.Overlay().HasOverlay()) {
            deps.overlaySignature = signature;
            std::string error;
            if (!deps.hud.Overlay().SetOverlay(
                    ui::BuildWardrobeScene(
                        cards.skins, cards.capes, state.skinOpen, state.capeOpen, state.line,
                        "mchead:ward:cur" + std::to_string(state.previewSerial), previewName, slimNow,
                        !state.skin.empty(), !state.cape.empty(), wt, in.guiW, in.guiH),
                    error))
                Log("ui", "wardrobe screen: {}", error);
        }
        deps.hud.Overlay().MouseMove(in.gx, in.gy);
        deps.hud.UpdateOverlay(in.fbW, in.fbH, deps.options.guiScale);
    }

    void WardrobeController::RemoveFile(std::string& current) {
        Options& options = deps.options;
        std::error_code e;
        fsys::rename(current, current + ".removed", e);
        if (options.skin == current)
            options.skin.clear();
        if (options.cape == current)
            options.cape.clear();
        state.slim.erase(current);
        options.skinSlim.erase(current);
        options.Save();
        current.clear();
        state.listedAt = {};
        state.previewKey.clear();
    }

    WardrobeController::Outcome WardrobeController::HandleClick(const Cards& cards,
                                                                const ui::WardrobeLayout& l, bool slimNow) {
        const auto openFolder = [&](const std::string& dir) {
            std::error_code e;
            deps.openUrl("file://" + fsys::absolute(dir, e).generic_string());
        };
        if (Inside(l.doneX, l.doneY, l.doneW, 20.0f)) {
            Commit();
            state.init = false;
            return Outcome::Done;
        }
        if (Inside(l.slimX, l.slimY, l.slimW, 20.0f)) {
            state.slim[state.skin] = !slimNow;
            state.previewKey.clear();
            return Outcome::Stay;
        }
        for (const ui::WardrobeLine& line : l.lines) {
            const bool isSkin = line.kind < 2;
            if (line.kind % 2 == 0) {
                if (Inside(l.AddX(), line.y, l.addW, l.headH)) {
                    if (!deps.pickFile(isSkin ? "skin" : "cape"))
                        openFolder(isSkin ? skinDir : capeDir);
                } else if (Inside(l.TrashX(), line.y, l.trashW, l.headH)) {
                    if (isSkin && !state.skin.empty())
                        RemoveFile(state.skin);
                    else if (!isSkin && !state.cape.empty())
                        RemoveFile(state.cape);
                } else if (Inside(l.listX, line.y, l.ToggleW(), l.headH)) {
                    bool& open = isSkin ? state.skinOpen : state.capeOpen;
                    open = !open;
                }
                continue;
            }
            const int count = static_cast<int>(isSkin ? cards.skins.size() : cards.capes.size());
            for (int c = 0; c < l.cols; c++) {
                const int i = line.row * l.cols + c;
                if (i >= count)
                    break;
                if (!Inside(l.CardX(i), line.y, l.cardW, l.cardH))
                    continue;
                if (isSkin)
                    state.skin = cards.skinPaths[static_cast<size_t>(i)];
                else
                    state.cape = cards.capePaths[static_cast<size_t>(i)];
                state.previewKey.clear();
                break;
            }
        }
        return Outcome::Stay;
    }

    void WardrobeController::RegisterPanelIcons() {
        const char* files[] = {"ui/wardrobe/skins.png", "ui/wardrobe/capes.png", "ui/wardrobe/favorites.png",
                               "ui/wardrobe/trash.png", "ui/wardrobe/sort.png",  "ui/wardrobe/player.png",
                               "ui/wardrobe/drop.png",  "ui/wardrobe/edit.png"};
        for (int i = 0; i < int(std::size(files)); ++i) {
            std::string png;
            Texture tile;
            if (!resources::Read(files[i], png) ||
                !LoadTextureMemory(reinterpret_cast<const unsigned char*>(png.data()), png.size(), tile))
                continue;
            deps.uiAssets.SetHead("ward:tab" + std::to_string(i), tile);
            if (i == 2 && tile.width == 12 && tile.height == 12) {
                for (size_t j = 0; j < tile.pixels.size(); j += 4)
                    if (tile.pixels[j] <= 71)
                        tile.pixels[j + 3] = 0;
                deps.uiAssets.SetHead("ward:gold", tile);
                for (size_t j = 0; j < tile.pixels.size(); j += 4)
                    std::fill_n(tile.pixels.data() + j, 3, 104);
                deps.uiAssets.SetHead("ward:gray", std::move(tile));
            }
        }
        Texture none{12, 12, std::vector<unsigned char>(576)};
        for (int y = 0; y < 12; ++y)
            for (int x = 0; x < 12; ++x) {
                auto* pixel = none.pixels.data() + 4 * (12 * y + x);
                if (x >= 2 && x < 10)
                    std::fill_n(pixel, 3, 76);
                if (std::abs(x + y - 11) <= 1)
                    std::fill_n(pixel, 3, 202);
                if (*pixel)
                    pixel[3] = 255;
            }
        deps.uiAssets.SetHead("cape:none", std::move(none));
    }

    void WardrobeController::ScanPanel() {
        haveSteve = deps.uiAssets.Image("textures/entity/steve.png", steve);
        EnsureDefaultCards();
        auto& rows = state.collection;
        std::unordered_map<std::string, wardrobe_ui::Row> previous;
        for (auto& entry : rows)
            if (!entry.path.empty())
                previous.emplace(entry.path, std::move(entry));
        rows.clear();
        auto add = [&](bool cape, const std::string& path, const std::string& label, bool local) {
            std::string key = cape ? "cape:" : "skin:";
            if (!path.empty()) {
                if (cape)
                    EnsureCape(path);
                else
                    EnsureSkin(path);
            }
            wardrobe_ui::Row row;
            row.cape = cape;
            row.label = label;
            row.path = path;
            row.local = local;
            if (!path.empty()) {
                std::error_code ec;
                row.modified = fsys::last_write_time(path, ec).time_since_epoch().count();
                row.stamp = state.stamp[key + path];
                if (auto it = previous.find(path); it != previous.end() && it->second.stamp == row.stamp) {
                    row.width = it->second.width;
                    row.height = it->second.height;
                } else
                    ProbeTextureSize(path, row.width, row.height);
            } else if (!cape) {
                row.width = steve.width;
                row.height = steve.height;
            }
            row.key = key +
                      (local          ? "local/"
                       : path.empty() ? "builtin/"
                                      : "java/") +
                      fsys::path(path).filename().string();
            row.image = "mchead:" + key + (path.empty() ? (cape ? "none" : "default") : path);
            rows.push_back(std::move(row));
        };
        const auto label = TrOr("perlin.wardrobe.default", "Default");
        add(false, "", label + " (Steve)", false);
        rows.back().defaultRank = 1;
        add(false, "", label + " (Alex)", false);
        auto& alexRow = rows.back();
        alexRow.defaultRank = 2;
        alexRow.key += "alex";
        alexRow.image = "mchead:skin:alex";
        if (!state.stamp.contains("default:alex")) {
            Texture alex;
            if (deps.uiAssets.Image("textures/entity/alex.png", alex)) {
                RenderCard("skin:alex", &alex.pixels, alex.width, alex.height, true, nullptr, 0, 0, -32.f);
                state.stamp["default:alex"] = "1";
            }
        }
        const auto skinDirPath = fsys::path(clientassets::Directory(paths::DataDir())) / "default-skins";
        int rank = 2;
        for (const auto& skin : clientassets::defaultSkins) {
            ++rank;
            auto path = (skinDirPath / skin.file).generic_string();
            std::error_code ec;
            if (!fsys::is_regular_file(path, ec))
                continue;
            add(false, path, label + " (" + skin.name + ")", false);
            auto& row = rows.back();
            if (row.width != 64 || row.height != 64) {
                rows.pop_back();
                continue;
            }
            row.key = "skin:builtin/" + std::string(skin.file);
            row.defaultRank = rank;
        }
        for (const auto& path : state.skins)
            add(false, path, Stem(path), true);
        add(true, "", TrOr("perlin.wardrobe.noCape", "No Cape"), false);
        auto& panel = state.panel;
        panel.capeStatus = "Select or link a Java account for capes";
        if (state.java) {
            std::vector<JavaWardrobe::Cape> owned;
            {
                std::lock_guard lock(state.java->mutex);
                owned = state.java->capes;
                panel.capeCount = owned.size();
                panel.capesReady = state.java->ready;
                panel.capeStatus = !state.java->ready           ? "Loading Java capes..."
                                   : !state.java->error.empty() ? state.java->error
                                   : owned.empty()              ? "No Java capes on this account"
                                                                : "";
                if (!panel.profileRead && (!state.java->activeId.empty() || state.java->ready)) {
                    panel.profileRead = true;
                    if (!panel.capeTouched && state.java->activeId.empty() && state.java->error.empty() &&
                        state.cape.starts_with(paths::DataDir() + "/java-capes/")) {
                        state.cape.clear();
                        panel.baseCape.clear();
                        state.java->baseCape.clear();
                    }
                    for (const auto& cape : owned)
                        if (cape.id == state.java->activeId) {
                            if (!panel.capeTouched &&
                                (state.cape.empty() ||
                                 state.cape.starts_with(paths::DataDir() + "/java-capes/"))) {
                                state.cape = panel.baseCape = state.java->baseCape = cape.file;
                            }
                            break;
                        }
                }
            }
            for (const auto& c : owned)
                add(true, c.file, c.name, false);
        }
        for (const auto& path : state.capes)
            add(true, path, Stem(path), true);
        if (!state.skin.empty() && !state.slimGuess.contains(state.skin))
            EnsureSkin(state.skin);
    }

    bool WardrobeController::RemoveLocal(const wardrobe_ui::Row& row) {
        if (!row.local || row.path.empty())
            return false;
        std::error_code ec;
        auto backup = row.path + ".removed";
        for (int i = 1; fsys::exists(backup, ec); ++i)
            backup = row.path + ".removed." + std::to_string(i);
        fsys::rename(row.path, backup, ec);
        if (ec)
            return false;
        auto& options = deps.options;
        state.panel.names.erase(row.key);
        options.wardrobeNames.erase(row.key);
        std::erase(state.panel.favorites, row.key);
        std::erase(options.wardrobeFavorites, row.key);
        (row.cape ? state.cape : state.skin).clear();
        if (row.cape && state.panel.baseCape == row.path)
            state.panel.baseCape.clear();
        state.slim.erase(row.path);
        options.skinSlim.erase(row.path);
        // If the equipped file was removed, reset just that slot, preserving the other draft.
        if ((row.cape ? options.cape : options.skin) == row.path) {
            auto draftSkin = state.skin, draftCape = state.cape;
            auto draftSlim = state.slim;
            state.skin = row.cape ? options.skin : "";
            state.cape = row.cape ? "" : options.cape;
            state.slim = options.skinSlim;
            Commit();
            state.skin = std::move(draftSkin);
            state.cape = std::move(draftCape);
            state.slim = std::move(draftSlim);
        } else
            options.Save();
        state.listedAt = {};
        state.stamp.erase(row.image.substr(7));
        deps.uiAssets.EraseHead(row.image.substr(7));
        state.previewKey.clear();
        return true;
    }

    void WardrobeController::UpdatePlayer(const wardrobe_ui::Layout& l) {
        using namespace wardrobe_ui;
        auto& p = state.panel;
        auto hit = [&](Rect r) {
            return in.click && r.Contains(in.gx, in.gy);
        };
        if (hit(l.actions[0])) {
            p.ClearResult();
            p.menu = Menu::Closed;
            return;
        }
        if ((hit(l.find) || p.find) && !p.lookup) {
            if (!ValidName(p.username))
                p.lookupMessage = "Enter a valid Java player username.";
            else {
                p.lookup = std::make_shared<Lookup>();
                p.lookupMessage = "Finding skin...";
                if (!deps.runWardrobeTask || !deps.runWardrobeTask([name = p.username, result = p.lookup] {
                        FetchSkin(name, *result);
                    })) {
                    p.lookup.reset();
                    p.lookupMessage = "Lookup unavailable";
                }
            }
        }
        p.find = false;
        if (p.lookup && !p.ready && p.lookup->finished.load()) {
            if (!p.lookup->error.empty()) {
                p.lookupMessage = p.lookup->error;
                p.lookup.reset();
                return;
            }
            Texture& tex = p.lookup->image;
            p.lookupMessage.clear();
            p.lookup->originalHeight = tex.height;
            if (tex.height == 32)
                UpgradeLegacySkinTexture(tex);
            // HUD sprites are cached by name. Changing the head pixels alone leaves the old sprite visible.
            if (state.lookupSerial)
                deps.uiAssets.EraseHead("ward:lookup:" + std::to_string(state.lookupSerial));
            p.lookup->portrait = "ward:lookup:" + std::to_string(++state.lookupSerial);
            RenderCard(p.lookup->portrait, &tex.pixels, tex.width, tex.height, p.lookup->slim, nullptr, 0, 0,
                       -25);
            p.ready = true;
            return;
        }
        if (p.ready && hit(l.star))
            p.pin = !p.pin;
        const bool add = hit(l.actions[2]);
        if (!p.ready || (!add && !hit(l.actions[1])))
            return;
        if (!add) {
            if (!state.download) {
                state.downloadLookup = p.lookup;
                state.download = platform::DownloadSkin("skin_" + p.username + ".png", p.lookup->png);
                p.lookupMessage.clear();
            }
            return;
        }
        const auto& dir = skinDir;
        std::error_code ec;
        fsys::create_directories(dir, ec);
        // A username may also be a reserved device name on Windows.
        const auto stem = dir + "/skin_" + p.username;
        std::string path = stem + ".png";
        for (int i = 2; fsys::exists(path, ec); ++i)
            path = stem + "_" + std::to_string(i) + ".png";
        if (ec || !file::Write(path, p.lookup->png)) {
            p.lookupMessage = "Could not save PNG";
            return;
        }
        if (p.pin)
            p.favorites.push_back("skin:local/" + fsys::path(path).filename().string());
        deps.options.wardrobeAuto[StampOf(path) + "|" + Stem(path)] = p.lookup->slim;
        p.ClearResult();
        p.Open(Tab::Skins);
        state.imported = path;
        state.listedAt = {};
    }

    WardrobeController::Outcome WardrobeController::UpdatePanel(bool rescan) {
        using namespace wardrobe_ui;
        auto& p = state.panel;
        if (state.download) {
            using platform::SkinSave;
            const auto result = state.download->load();
            if (result != SkinSave::Pending) {
                auto& message =
                    p.lookup && p.lookup == state.downloadLookup.lock() ? p.lookupMessage : p.message;
                switch (result) {
                case SkinSave::Saved:
                    message = "PNG saved";
                    break;
                case SkinSave::Downloads:
                    message = "Saved in Downloads/skins";
                    break;
                case SkinSave::PrivateDownloads:
                    message = "Saved in Perlin/Downloads/skins";
                    break;
                case SkinSave::Offered:
                    message = "Use the browser save link";
                    break;
                case SkinSave::Failed:
                    message = "Could not save PNG";
                    break;
                default:
                    break;
                }
                state.download.reset();
                state.downloadLookup.reset();
            }
        }
        auto& options = deps.options;
        const Layout l(in.guiW, in.guiH, &p);
        in.click = l.Click(p, in.gx, in.gy, in.click, in.down);
        const auto hit = [&](const Rect& r) {
            return r.Contains(in.gx, in.gy);
        };
        if (state.java && !rescan) {
            std::lock_guard lock(state.java->mutex);
            rescan = state.java->capes.size() != p.capeCount || state.java->ready != p.capesReady;
        }
        if (rescan) {
            ScanPanel();
            deps.overlaySignature.clear();
        }
        if (!state.imported.empty()) {
            (p.capeTarget ? state.cape : state.skin) = std::move(state.imported);
            state.imported.clear();
            if (p.capeTarget)
                p.capeTouched = true;
            state.yaw = p.capeTarget ? 202.f : -27.f;
            p.reveal = true;
            state.previewSource.clear();
            state.previewKey.clear();
        }
        View v;
        if (p.menu == Menu::Closed)
            for (int i = 0; i < int(l.tools.size()); ++i)
                if (hit(l.tools[i]))
                    v.toolHover = i;
        v.slim = SlimOf(state.skin);
        v.model = state.slim.contains(state.skin) ? (v.slim ? 2 : 1) : 0;
        const bool outfitChanged =
            state.skin != options.skin || state.cape != p.baseCape || state.slim != options.skinSlim;
        v.dirty =
            outfitChanged || options.wardrobeNames != p.names || options.wardrobeFavorites != p.favorites;
        const auto query = settings::Fold(p.search);
        const Row* active = nullptr;
        for (const auto& entry : state.collection) {
            const bool favorite =
                std::find(p.favorites.begin(), p.favorites.end(), entry.key) != p.favorites.end();
            const bool slim = entry.path.empty() ? entry.defaultRank == 2 : !entry.cape && SlimOf(entry.path);
            const auto it = p.names.find(entry.key);
            const auto& label = it == p.names.end() ? entry.label : it->second;
            if (query.empty()) {
                if (p.tab == Tab::Favorites ? !favorite : (p.tab == Tab::Capes) != entry.cape)
                    continue;
            } else if (!settings::Matches(
                           query, label + " " + entry.label +
                                      (entry.cape ? " capes"
                                       : slim     ? " skins slim"
                                                  : " skins classic") +
                                      (entry.BedrockOnly() ? " bedrock only"
                                       : entry.cape        ? " default java"
                                                           : " all java") +
                                      (favorite ? " favorites" : "") + (entry.path.empty() ? "" : " png ") +
                                      std::to_string(entry.width) + "x" + std::to_string(entry.height)))
                continue;
            auto& row = v.rows.emplace_back(entry);
            row.label = label;
            row.selected = entry.Builtin() && entry.path.empty()
                               ? state.skin.empty() && v.slim == (entry.defaultRank == 2)
                               : entry.path == (entry.cape ? state.cape : state.skin);
            row.slim = slim;
            row.favorite = favorite;
        }
        std::stable_sort(v.rows.begin(), v.rows.end(), [&](const Row& a, const Row& b) {
            return Before(a, b, p.sort);
        });
        v.Arrange(l.rowHeight, !query.empty() || p.tab == Tab::Favorites);
        const int viewport = l.list.h - 4;
        for (int i = 0; i < v.total; ++i) {
            const auto& row = v.rows[i];
            if (row.selected && row.cape == p.capeTarget) {
                v.position = i + 1;
                if (row.local)
                    active = &row;
                if (p.reveal)
                    p.scroll = float(row.y - (row.heading.empty() ? 0 : 17));
            }
        }
        v.canDownload = active && !active->cape;
        p.reveal = false;
        v.canRemove = active != nullptr;
        const float limit = float(std::max(0, v.height - viewport));
        bool consumed = p.menu != Menu::Closed;
        if (!consumed && hit(l.list) && !p.drag.active)
            p.scroll -= in.scroll * l.rowHeight;
        p.scroll = std::clamp(p.scroll, 0.f, limit);
        auto scrollbar = [&] {
            return ui::MakeScrollbar(l.list.x + l.list.w - 7, l.list.y + 2, viewport, v.height, p.scroll,
                                     limit, 12, 6);
        };
        v.bar = scrollbar();
        bool scrolling = !consumed && p.drag.Update(v.bar, in.gx, in.gy, in.click, in.down, p.scroll);
        if (scrolling)
            v.bar = scrollbar();
        if (!consumed && !scrolling && hit(l.list) && in.gx < v.bar.x && in.gy >= v.bar.top &&
            in.gy < v.bar.top + viewport) {
            int y = int(in.gy) - l.list.y - 2 + int(p.scroll);
            v.hover = v.HitRow(y);
            if (v.hover >= 0) {
                const auto& row = v.rows[v.hover];
                const int rowY = l.list.y + 2 + row.y - int(p.scroll);
                v.overStar = !row.NoCape() && hit(l.StarRect(rowY));
                v.overEdit = row.Editable() && hit(l.EditRect(rowY));
                v.overName = row.Editable() && hit(l.NameRect(l.list.y + 2 + row.y - int(p.scroll)));
            }
        }
        if (p.Editing()) {
            auto target = std::ranges::find(state.collection, p.editKey, &Row::key);
            if (target == state.collection.end())
                p.menu = Menu::Closed;
            else {
                if (in.click && p.menu == Menu::Edit) {
                    if (hit(l.actions[0]))
                        p.menu = Menu::Closed;
                    if (hit(l.actions[1]))
                        p.editName = p.editOriginal;
                    if (hit(l.actions[2]))
                        p.saveEdit = true;
                    if (hit(l.editStar))
                        p.editFavorite = !p.editFavorite;
                    if (p.editModel && hit(l.editArms))
                        p.armChoice = (p.armChoice + 1) % 3;
                }
                if (in.click && p.menu == Menu::Rename) {
                    auto row = std::ranges::find(v.rows, p.editKey, &Row::key);
                    if (row == v.rows.end() || !hit(l.NameRect(l.list.y + 2 + row->y - int(p.scroll))))
                        p.saveEdit = true;
                }
                if (p.saveEdit) {
                    p.Rename(target->label);
                    if (p.menu == Menu::Edit) {
                        if (!p.editFavorite)
                            std::erase(p.favorites, p.editKey);
                        else if (std::ranges::find(p.favorites, p.editKey) == p.favorites.end())
                            p.favorites.push_back(p.editKey);
                        if (p.editModel) {
                            if (!p.armChoice)
                                state.slim.erase(target->path);
                            else
                                state.slim[target->path] = p.armChoice == 2;
                        }
                    }
                    p.menu = Menu::Closed;
                    p.saveEdit = false;
                    deps.overlaySignature.clear();
                }
            }
        } else if (p.menu == Menu::Player)
            UpdatePlayer(l);
        else if (p.menu == Menu::Delete) {
            if (in.click && (hit(l.actions[0]) || hit(l.actions[2]))) {
                if (hit(l.actions[2]) && active && p.confirmation == active->key) {
                    if (!RemoveLocal(*active))
                        p.message = "Could not remove file";
                    else
                        p.message = "Removed from collection";
                }
                p.menu = Menu::Closed;
            }
        } else if (consumed) {
            int count = p.menu == Menu::Arms ? 3 : 4;
            for (int i = 0; i < count; ++i)
                if (hit(l.Choice(p.menu, i)))
                    v.choice = i;
            if (in.click) {
                if (v.choice >= 0) {
                    if (p.menu == Menu::Arms) {
                        if (!v.choice)
                            state.slim.erase(state.skin);
                        else
                            state.slim[state.skin] = v.choice == 2;
                    } else {
                        p.sort = Sort(v.choice);
                        p.scroll = 0;
                    }
                }
                p.menu = Menu::Closed;
            }
        } else if (in.click && !scrolling) {
            p.focused = hit(l.search);
            p.message.clear();
            if (p.focused) {
                if (!p.search.empty() && in.gx >= l.search.x + l.search.w - 55) {
                    p.search.clear();
                    p.scroll = 0;
                }
            } else if (hit(l.add) || hit(l.drop)) {
                bool cape = p.tab == Tab::Capes;
                if (!deps.pickFile(cape ? "cape" : "skin")) {
                    std::error_code ec;
                    deps.openUrl("file://" + fsys::absolute(cape ? capeDir : skinDir, ec).generic_string());
                }
            } else if (active && hit(l.tools[0])) {
                p.menu = Menu::Delete;
                p.confirmation = active->key;
            } else if (hit(l.tools[1]))
                p.menu = Menu::SortBy;
            else if (hit(l.tools[2])) {
                p.ClearResult();
                p.menu = Menu::Player;
            } else if (hit(l.tools[3]) && v.canDownload) {
                if (!state.download) {
                    const auto filename = fsys::path(active->path).filename().u8string();
                    state.downloadLookup.reset();
                    state.download = platform::DownloadSkin(std::string(filename.begin(), filename.end()),
                                                            file::Read(active->path));
                }
            } else if (hit(l.footer[0]) && v.dirty) {
                state.skin = options.skin;
                state.cape = p.baseCape;
                p.names = options.wardrobeNames;
                state.slim = options.skinSlim;
                p.favorites = options.wardrobeFavorites;
                p.reveal = true;
            } else if (hit(l.footer[1]) || hit(l.footer[2])) {
                if (v.dirty || hit(l.footer[2])) {
                    options.wardrobeFavorites = p.favorites;
                    options.wardrobeNames = p.names;
                    if (outfitChanged) {
                        if (!Commit())
                            return Outcome::Stay;
                        p.baseCape = state.cape;
                    } else
                        options.Save();
                }
                if (hit(l.footer[2])) {
                    state.init = false;
                    return Outcome::Done;
                }
            } else if (hit(l.arms))
                p.menu = Menu::Arms;
            else if (v.hover >= 0) {
                const auto& row = v.rows[v.hover];
                const bool twice = v.overName && p.lastNameClick == row.key &&
                                   in.now - p.lastClick < std::chrono::milliseconds(450);
                p.lastNameClick = v.overName && !twice ? row.key : std::string{};
                p.lastClick = in.now;
                if (twice || v.overEdit) {
                    p.menu = twice ? Menu::Rename : Menu::Edit;
                    p.editKey = row.key;
                    p.editName = row.label;
                    p.editOriginal = std::ranges::find(state.collection, row.key, &Row::key)->label;
                    p.saveEdit = false;
                    p.editFavorite = row.favorite;
                    p.editModel = !row.cape;
                    p.armChoice = state.slim.contains(row.path) ? (row.slim ? 2 : 1) : 0;
                    ui::TextEdit::Focused().Reset();
                    ui::TextEdit::Focused().Apply({.key = 'A', .ctrl = true}, p.editName);
                } else if (v.overStar) {
                    if (row.favorite)
                        std::erase(p.favorites, row.key);
                    else
                        p.favorites.push_back(row.key);
                } else {
                    p.capeTarget = row.cape;
                    if (row.cape)
                        p.capeTouched = true;
                    if (row.Builtin() && row.path.empty())
                        state.slim[""] = row.defaultRank == 2;
                    (row.cape ? state.cape : state.skin) = row.path;
                    state.yaw = row.cape ? 202.f : -27.f;
                    state.pitch = 7;
                    if (row.BedrockOnly())
                        p.message = "Bedrock Only";
                    if (row.cape && !row.path.empty() && !options.skinParts.cape)
                        p.message = "Cape hidden in Settings";
                }
            } else
                for (int i = 0; i < 3; ++i)
                    if (hit(l.tabs[i])) {
                        p.Open(Tab(i));
                        state.yaw = i == 1 ? 202.f : -27.f;
                        state.pitch = 7;
                    }
        }
        ui::WardrobeLayout layout;
        layout.prevW = l.preview.w;
        layout.prevH = l.preview.h;
        DragPreview(layout, p.menu == Menu::Closed && hit(l.stage) && !consumed);
        bool slim = SlimOf(state.skin);
        const auto key =
            PreviewKey(slim) + "|" + std::to_string(l.preview.w) + "x" + std::to_string(l.preview.h);
        if (key != state.previewKey) {
            if (state.skin.empty()) {
                haveSteve = slim && deps.uiAssets.Image("textures/entity/alex.png", steve);
                if (!haveSteve)
                    haveSteve = deps.uiAssets.Image("textures/entity/steve.png", steve);
                if (haveSteve && !slim)
                    EnsureDefaultCards();
            }
            RefreshPreview(key, slim, layout);
        }
        std::string signature = "wardrobe|" + key + "|" + ui::TextFieldPlain(p.search, p.focused) + "|" +
                                p.message + "|" + p.confirmation + "|" + p.lookupMessage + "|" +
                                ui::TextFieldPlain(p.username, p.menu == Menu::Player);
        for (int n : {int(p.tab), int(p.sort), int(p.menu), int(p.scroll), v.hover, int(v.overStar),
                      int(p.focused), int(v.dirty), int(v.canRemove), state.previewSerial, int(v.rows.size()),
                      v.choice, v.toolHover, v.model, int(p.pin), int(v.canDownload), int(p.ready)})
            signature += "|" + std::to_string(n);
        signature += "|" + p.capeStatus + "|" + p.editKey + "|" +
                     ui::TextFieldPlain(p.editName, p.Editing()) + "|" + std::to_string(p.armChoice) +
                     std::to_string(p.editFavorite) + std::to_string(v.overEdit);
        if (p.Editing()) {
            size_t caret, first, last;
            ui::TextEdit::Focused().State(p.editName, caret, first, last);
            signature += "|" + std::to_string(first) + "|" + std::to_string(last);
        }
        if (p.ready)
            signature += p.lookup->portrait;
        for (const auto& [key, name] : p.names)
            signature += "|" + key + "=" + name;
        for (const auto& row : v.rows)
            if (row.favorite)
                signature += "|" + row.key;
        if (signature != deps.overlaySignature || !deps.hud.Overlay().HasOverlay()) {
            deps.overlaySignature =
                in.click || (consumed && p.menu == Menu::Closed) ? std::string{} : signature;
            std::string error;
            if (!deps.hud.Overlay().SetOverlay(Draw(in.guiW, in.guiH, Layout(in.guiW, in.guiH, &p), p, v,
                                                    "mchead:ward:cur" + std::to_string(state.previewSerial)),
                                               error))
                Log("ui", "wardrobe screen: {}", error);
        }
        deps.hud.Overlay().MouseMove(in.gx, in.gy);
        deps.hud.UpdateOverlay(in.fbW, in.fbH, options.guiScale);
        return Outcome::Stay;
    }

    WardrobeController::Outcome WardrobeController::Update(const WardrobeFrame& frame) {
        in = frame;
        InitState();
        skinDir = paths::DataDir() + "/skins";
        capeDir = paths::DataDir() + "/capes";
        const auto previous = state.listedAt;
        RefreshListing();
        if (ui::UiExperiments())
            return UpdatePanel(previous != state.listedAt || state.collection.empty());
        haveSteve = deps.uiAssets.Image("textures/entity/steve.png", steve);
        EnsureDefaultCards();
        const std::string defaultName = TrOr("perlin.wardrobe.default", "Default");
        const Cards cards = BuildCards(defaultName);
        ui::WardrobeLayout layout = LayoutFor(cards);
        ScrollList(layout);
        if (state.line != layout.firstLine)
            layout = LayoutFor(cards);
        const bool overPreview = Inside(layout.prevX, layout.prevY, layout.prevW, layout.prevH);
        DragPreview(layout, overPreview);
        const bool slimNow = SlimOf(state.skin);
        const std::string previewKey = PreviewKey(slimNow);
        RefreshPreview(previewKey, slimNow, layout);
        ShowOverlay(cards, layout, previewKey, defaultName, slimNow);
        if (in.click && !overPreview)
            return HandleClick(cards, layout, slimNow);
        return Outcome::Stay;
    }
}
