#include "client/systems/model/PauseNavigation.hpp"
#include "SettingsIcons.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/systems/particle/ParticleSystem.hpp"
#include "client/ui/SettingInfo.hpp"
#include "OptionsModel.hpp"
#include "client/systems/resources/BundledShaderPack.hpp"
#include "util/Utf8.hpp"
#include "client/systems/javashaders/ShaderScreens.hpp"

namespace perlin::screen {
    using settings::Page;

    void PauseScreen::CommitPanelPacks() {
        if (panel.changed.test(static_cast<size_t>(Page::Resources))) {
            packUi.pending = panel.pendingResources;
            packUi.pendingInit = true;
            services.commitTexturePacks();
        }
        if (panel.changed.test(static_cast<size_t>(Page::Shaders)) &&
            services.options.shaderPack != panel.pendingShader) {
            services.options.shaderPack = panel.pendingShader;
            services.applyShaderPack();
        }
    }

    void PauseScreen::BuildSettingsPanel(OptionsModel& out, PauseFrame& frame) {
        auto& opts = services.options;
        if (!panelSaved) {
            panelSaved = std::make_unique<Options>(opts);
            for (int i = 0; i < settings::count; ++i)
                services.uiAssets.SetHead("settings:" + std::to_string(i), settings::Icon(i));
            panel.pendingResources = opts.texturePacks;
            panel.pendingShader = opts.shaderPack;
            optionsUi.scroll = 0;
            optionsUi.signature.clear();
        }
        if (!panel.changed.test(static_cast<size_t>(Page::Shaders))) panel.pendingShader = opts.shaderPack;
        if (!panel.changed.test(static_cast<size_t>(Page::Resources))) panel.pendingResources = opts.texturePacks;
        if (opts.language != panel.language) {
            panel.language = opts.language;
            panel.descriptions.clear();
        }
        const auto query = settings::Fold(panel.search);
        const auto wants = [&](Page page) {
            return !query.empty() || panel.page == page;
        };
        OptionsModel m;
        m.panel = true;
        m.navigate = out.navigate;
        if (wants(Page::Perlin) || wants(Page::Performance)) {
            m.Group(Page::Performance, "Rendering");
            BuildPerlinOptions(m, frame);
        }
        if (wants(Page::Video) || wants(Page::Quality) || wants(Page::Animations) || wants(Page::Hud) ||
            wants(Page::Performance) || wants(Page::Mouse) || wants(Page::Perlin)) {
            m.Group(Page::Video, "Display");
            BuildVideoOptions(m, frame);
        }
        if (wants(Page::Video)) {
            m.Group(Page::Video, "Camera");
            OptionsModel main;
            BuildMainOptions(main, frame);
            m.rows.push_back(std::move(main.rows.front()));
            m.rows.back().keywords = "field of view camera";
        }
        if (wants(Page::Audio) || wants(Page::Accessibility)) {
            m.Group(Page::Audio, "Volume");
            BuildSoundOptions(m, frame);
        }
        if (wants(Page::Chat)) {
            m.Group(Page::Chat, "Appearance");
            BuildChatOptions(m, frame);
        }
        if (wants(Page::Appearance) || wants(Page::Hud)) {
            m.Group(Page::Appearance, "Player");
            BuildSkinOptions(m, frame);
        }
        if (wants(Page::Hud)) {
            m.Group(Page::Hud, "Visibility");
            m.Toggle("Show HUD", opts.showHud);
        }
        const int savedTab = optionsUi.controlsTab;
        for (int i = 0; i < 3; ++i) {
            const Page page = std::array{Page::Mouse, Page::Controller, Page::Touch}[i];
            if (!wants(page))
                continue;
            optionsUi.controlsTab = i;
            m.Group(page, i == 0 ? "Mouse & Movement" : i == 1 ? "Gamepad" : "Touch Controls");
            BuildControlsOptions(m, frame);
        }
        optionsUi.controlsTab = savedTab;
        if (wants(Page::Particles)) {
            m.Group(Page::Particles, "Sources");
            m.Toggle("Resource Pack Particles", opts.packParticles);
            using K = particle::Kind;
            const std::pair<K, const char*> kinds[] = {
                {K::Terrain, "Block Breaking"}, {K::Smoke, "Smoke"}, {K::LargeSmoke, "Large Smoke"},
                {K::Flame, "Flames"}, {K::Lava, "Lava"}, {K::Heart, "Hearts"}, {K::Angry, "Angry Villager"},
                {K::Happy, "Happy Villager"}, {K::Note, "Note Blocks"}, {K::Bubble, "Bubbles"},
                {K::Splash, "Water Splashes"}, {K::Poof, "Poof"}, {K::Crit, "Critical Hits"},
                {K::Dust, "Dust"}, {K::Drip, "Drips"}, {K::Totem, "Totem"}
            };
            m.Group(Page::Particles, "Individual Effects");
            for (auto [kind, label] : kinds) {
                const unsigned bit = 1u << static_cast<unsigned>(kind);
                m.rows.emplace_back(label, options_detail::OnOff(!(opts.hiddenParticleKinds & bit)), -1.f,
                                    [&opts, bit](float, bool click) {
                                        if (click)
                                            opts.hiddenParticleKinds ^= bit;
                                    });
                m.rows.back().toggle = true;
            }
        }
        if (wants(Page::Language)) {
            m.Group(Page::Language, "Game Language");
            for (const auto& lang : i18n::Lang::Get().Languages()) {
                m.rows.emplace_back(lang.name.empty() ? lang.code : lang.name,
                                    opts.language == lang.code ? "Selected" : "Select", -1.f,
                                    [this, code = lang.code](float, bool click) {
                                        if (!click)
                                            return;
                                        services.options.language = code;
                                        i18n::Lang::Get().Configure(services.uiAssets.VanillaRoot(),
                                                                    paths::DataDir(), code);
                                        signature.clear();
                                    });
                m.rows.back().keywords = lang.code + " locale translation";
            }
            if (m.rows.back().header)
                m.Nav("Language...", options_page::kLanguage);
        }
        const int savedDevice = optionsUi.bindDevice;
        const int capture = optionsUi.bindCapture;
        for (int device : {0, 1}) {
            if (!wants(device ? Page::Controller : Page::Bindings)) continue;
            optionsUi.bindCapture = device == savedDevice ? capture : -1;
            optionsUi.bindDevice = device;
            UpdateKeybindPage(frame, &m);
        }
        optionsUi.bindDevice = savedDevice;
        optionsUi.bindCapture = capture;
        // The original pack browser shares one directory cache. Keep separate snapshots
        // here so a global query never alternates disk scans on each frame.
        const auto scan = [&](bool resource) {
            auto& deadline = resource ? panel.scanResources : panel.scanShaders;
            const auto dir = paths::DataDir() + (resource ? "/texturepacks" : "/shaderpacks");
            if (frame.now >= deadline) {
                ListPacks(frame.now, dir, resource);
                (resource ? panel.resources : panel.shaders) = packUi.foundCache;
                deadline = frame.now + std::chrono::seconds(1);
            }
            m.rows.emplace_back("Pack Folder", "Open", -1.f, [this, dir](float, bool) { OpenPackFolder(dir); });
            m.rows.back().action = true;
            m.rows.back().keywords = "import install files";
            return dir;
        };
        if (wants(Page::Shaders)) {
            m.Group(Page::Shaders, "Shader Library");
            scan(false);
            if (!services.javaPackPending.empty()) {
                m.rows.emplace_back(frame.live ? "Loading block textures..." : "Loads when you join a world",
                                    "", -1.f, nullptr, false, true);
            } else if (services.renderer) {
                const auto load = services.renderer->JavaShaderPackLoad();
                if (load.active)
                    m.rows.emplace_back("Compiling shaders", std::to_string(load.done) + "/" +
                                        std::to_string(load.total), -1.f, nullptr, false, true);
                else if (!services.renderer->JavaShaderPackError().empty() && !opts.shaderPack.empty()) {
                    m.rows.emplace_back("Shader error", "", -1.f, nullptr, false, true);
                    m.rows.back().description = services.renderer->JavaShaderPackError();
                }
            }
            auto shader = [&](std::string name) {
                m.rows.emplace_back(name.empty() ? std::string("No Shaders") : name,
                    name == panel.pendingShader ? "Selected" : "Select", -1.f,
                    [this, name](float, bool) { panel.pendingShader = name; });
                m.rows.back().keywords = "shader pack java graphics";
            };
            shader({});
            shader(kBundledPackName);
            shader(kPathTracingPackName);
            for (const auto& name : panel.shaders)
                if (name != kBundledPackName && name != kPathTracingPackName) shader(name);
            if (!opts.shaderPack.empty() && opts.shaderPack == panel.pendingShader) {
                m.Nav("Shader Pack Settings", options_page::kShaderSettings);
                // Keep the pack's own editor for profiles, dependencies and reloads.
                if (!query.empty()) {
                    auto& terms = m.rows.back().keywords;
                    if (services.renderer && services.renderer->JavaShaderPackActive()) {
                        if (auto pack = services.renderer->JavaShaderPackInstance())
                            for (const auto& option : pack->Options())
                                terms += " " + option.name + " " + jshader::OptionLabel(*pack, option.name);
                    } else {
                        for (const auto& option : services.packCache.Settings(opts.shaderPack))
                            terms += " " + option.id + " " + option.label + " " + option.group;
                        for (const auto& preset : services.packCache.Presets(opts.shaderPack))
                            terms += " " + preset.name;
                    }
                }
            }
        }
        if (wants(Page::Resources)) {
            m.Group(Page::Resources, "Texture Library");
            const auto dir = scan(true);
            auto& active = panel.pendingResources;
            m.Group(Page::Resources, "Active (highest priority first)");
            auto packRow = [&](const std::string& name, bool enabled, size_t index) {
                auto& cache = panel.descriptions;
                const auto id = dir + "/" + name;
                if (!cache.contains(id)) {
                    const auto& meta = PackMetaFor(dir, name);
                    cache[id] = EnsureUtf8(meta.name.empty() ? name : meta.name);
                    cache[id + "/description"] = meta.description;
                }
                m.rows.emplace_back(cache.at(id), enabled ? "Active" : "Enable", -1.f,
                    [this, name](float, bool) {
                        auto& list = panel.pendingResources;
                        list.insert(list.begin(), name);
                    });
                auto& row = m.rows.back();
                row.description = cache.at(id + "/description");
                row.keywords = name + " texture pack";
                if (enabled) row.value = std::to_string(index + 1) + "  Active";
                if (!enabled) return;
                row.items = {"Disable"};
                if (index) row.items.push_back("Move Up");
                if (index + 1 < active.size()) row.items.push_back("Move Down");
                row.choice = true;
                row.select = [this, index](int item) {
                    auto& list = panel.pendingResources;
                    if (!item) list.erase(list.begin() + index);
                    else if (index && item == 1) std::swap(list[index], list[index - 1]);
                    else if (index + 1 < list.size()) std::swap(list[index], list[index + 1]);
                };
            };
            for (size_t i = 0; i < active.size(); ++i) packRow(active[i], true, i);
            m.rows.emplace_back("Default Resources", "Built-in", -1.f, nullptr, false, true);
            m.Group(Page::Resources, "Available");
            for (const auto& name : panel.resources)
                if (std::find(active.begin(), active.end(), name) == active.end()) packRow(name, false, 0);
        }
        if (wants(Page::Storage)) {
            m.Group(Page::Storage, "Local Data");
            m.Nav("Manage Storage", options_page::kStorage);
            m.rows.back().keywords = "cache worlds delete downloads size disk";
        }
        if (wants(Page::World)) {
            m.Group(Page::World, "Game");
            if (frame.live && !frame.live->IsJava())
                BuildWorldOptions(m, frame);
            else
                m.rows.emplace_back("Available in a Bedrock world", "", -1.f, nullptr, false, true);
        }

        Page page = Page::Video;
        std::string section;
        std::array<std::vector<OptRow>, settings::count> pages;
        for (auto& row : m.rows) {
            if (row.header) {
                if (!row.section.empty())
                    page = row.category;
                section = row.label;
                continue;
            }
            if (row.tab || !wants(page) || row.label.empty())
                continue;
            row.category = page;
            row.section = section;
            if (row.description.empty() && page != Page::Resources && page != Page::Language && !row.action) {
                auto [cached, inserted] = panel.descriptions.try_emplace(row.label);
                if (inserted) {
                    ui::SettingInfo info;
                    if (ui::FindSettingInfo(row.label, info))
                        cached->second = std::move(info.description);
                }
                row.description = cached->second;
            }
            if (row.label == "Max Framerate" || row.label == "Max Real Framerate")
                row.keywords += " fps limit frame rate";
            if (page == Page::Performance && row.label == "Upscaler")
                row.items = {"OFF", "Bilinear", "Bicubic", "FSR 1.0", "Temporal"};
            if (page == Page::Performance && row.label == "Frame Generation")
                row.items = {options_detail::OnOff(false), "Up to 2x", "Up to 3x", "Up to 4x"};
            if (page == Page::Performance && row.label == "Anti-aliasing")
                row.items = {"OFF", "1", "2", "4", "8", "16"};
            if (page == Page::Quality && row.label == "Shadow Quality")
                row.items = {"Off", "Low", "Medium", "High", "Ultra"};
            if (!row.items.empty() && row.fraction >= 0) {
                row.select = [set = std::move(row.apply), last = float(row.items.size() - 1)](int i) {
                    set(i / last, true);
                };
                row.fraction = -1;
                row.choice = true;
                row.numericInput = false;
            }
            if (!query.empty())
                for (const auto& item : row.items) row.keywords += " " + item;
            if (page == Page::Performance && row.label == "Renderer") {
                row.label = "Graphics API";
                row.keywords += " renderer graphics api backend gpu";

                row.description = "Changes take effect on restart.";
                row.numericInput = false;
            }
            if (page == Page::Video && row.keywords == "field of view camera") {
                row.label = i18n::TrOr("options.fov", "Field of View");
                row.keywords += " fov";
            }
            if (row.label == "VSync")
                row.keywords = "vertical sync tearing";
            if (row.label == "Anti-aliasing")
                row.keywords = "aa msaa antialiasing";
            if (row.label == "Jump Tilt")
                row.description = "Tilt the camera when jumping and landing.";
            if (row.label == "Bedrock Animations")
                row.description = "Use Bedrock movement and item animations.";
            if (row.label == "Internal Render Scale")
                row.keywords = "resolution";
            const auto index = static_cast<size_t>(page);
            const std::string title = settings::categories[index].name;
            size_t group = index;
            while (group && !*settings::categories[group].group)
                --group;
            if (!query.empty() &&
                !settings::Matches(query, settings::categories[group].group + std::string(" ") + title + " " +
                                              section + " " + row.label + " " + row.keywords + " " +
                                              row.description))
                continue;
            pages[index].push_back(std::move(row));
        }
        for (auto& rows : pages) {
            // Keep each section contiguous even when controls come from different builders.
            std::vector<std::string> order;
            for (const auto& row : rows)
                if (std::find(order.begin(), order.end(), row.section) == order.end())
                    order.push_back(row.section);
            if (!rows.empty() && rows.front().category == Page::Animations)
                std::rotate(order.begin(), std::find(order.begin(), order.end(), "Camera"), order.end());
            std::stable_sort(rows.begin(), rows.end(), [&](const auto& a, const auto& b) {
                return std::find(order.begin(), order.end(), a.section) <
                       std::find(order.begin(), order.end(), b.section);
            });
            std::string previous;
            for (auto& row : rows) {
                if (previous != row.section) {
                    previous = row.section;
                    out.Header(query.empty()
                                   ? previous
                                   : std::string(settings::categories[static_cast<int>(row.category)].name) +
                                         " / " + previous);
                }
                out.rows.push_back(std::move(row));
            }
        }
    }

