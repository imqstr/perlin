#include "client/ui/UiAnimation.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/AssetServices.hpp"
#include "client/ui/Hud.hpp"
#include "client/ui/ChatRows.hpp"
#include "client/ui/ItemTooltip.hpp"
#include "client/systems/diagnostics/ProfileSettings.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/ui/GuiScale.hpp"
#include "client/ui/TenFont.hpp"
#include "client/ui/UiExpr.hpp"

#include "client/ui/HudRenderers.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"
#include "client/ui/SceneEmit.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include <unordered_set>

#include <algorithm>
#include <cstdio>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
#include "util/Log.hpp"
#include "util/FileIo.hpp"

namespace fs = std::filesystem;

namespace perlin::ui {
    namespace {
        // Whether any JSON UI file under these roots defines the hud_title_text control (as a key
        // "hud_title_text" or "hud_title_text@base").
        bool DefinesTitleText(const std::vector<std::string>& roots) {
            static constexpr std::string_view kKey = "\"hud_title_text";
            for (const auto& root : roots) {
                std::error_code ec;
                if (!fs::is_directory(root, ec))
                    continue;
                for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                    if (!it->is_regular_file(ec) || it->path().extension() != ".json")
                        continue;
                    std::ifstream in(it->path(), std::ios::binary);
                    const std::string text{std::istreambuf_iterator<char>(in),
                                           std::istreambuf_iterator<char>()};
                    for (size_t at = text.find(kKey); at != std::string::npos; at = text.find(kKey, at + 1)) {
                        const size_t next = at + kKey.size();
                        if (next >= text.size() || (text[next] != '"' && text[next] != '@'))
                            continue;
                        size_t colon = text.find('"', next);
                        if (colon == std::string::npos)
                            break;
                        colon = text.find_first_not_of(" \t\r\n", colon + 1);
                        if (colon != std::string::npos && text[colon] == ':')
                            return true;
                    }
                }
            }
            return false;
        }

        double Now() {
            using Clock = std::chrono::steady_clock;
            static const auto start = Clock::now();
            return std::chrono::duration<double>(Clock::now() - start).count();
        }

