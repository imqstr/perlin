#include "client/systems/model/PauseNavigation.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/systems/particle/ParticleSystem.hpp"
#include "client/ui/SettingInfo.hpp"
#include "OptionsModel.hpp"
#include "client/systems/javashaders/ShaderScreens.hpp"

namespace perlin::screen {
    using settings::Page;

    void PauseScreen::BuildSettingsPanel(OptionsModel& out, PauseFrame& frame) {
        auto& opts = services.options;
        if (!panelSaved) {
            panelSaved = std::make_unique<Options>(opts);
            optionsUi.scroll = 0;
            optionsUi.signature.clear();
        }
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
            m.Group(Page::Video, "World");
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
            m.Group(Page::Particles, "Effects");
            m.Toggle("Resource Pack Particles", opts.packParticles);
            using K = particle::Kind;
            const std::pair<K, const char*> kinds[] = {{K::Terrain, "Block Breaking"},
                                                       {K::Smoke, "Smoke"},
                                                       {K::LargeSmoke, "Large Smoke"},
                                                       {K::Flame, "Flames"},
                                                       {K::Lava, "Lava"},
                                                       {K::Heart, "Hearts"},
                                                       {K::Angry, "Angry Villager"},
                                                       {K::Happy, "Happy Villager"},
                                                       {K::Note, "Note Blocks"},
                                                       {K::Bubble, "Bubbles"},
                                                       {K::Splash, "Water Splashes"},
                                                       {K::Poof, "Poof"},
                                                       {K::Crit, "Critical Hits"},
                                                       {K::Dust, "Dust"},
                                                       {K::Drip, "Drips"},
                                                       {K::Totem, "Totem"}};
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
        const auto binding = [&](int device, int index, std::string name, const std::string& key) {
            m.rows.emplace_back(std::move(name), key.empty() ? "Unbound" : key, -1.f,
                                [this, device, index](float, bool click) {
                                    if (!click)
                                        return;
                                    optionsUi.bindDevice = device;
                                    optionsUi.bindCapture = -1;
                                    optionsUi.page = options_page::kKeyBindings;
                                    panel.keyTarget = index;
                                    optionsUi.signature.clear();
                                });
            m.rows.back().action = true;
            m.rows.back().keywords = "keybind rebind " + key;
        };
        for (int device : {0, 1}) {
            const auto page = device ? Page::Controller : Page::Bindings;
            if (!wants(page))
                continue;
            m.Group(page, device ? "Controller Bindings" : "Keyboard & Mouse");
            for (size_t i = 0; i < kActionCount; ++i) {
                auto action = static_cast<Action>(i);
                const std::string id = ActionId(action);
                std::string name = id.substr(id.find('.') + 1);
                for (size_t j = 1; j < name.size(); ++j)
                    if (std::isupper(static_cast<unsigned char>(name[j])))
                        name.insert(j++, " ");
                if (!name.empty())
                    name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                binding(device, static_cast<int>(i), i18n::TrOr(id.c_str(), name.c_str()),
                        (device ? opts.padKeys[i] : opts.keys[i]).Serialize());
            }
            if (!device) {
                int index = 1000;
                for (const auto& key : services.manager.Keys())
                    binding(0, index++, key.label, key.binding);
            }
        }
        if (wants(Page::Shaders)) {
            m.Group(Page::Shaders, "Shaders");
            m.Nav("Manage Shader Packs", options_page::kShaderPacks);
            m.rows.back().keywords =
                "vibrant visuals path tracing built in java shader pack settings " + opts.shaderPack;
            if (!opts.shaderPack.empty()) {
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
            m.Group(Page::Resources, "Textures");
            m.Nav("Manage Resource Packs", options_page::kResourcePacks);
            m.rows.back().keywords = "texture packs active available import";
            for (const auto& pack : opts.texturePacks)
                m.rows.back().keywords += " " + pack;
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
            if (page != Page::Language && !row.action) {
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
            if (page == Page::Performance && (row.label == "Upscaler" || row.label == "Frame Generation")) {
                const int last = row.label == "Upscaler" ? 4 : 3;
                const int next = (static_cast<int>(std::lround(row.fraction * last)) + 1) % (last + 1);
                row.apply = [set = std::move(row.apply), next, last](float, bool click) {
                    if (click)
                        set(static_cast<float>(next) / last, true);
                };
                row.fraction = -1;
                row.choice = true;
                row.numericInput = false;
            }
            if (page == Page::Performance && row.label == "Renderer") {
                row.label = "Graphics API";
                row.keywords = "renderer graphics api backend gpu";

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
            o.jumpTilt = saved.jumpTilt;
            o.motionBlur = saved.motionBlur;
            o.fovEffects = saved.fovEffects;
            o.damageTilt = saved.damageTilt;
            o.damageTint = saved.damageTint;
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
        case Page::Mouse:
            o.zoom = saved.zoom;
            o.mouseSensitivity = saved.mouseSensitivity;
            o.invertMouse = saved.invertMouse;
            o.mouseWheelHotbar = saved.mouseWheelHotbar;
            o.centerCursor = saved.centerCursor;
            o.sprintMode = saved.sprintMode;
            o.sneakMode = saved.sneakMode;
            break;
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