    void PauseScreen::RestorePanelPage(Page page, const Options& saved, PauseFrame& frame) {
        auto& o = services.options;
        // Restrict restores to editable fields. Never roll back the session, accounts or pack state.
        switch (page) {
        case Page::Resources:
            panel.pendingResources = saved.texturePacks;
            break;
        case Page::Shaders:
            panel.pendingShader = saved.shaderPack;
            break;
        case Page::Video:
            o.fullscreenMode = saved.fullscreenMode;
            o.fullscreen = saved.fullscreen;
            o.vsync = saved.vsync;
            o.maxFps = saved.maxFps;
            o.backgroundFps = saved.backgroundFps;
            o.guiScale = saved.guiScale;
            o.gamma = saved.gamma;
            o.fov = saved.fov;
            o.renderDistance = saved.renderDistance;
            if (frame.live) {
                frame.live->SetChunkRadius(o.renderDistance);
                frame.live->SetMaxViewDistance(std::max(32, o.renderDistance));
                frame.live->RequestChunkRadiusNow();
            }
            break;
        case Page::Quality:
            o.fancyGraphics = saved.fancyGraphics;
            o.betterGrass = saved.betterGrass;
            o.cullInnerLeaves = saved.cullInnerLeaves;
            o.customSkies = saved.customSkies;
            o.glass = saved.glass;
            o.clouds = saved.clouds;
            o.cloudRange = saved.cloudRange;
            o.renderingStyle = saved.renderingStyle;
            o.lightingStyle = saved.lightingStyle;
            o.bedrockLightingStyle = saved.bedrockLightingStyle;
            o.bedrockBetterGrass = saved.bedrockBetterGrass;
            o.shadowQuality = saved.shadowQuality;
            o.shadowDistance = saved.shadowDistance;
            o.shadowEntities = saved.shadowEntities;
            o.shadows = saved.shadows;
            o.bloom = saved.bloom;
            o.heldLight = saved.heldLight;
            o.dynamicLights = saved.dynamicLights;
            break;
        case Page::Performance:
            o.renderer = saved.renderer;
            o.renderResolution = saved.renderResolution;
            o.antiAliasing = saved.antiAliasing;
            o.androidAdaptive = saved.androidAdaptive;
            o.upscalerUserSelected = saved.upscalerUserSelected;
            o.upscaler = saved.upscaler;
            o.upscaleTargetFps = saved.upscaleTargetFps;
            o.upscaleSharpness = saved.upscaleSharpness;
            o.frameGen = saved.frameGen;
            break;
        case Page::Animations:
            o.glintSpeed = saved.glintSpeed;
            o.glintStrength = saved.glintStrength;
            o.bedrockAnimations = saved.bedrockAnimations;
            o.hand.viewBobbing = saved.hand.viewBobbing;
            o.hand.bobCamera = saved.hand.bobCamera;
            o.zoom.cinematic = saved.zoom.cinematic;
            o.jumpTilt = saved.jumpTilt;
            o.motionBlur = saved.motionBlur;
            o.fovEffects = saved.fovEffects;
            o.damageTilt = saved.damageTilt;
            o.entityDamageTint = saved.entityDamageTint;
            break;
        case Page::Particles:
            o.hiddenParticleKinds = saved.hiddenParticleKinds;
            o.packParticles = saved.packParticles;
            break;
        case Page::Hud:
            o.menuBlur = saved.menuBlur;
            o.thirdPersonCrosshair = saved.thirdPersonCrosshair;
            o.attackIndicator = saved.attackIndicator;
            o.thirdPersonNametag = saved.thirdPersonNametag;
            o.nametagBackground = saved.nametagBackground;
            o.nametagShadow = saved.nametagShadow;
            o.perlinBadges = saved.perlinBadges;
            o.paperDoll = saved.paperDoll;
            o.paperDollAlways = saved.paperDollAlways;
            o.paperDollScale = saved.paperDollScale;
            o.showHud = saved.showHud;
            break;
        case Page::Chat:
            o.chat = saved.chat;
            break;
        case Page::Language:
            o.language = saved.language;
            i18n::Lang::Get().Configure(services.uiAssets.VanillaRoot(), paths::DataDir(), o.language);
            break;
        case Page::Accessibility:
            o.sound.subtitles = saved.sound.subtitles;
            break;
        case Page::Mouse: {
            const bool cinematic = o.zoom.cinematic;
            o.zoom = saved.zoom;
            o.zoom.cinematic = cinematic;
            o.mouseSensitivity = saved.mouseSensitivity;
            o.invertMouse = saved.invertMouse;
            o.mouseWheelHotbar = saved.mouseWheelHotbar;
            o.centerCursor = saved.centerCursor;
            o.sprintMode = saved.sprintMode;
            o.sneakMode = saved.sneakMode;
            break;
        }
        case Page::Controller:
            o.padSensitivity = saved.padSensitivity;
            o.padDeadzone = saved.padDeadzone;
            o.padInvertY = saved.padInvertY;
            o.padVibration = saved.padVibration;
            break;
        case Page::Touch:
            o.touchSensitivity = saved.touchSensitivity;
            o.touchScale = saved.touchScale;
            o.touchOpacity = saved.touchOpacity;
            o.touchInteraction = saved.touchInteraction;
            o.touchDpad = saved.touchDpad;
            o.touchCircle = saved.touchCircle;
            o.touchCircleSize = saved.touchCircleSize;
            o.touchHoldDelay = saved.touchHoldDelay;
            o.touchDpadGap = saved.touchDpadGap;
            o.touchDebugButtons = saved.touchDebugButtons;
            o.touchLeftHanded = saved.touchLeftHanded;
            o.touchInvertY = saved.touchInvertY;
            o.touchLayout = saved.touchLayout;
            break;
        case Page::Audio:
            o.sound.master = saved.sound.master;
            o.sound.music = saved.sound.music;
            o.sound.record = saved.sound.record;
            o.sound.weather = saved.sound.weather;
            o.sound.block = saved.sound.block;
            o.sound.hostile = saved.sound.hostile;
            o.sound.neutral = saved.sound.neutral;
            o.sound.player = saved.sound.player;
            o.sound.ambient = saved.sound.ambient;
            o.sound.voice = saved.sound.voice;
            break;
        case Page::Appearance:
            o.skinParts = saved.skinParts;
            o.capePhysics = saved.capePhysics;
            o.skins3d = saved.skins3d;
            o.hand.show = saved.hand.show;
            o.hand.bobHand = saved.hand.bobHand;
            o.hand.swing = saved.hand.swing;
            o.hand.equipAnimation = saved.hand.equipAnimation;
            o.hand.sway = saved.hand.sway;
            o.hand.leftHanded = saved.hand.leftHanded;
            o.hand.showOffhand = saved.hand.showOffhand;
            o.hand.scale = saved.hand.scale;
            o.hand.armX = saved.hand.armX;
            o.hand.armY = saved.hand.armY;
            o.hand.armZ = saved.hand.armZ;
            o.hand.armRotX = saved.hand.armRotX;
            o.hand.armRotY = saved.hand.armRotY;
            o.hand.armRotZ = saved.hand.armRotZ;
            o.hand.armScale = saved.hand.armScale;
            o.hand.itemX = saved.hand.itemX;
            o.hand.itemY = saved.hand.itemY;
            o.hand.itemZ = saved.hand.itemZ;
            o.hand.itemRotX = saved.hand.itemRotX;
            o.hand.itemRotY = saved.hand.itemRotY;
            o.hand.itemRotZ = saved.hand.itemRotZ;
            o.hand.itemScale = saved.hand.itemScale;
            break;
        case Page::Perlin:
            o.joinOlderServers = saved.joinOlderServers;
            o.versionMismatchNoAsk = saved.versionMismatchNoAsk;
            o.discordPresence = saved.discordPresence;
            o.discordShowServer = saved.discordShowServer;
            o.discordJoin = saved.discordJoin;
            o.autoUpdate = saved.autoUpdate;
            o.hotReload = saved.hotReload;
            services.setVersionMismatchNoAsk(o.versionMismatchNoAsk);
            if (frame.live)
                frame.live->SetJoinOlderServers(o.joinOlderServers);
            break;
        default:
            break;
        }
    }
}