        bool Write(const fs::path& path, const std::string& text) {
            std::error_code ec;
            fs::create_directories(path.parent_path(), ec);
            std::ofstream f(path, std::ios::binary);
            if (!f)
                return false;
            f << text;
            return true;
        }
    }

    void EnsurePerlinOverlays(Node& root) {
        std::unordered_set<std::string> present;
        const auto collect = [&](const auto& self, const Node& node) -> void {
            if (const auto* r = node.props.Find("renderer"); r && r->IsString())
                present.insert(r->StringOrEmpty());
            if (node.gridTemplate)
                self(self, *node.gridTemplate);
            for (const auto& child : node.children)
                if (child)
                    self(self, *child);
        };
        collect(collect, root);

        struct OverlaySpec {
            const char* name;
            const char* renderer;
            int layer;
            bool fullSize;
        };
        static constexpr OverlaySpec kOverlays[] = {
            {"perlin_debug_overlay", "debug_renderer", 40, false},
            {"perlin_fire", "fire_renderer", 0, true},
            {"perlin_java_sidebar", "java_sidebar_renderer", 30, false},
            {"perlin_subtitles", "subtitle_renderer", 30, false},
        };
        for (const OverlaySpec& spec : kOverlays) {
            if (present.contains(spec.renderer))
                continue;
            auto node = std::make_unique<Node>();
            node->name = spec.name;
            node->path = root.path + "/" + spec.name;
            node->type = "custom";
            node->props.Set("renderer", json::Value(std::string(spec.renderer)));
            node->props.Set("layer", json::Value(static_cast<double>(spec.layer)));
            json::Value size = json::Value::MakeArray();
            if (spec.fullSize) {
                size.Push(json::Value(std::string("100%")));
                size.Push(json::Value(std::string("100%")));
            } else {
                size.Push(json::Value(0.0));
                size.Push(json::Value(0.0));
            }
            node->props.Set("size", std::move(size));
            root.children.push_back(std::move(node));
        }
    }

    std::vector<std::string> ExtractPackUi(const std::string& dataDir, const std::string& folder) {
        const TexturePack& pack = TexturePack::Instance();
        const fs::path root = fs::path(dataDir) / "cache" / folder;
        std::error_code ec;
        fs::remove_all(root, ec);
        std::vector<std::string> roots;
        if (!pack.Active())
            return roots;
        for (const std::string& rel : pack.ListFiles("ui", ".json")) {
            const std::vector<std::string> layers = pack.ReadTextLayers(rel);
            for (size_t i = 0; i < layers.size(); ++i) {
                const fs::path layer = root / std::to_string(i);
                if (i == roots.size())
                    roots.push_back((layer / "ui").string());
                const fs::path out = layer / rel;
                fs::create_directories(out.parent_path(), ec);
                std::ofstream(out, std::ios::binary | std::ios::trunc) << layers[i];
            }
        }
        return roots;
    }

    struct Hud::Prepared {
        std::unique_ptr<UiLibrary> library = std::make_unique<UiLibrary>();
        UiAssets images;
        bool imagesReady = false;
        std::unique_ptr<Node> tree, crosshair;
        std::vector<std::string> server, rules;
        std::shared_ptr<const Node> hudChatRows, openChatRows;
        std::vector<std::pair<unsigned, Texture>> glyphs;
        uint32_t generation = 0;
        uint64_t textureGeneration = 0;
        int slot = 0;
        size_t nodes = 0;
    };

    Hud::Hud() : texturePack(TexturePack::Instance()) {}
    Hud::~Hud() = default;

    void Hud::WriteDefaults() {
        const fs::path file = fs::path(dataDir) / "ui_defaults" / "_perlin_java.json";
        Write(file, resources::ReadRequiredText(resources::path::kJavaHudOverrides));
    }

    bool Hud::Initialize(RenderContext& renderer, const std::string& vanilla, const std::string& data_dir,
                         bool allowEmpty) {
        dataDir = data_dir;
        vanillaRoot = vanilla;
        if (!backend.Initialize(renderer))
            return false;
        WriteDefaults();
        Log("ui", "font: {}", UiAssets::Instance().LoadFont(dataDir));
        std::error_code ec;
        fs::create_directories(fs::path(dataDir) / "ui", ec);

        BindAssetServices(services);
        services.factoryTemplate = [this](DeferredFactory& factory) {
            BuildReport report;
            auto compiled = CompileFactory(*library, factory, report);
            for (const auto& missing : report.missingControls)
                Log("ui", "missing control {}", missing);
            return compiled;
        };
        services.anim = &animHost;
        services.animDef = [this](const std::string& ref, const std::string& ns) -> json::Value {
            return ResolveAnimation(*library, animCache, ref, ns);
        };
        data = std::make_unique<HudData>(state);
        RegisterHudRenderers(emitter, state, services);
        emitter.Register("cursor_renderer", [this](const LNode& n, SceneWriter&) {
            hudCursor = {n.ax + n.w * 0.5f, n.ay + n.h * 0.5f};
        });
        const bool built = Rebuild();
        return built || allowEmpty;
    }

    bool Hud::UnloadLevelUi(bool keepVanilla) {
        backend.UnloadDocuments();
        evalCache.Reset();
        animHost = AnimHost{};
        animCache.clear();
        state = HudState{};
        lastSignature = lastIncomingSignature = 0;
        lastEmitDigest = 0;
        cursorStale = true;
        hudCursor.reset();
        lastItemNameSerial = 0;
        // A pending file probe still owns a reference to the published library.
        // Leave it running when keeping that library. PollRebuild will consume it.
        if (keepVanilla && tree && builtPackDirsKnown && builtPackDirs.empty() && !reloadRequested &&
            !rebuildJob.valid() && serverPacksChangedAt < 0 &&
            serverPackGeneration == ServerPacks::Instance().Generation() &&
            publishedTextureGeneration == texturePack.Generation())
            return true;
        if (probeLaunched) {
            changeProbe.wait();
            probeLaunched = false;
        }
        tree.reset();
        crosshairTree.reset();
        library = std::make_unique<UiLibrary>();
        chatVisibilityExpressions.clear();
        hudChatRows.reset();
        openChatRows.reset();
        reloadRequested = true;
        return false;
    }

    void Hud::Shutdown() {
        backend.Shutdown();
        evalCache.Reset();
        tree.reset();
    }

    namespace {
        void DecodeGlyphPages(const std::string& vanillaRoot, const std::vector<std::string>& server,
                              std::vector<std::pair<unsigned, Texture>>& out) {
            // Later glyph pages replace earlier pages, matching the texture stack.
            const auto readDir = [&](const std::string& dir) {
                std::error_code ec;
                for (const auto& entry : fs::directory_iterator(fs::path(dir) / "font", ec)) {
                    const std::string name = entry.path().filename().string();
                    unsigned page = 0;
                    if (name.size() != 12 || !name.starts_with("glyph_") || name.substr(8) != ".png" ||
                        std::sscanf(name.c_str() + 6, "%2x", &page) != 1)
                        continue;
                    Texture t;
                    if (!LoadTexture(entry.path().string(), t))
                        continue;
                    out.emplace_back(page, std::move(t));
                }
            };
            readDir(vanillaRoot);
            auto& pack = TexturePack::Instance();
            for (const auto& path : pack.ListFiles("font", ".png")) {
                const auto name = fs::path(path).filename().string();
                unsigned page = 0;
                if (name.size() != 12 || !name.starts_with("glyph_") || name.substr(8) != ".png" ||
                    std::sscanf(name.c_str() + 6, "%2x", &page) != 1)
                    continue;
                Texture t;
                if (pack.Load(path, t))
                    out.emplace_back(page, std::move(t));
            }
            for (const auto& dir : server)
                readDir(dir);
        }
    }

    std::unique_ptr<Hud::Prepared> Hud::Prepare(std::string data, std::string vanilla,
                                                std::vector<std::string> server, uint32_t generation,
                                                uint64_t textureGeneration, int slot, bool prefetch) {
        auto ready = std::make_unique<Prepared>();
        ready->server = std::move(server);
        ready->generation = generation;
        ready->textureGeneration = textureGeneration;
        ready->slot = slot;
        using StageClock = std::chrono::steady_clock;
        auto stageStart = StageClock::now();
        const auto stage = [&] {
            const auto now = StageClock::now();
            const double ms = std::chrono::duration<double, std::milli>(now - stageStart).count();
            stageStart = now;
            return std::round(ms * 10.0) / 10.0;
        };
        DecodeGlyphPages(vanilla, ready->server, ready->glyphs);
        const double glyphMs = stage();
        std::vector<std::string> roots;
        for (size_t i = ready->server.size(); i-- > 0;)
            roots.push_back(ready->server[i] + "/ui");
        // Never overwrite files which the currently published library might
        // lazily read. Alternate two extraction roots, one per snapshot.
        std::ranges::copy(ExtractPackUi(data, slot ? "pack_ui_hud_1" : "pack_ui_hud_0"),
                          std::back_inserter(roots));
        const double extractMs = stage();
        roots.push_back(data + "/ui");
        roots.push_back(data + "/ui_defaults");
        roots.push_back(vanilla + "/ui");
        // Roots ahead of Perlin's defaults: server packs, the active resource pack, the data folder.
        const std::vector<std::string> packRoots(roots.begin(), roots.end() - 2);
        auto& library = *ready->library;
        library.DeferFormatColors();
        library.SetRoots(std::move(roots));
        if (!library.Scan()) {
            Log("ui", "no ui folder found under {}/ui (waiting for the Bedrock samples)", vanilla);
            return ready;
        }
        // Keep a pack's own title layout only when a pack actually defines hud_title_text; otherwise
        // the Java title placement applies even with server packs loaded (falling back to vanilla's
        // Bedrock placement put Java-style titles far from where Java draws them).
        library.PreservePackHud(DefinesTitleText(packRoots));
        const double scanMs = stage();
        const auto collectRules = [&](const auto& self, const Node& node) -> void {
            auto rules = ChatVisibilityRules(node.bindings);
            ready->rules.insert(ready->rules.end(), rules.begin(), rules.end());
            // Only plain chat labels/backgrounds; do not collect visibility from
            // additional card factories, whose inverse predicates select content.
            for (const auto& child : node.children) {
                if (child->name == "chat_background" || child->name == "chat_text" ||
                    child->name == "chat_item_stack" || child->name == "message_stack" ||
                    child->name == "text")
                    self(self, *child);
            }
        };
        for (const char* ref : {"hud.chat_label", "hud.chat_grid_item", "chat.messages_text"}) {
            BuildReport filterReport;
            auto label = BuildTree(library, ref, EngineRootVariables(), filterReport, true);
            if (!label)
                continue;
            collectRules(collectRules, *label);
            if (std::string_view(ref) == "hud.chat_grid_item")
                ready->hudChatRows = TakeChatRows(*label);
            else if (std::string_view(ref) == "chat.messages_text")
                ready->openChatRows = TakeChatRows(*label);
        }
        const double rulesMs = stage();
        BuildReport report;
        auto built = BuildTree(library, "hud.hud_screen", EngineRootVariables(), report, true);
        for (const std::string& problem : library.Problems())
            Log("ui", "{}", problem);
        for (const std::string& missing : report.missingControls)
            Log("ui", "missing control {}", missing);
        ready->tree = std::move(built);
        if (ready->tree) {
            EnsurePerlinOverlays(*ready->tree);
            PrepareHudBindings(*ready->tree);
            BuildReport crossReport;
            ready->crosshair = BuildTree(library, "hud_crosshair.hud_crosshair_screen", EngineRootVariables(),
                                         crossReport, true);
        }
        ready->nodes = report.nodes;
        const double buildMs = stage();
        // Only prefetch literal, relative HUD resources. Dynamic bindings and oversized
        // images keep the normal on-demand path. Preserve first-use order.
        if (prefetch && ready->tree) {
            std::vector<std::string> paths;
            std::unordered_set<std::string> seen;
            const auto collect = [&](const auto& self, const Node& node) -> void {
                if (paths.size() >= 192)
                    return;
                if (const auto* value = node.props.Find("texture"); value && value->IsString()) {
                    const auto& path = value->StringOrEmpty();
                    if (path.starts_with("textures/") && path.size() <= 256 && !path.contains("..") &&
                        !path.contains('\0') && path.find_first_of(":\\$#()") == std::string::npos &&
                        seen.insert(path).second)
                        paths.push_back(path);
                }
                if (node.gridTemplate)
                    self(self, *node.gridTemplate);
                for (const auto& child : node.children)
                    if (child)
                        self(self, *child);
            };
            collect(collect, *ready->tree);
            try {
                ready->images.PrepareHudImages(vanilla, paths);
                ready->imagesReady = true;
            } catch (const std::exception& e) {
                // Optional prefetch must not prevent a valid tree from being published.
                Log("ui", "HUD image prefetch skipped: {}", e.what());
            }
        }
        const double warmMs = stage();
        Log("ui",
            "hud prepared: glyphs {} ms, pack ui {} ms, scan {} ms, chat rules {} ms, build {} ms, images {} ms",
            glyphMs, extractMs, scanMs, rulesMs, buildMs, warmMs);
        return ready;
    }

    bool Hud::Publish(std::unique_ptr<Prepared> ready) {
        if (!ready || !ready->tree)
            return false;
        if (ready->imagesReady)
            UiAssets::Instance().PublishHudImages(ready->images);
        evalCache.Reset();
        tree = std::move(ready->tree);
        crosshairTree = std::move(ready->crosshair);
        library = std::move(ready->library);
        library->PublishFormatColors();
        chatVisibilityExpressions = std::move(ready->rules);
        hudChatRows = std::move(ready->hudChatRows);
        openChatRows = std::move(ready->openChatRows);
        builtPackDirs = std::move(ready->server);
        builtPackDirsKnown = true;
        packUiSlot = ready->slot;
        publishedTextureGeneration = ready->textureGeneration;
        serverPackGeneration = ready->generation;
        serverPacksChangedAt = -1.0;
        auto& font = McFont::Instance();
        font.ClearGlyphPages();
        for (auto& [page, t] : ready->glyphs)
            font.AddGlyphPage(page, t.pixels, t.width, t.height);
        if (!ready->glyphs.empty())
            Log("ui", "glyph pages: {} loaded", ready->glyphs.size());
        cursorEmitter.Register("cursor_renderer", [this](const LNode& n, SceneWriter&) {
            screenCursor = {n.ax + n.w * 0.5f, n.ay + n.h * 0.5f};
        });
        cursorStale = true;
        lastSignature = 0;
        lastEmitDigest = 0;
        animCache.clear();
        animHost.recs.clear();
        animHost.bindingRecs.clear();
        animHost.destroyed.clear();
        rebuilds++;
        Log("ui", "hud built: {} controls from {} files", ready->nodes, library->FileCount());
        return true;
    }

    bool Hud::Rebuild() {
        auto& packs = ServerPacks::Instance();
        const auto generation = packs.Generation();
        return Publish(Prepare(dataDir, vanillaRoot, packs.Directories(), generation,
                               texturePack.Generation(), 1 - packUiSlot, false));
    }

    bool Hud::PollRebuild() {
        auto& packs = ServerPacks::Instance();
        if (rebuildJob.valid()) {
            if (rebuildJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;
            std::unique_ptr<Prepared> ready;
            try {
                ready = rebuildJob.get();
            } catch (const std::exception& e) {
                Log("ui", "background HUD preparation failed: {}", e.what());
            }
            if (ready && !reloadRequested && !packs.Mounting() && ready->generation == packs.Generation() &&
                ready->textureGeneration == texturePack.Generation()) {
                if (!ready->tree)
                    return false;
                auto& assets = UiAssets::Instance();
                assets.ClearItemCache();
                assets.LoadFont(dataDir);
                backend.ReloadTextures();
                return Publish(std::move(ready));
            }
            reloadRequested = true;
        }
        if (!reloadRequested || packs.Mounting() || probeLaunched)
            return false;
        const uint32_t generation = packs.Generation();
        auto server = packs.Directories();
        if (packs.Generation() != generation || packs.Mounting())
            return false;
        const auto textureGeneration = texturePack.Generation();
        reloadRequested = false;
        // A manual reload may already cover the generation waiting for debounce.
        if (generation == serverPackGeneration)
            serverPacksChangedAt = -1.0;
        rebuildJob = std::async(std::launch::async, &Hud::Prepare, dataDir, vanillaRoot, std::move(server),
                                generation, textureGeneration, 1 - packUiSlot, true);
        return false;
    }

    int Hud::Update(const HudState& incoming, int fbW, int fbH, int guiScaleOption) {
        if (!backend.Ready())
            return 1;
        const uint64_t incomingSignature = HudSignature(incoming);
        const bool stateChanged = incomingSignature != lastIncomingSignature;
        lastIncomingSignature = incomingSignature;
        if (stateChanged)
            state = incoming;
        if (incoming.itemNameSerial != lastItemNameSerial) {
            lastItemNameSerial = incoming.itemNameSerial;
            for (auto it = animHost.recs.begin(); it != animHost.recs.end();)
                it = it->first.contains("item_name") || it->first.contains("item_text")
                         ? animHost.recs.erase(it)
                         : std::next(it);
            lastSignature = 0;
            lastEmitDigest = 0;
        }

        scale = JavaGuiScale(fbW, fbH, guiScaleOption);
        const float newW = static_cast<float>(ScaledGuiExtent(fbW, scale));
        const float newH = static_cast<float>(ScaledGuiExtent(fbH, scale));
        const bool resized = newW != guiW || newH != guiH || fbW != lastFbW || fbH != lastFbH;
        guiW = newW;
        guiH = newH;
        state.guiW = guiW;
        state.guiH = guiH;
        if (resized)
            lastIncomingSignature = 0;
        lastFbW = fbW;
        lastFbH = fbH;
        backend.Resize(static_cast<int>(guiW), static_cast<int>(guiH), scale);

        const double now = Now();
        bool rebuilt = false;
        auto& serverPacks = ServerPacks::Instance();
        if (const uint32_t packs = serverPacks.Generation(); packs != serverPackGeneration) {
            serverPackGeneration = packs;
            serverPacksChangedAt = now;
        }

        if (serverPacksChangedAt >= 0.0 && now - serverPacksChangedAt > 0.3 && !serverPacks.Mounting()) {
            serverPacksChangedAt = -1.0;
            // A new generation can replace files in an existing extraction directory.
            reloadRequested = true;
        }
        if (probeLaunched && changeProbe.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            reloadRequested = changeProbe.get() || reloadRequested;
            probeLaunched = false;
        }
        if (!tree && !rebuildJob.valid() && !probeLaunched && now - sinceCheck > 3.0) {
            sinceCheck = now;
            reloadRequested = true;
        }
        if (!reloadRequested && !rebuildJob.valid() && !probeLaunched && now - sinceCheck > 3.0) {
            sinceCheck = now;
            changeProbe = std::async(std::launch::async, [lib = library.get()] {
                return lib->Changed();
            });
            probeLaunched = true;
        }
        rebuilt = PollRebuild();
        if (!tree)
            return scale;
        if (cursorStale || resized || rebuilt) {
            cursorStale = false;
            screenCursor.reset();
            if (crosshairTree) {
                UiServices crossServices = services;
                crossServices.anim = nullptr;
                auto crossEvaluated = EvaluateTree(*crosshairTree, *data, crossServices, guiW, guiH);
                cursorEmitter.Emit(*crossEvaluated, guiW, guiH);
            } else {
                screenCursor = {guiW * 0.5f, guiH * 0.5f};
            }
        }

        animHost.now = now;
        const bool animTick = animHost.animating && now - lastAnimEval >= 1.0 / 60.0;
        // The viewport is checked separately above. Reuse the input fingerprint
        // instead of traversing chat, hotbar and scoreboard twice on every change.
        const uint64_t signature = incomingSignature;
        const uint64_t currentFontVersion = uint64_t(McFont::Instance().Version()) + TenFont::Revision();
        if (!rebuilt && !resized && !animTick && signature == lastSignature &&
            fontVersion == currentFontVersion && filterVersion == HudFilterVersion()) {
            backend.Update();
            return scale;
        }
        lastSignature = signature;
        lastAnimEval = now;
        fontVersion = currentFontVersion;
        filterVersion = HudFilterVersion();

        // Language, fonts and UI assets are read outside HudData; a change rebuilds every control.
        services.contentGeneration = (i18n::Lang::Get().Version() << 32) ^ UiAssets::Instance().Generation() ^
                                     (fontVersion << 8) ^ filterVersion;
        const LNode* evaluated;
        {
            frame::ProfileScope profile(frame::Profiler::HudLayout);
            // With PERLIN_PROFILE, slow HUD passes report which controls had to be
            // rebuilt and why, so a pack's expensive bindings can be found.
            static const bool explain = diagnostics::Profile().enabled;
            evalCache.collectVolatileReasons = explain;
            const auto start = std::chrono::steady_clock::now();
            evaluated = EvaluateTree(*tree, *data, services, evalCache, guiW, guiH);
            if (explain) {
                const double ms =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                        .count();
                static auto lastReport = std::chrono::steady_clock::time_point{};
                if (ms > 4.0 && std::chrono::steady_clock::now() - lastReport > std::chrono::seconds(2)) {
                    lastReport = std::chrono::steady_clock::now();
                    std::string reasons;
                    for (size_t i = 0; i < evalCache.volatileReasons.size() && i < 6; ++i)
                        reasons += " " + evalCache.volatileReasons[i].first + "=" +
                                   std::to_string(evalCache.volatileReasons[i].second);
                    Log("profile", "hud layout {} ms: rebuilt {} reused {} (anim {}, signature {}){}",
                        std::round(ms * 10.0) / 10.0, evalCache.rebuiltControls, evalCache.reusedControls,
                        animTick, signature != 0, reasons);
                }
            }
        }
        if (!evaluated)
            return scale;
        SceneDoc document;
        {
            frame::ProfileScope profile(frame::Profiler::HudScene);
            // An animation tick that changed nothing visible (settled tracks, transparent
            // loading bars): keep last frame's scene and its uploaded draw data.
            const uint64_t digest = CachedLayoutDigest(evalCache);
            if (!rebuilt && !resized && dumped && digest == lastEmitDigest &&
                signature == lastEmitSignature) {
                backend.Update();
                return scale;
            }
            lastEmitDigest = digest;
            lastEmitSignature = signature;
            hudCursor.reset();
            document = emitter.Emit(*evaluated, guiW, guiH);
            AppendScreenAnimation(state, document);
            document.scene.opacityPercent = state.hudOpacity;
            document.scene.textBackdrop = state.hudTextBackground;
            document.scene.contrast = state.hudContrast;
            if (state.fpsCounter > 0 && state.visible) {
                SceneBuilder counter(document.scene.nodes);
                auto& label = kit::Label(counter, 4, 4, 80, "clip",
                                         kit::Plain(std::to_string(state.fpsCounter) + " fps"));
                label.family = "minecraft-shadow";
                label.h = 11;
                label.z = "100";
            }
            if (state.chatOpen && !state.chatTooltip.empty()) {
                SceneBuilder tooltip(document.scene.nodes);
                AddTooltip(tooltip, {{state.chatTooltip}}, state.chatTooltipX, state.chatTooltipY,
                           static_cast<int>(guiW), static_cast<int>(guiH));
            }
        }
        std::string error;
        if (!backend.SetDocument(std::move(document), error)) {
            Log("ui", "{}", error);
        }
        if (!dumped || rebuilt) {
            dumped = true;
            Write(fs::path(dataDir) / "ui_generated" / "hud.txt", DumpScene(LastDocument()));
            for (const std::string& u : emitter.UnknownRenderers())
                Log("ui", "custom renderer not implemented: {}", u);
        }
        backend.Update();
        return scale;
    }

    void Hud::UpdateOverlay(int fbW, int fbH, int guiScaleOption) {
        if (!backend.Ready())
            return;
        scale = JavaGuiScale(fbW, fbH, guiScaleOption);
        backend.Resize(ScaledGuiExtent(fbW, scale), ScaledGuiExtent(fbH, scale), scale);
        backend.Update();
    }

    void Hud::Render() {
        if (!backend.Ready() || (!tree && !backend.HasOverlay() && !backend.HasExitOverlay()))
            return;
        backend.Render();
    }
}
