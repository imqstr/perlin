#include "client/ui/HudData.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/screen/screens/forms/FormRoutes.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace perlin {
    int RunUiBench(const std::string& resourcePack, int rounds) {
        using Clock = std::chrono::steady_clock;
        const auto ms = [](Clock::time_point a) {
            return std::chrono::duration<double, std::milli>(Clock::now() - a).count();
        };
        rounds = std::max(1, rounds);
        double scanMs = 0, buildMs = 0, layoutMs = 0, cachedMs = 0, chatMs = 0, sidebarMs = 0, fadeMs = 0, animMs = 0;
        size_t animReused = 0, animRebuilt = 0;
        // Server pack directories (lowest priority first, as ServerPacks lists them) put their ui
        // folders ahead of the resource pack, as the in-game HUD does.
        std::vector<std::string> roots;
        if (const char* packs = std::getenv("PERLIN_UIBENCH_PACKS")) {
            std::vector<std::string> dirs;
            std::stringstream list(packs);
            for (std::string dir; std::getline(list, dir, ':');)
                if (!dir.empty())
                    dirs.push_back(dir);
            for (size_t i = dirs.size(); i-- > 0;)
                roots.push_back(dirs[i] + "/ui");
        }
        roots.push_back(resourcePack + "/ui");
        constexpr int frames = 120;
        size_t nodes = 0, files = 0;
        for (int r = 0; r < rounds; r++) {
            ui::UiLibrary library;
            library.SetRoots(roots);
            auto t = Clock::now();
            if (!library.Scan()) {
                std::printf("[uibench] no ui under %s\n", resourcePack.c_str());
                return 1;
            }
            scanMs += ms(t);
            t = Clock::now();
            ui::BuildReport report;
            auto tree = ui::BuildTree(library, "hud.hud_screen", ui::EngineRootVariables(), report, true);
            buildMs += ms(t);
            if (!tree) {
                std::printf("[uibench] hud.hud_screen could not be built\n");
                return 1;
            }
            nodes = report.nodes;
            files = library.FileCount();
            // Exercise the live HUD evaluator separately from parse/compile cost.
            // Synthetic host metrics keep the benchmark independent of the GPU.
            ui::HudState hud;
            hud.guiW = 640;
            hud.guiH = 360;
            ui::HudData data(hud);
            ui::UiServices services;
            services.textWidth = [](const std::string& text, float scale, ui::FontKind) {
                return static_cast<float>(text.size()) * 6.f * scale;
            };
            services.lineHeight = [](float scale, ui::FontKind) { return 9.f * scale; };
            services.resolveFont = [](ui::FontKind font) { return font; };
            auto warmup = ui::EvaluateTree(*tree, data, services, hud.guiW, hud.guiH);
            t = Clock::now();
            for (int frame = 0; frame < frames; ++frame) {
                hud.tick = frame;
                hud.xpProgress = static_cast<float>(frame % 20) / 20.f;
                auto evaluated = ui::EvaluateTree(*tree, data, services, hud.guiW, hud.guiH);
                if (!evaluated) return 1;
            }
            layoutMs += ms(t);
            // The same frames through the incremental evaluator the HUD uses in game.
            ui::EvaluationCache cache;
            ui::EvaluateTree(*tree, data, services, cache, hud.guiW, hud.guiH);
            t = Clock::now();
            for (int frame = 0; frame < frames; ++frame) {
                hud.tick = frame;
                hud.xpProgress = static_cast<float>(frame % 20) / 20.f;
                if (!ui::EvaluateTree(*tree, data, services, cache, hud.guiW, hud.guiH))
                    return 1;
            }
            cachedMs += ms(t);

            // In-game HUD churn: a new chat line, a sidebar score change, and chat
            // lines fading, each measured on its own through the incremental evaluator.
            const auto scenario = [&](double& total, const auto& step) {
                ui::EvaluationCache c;
                step(-1);
                ui::EvaluateTree(*tree, data, services, c, hud.guiW, hud.guiH);
                const auto start = Clock::now();
                for (int frame = 0; frame < frames; ++frame) {
                    step(frame);
                    if (!ui::EvaluateTree(*tree, data, services, c, hud.guiW, hud.guiH))
                        return false;
                }
                total += ms(start);
                return true;
            };
            const auto fillChat = [&](int first) {
                hud.chatLines.clear();
                for (int i = 0; i < 10; ++i) {
                    ui::HudState::ChatLine line;
                    line.text = "\u00a77Player" + std::to_string(first + i) + "\u00a7r \u00bb hello there number " +
                                std::to_string(first + i);
                    line.row = i;
                    hud.chatLines.push_back(std::move(line));
                }
            };
            hud.sidebarVisible = true;
            hud.sidebarTitle = "Bench";
            hud.sidebar.clear();
            for (int i = 0; i < 6; ++i)
                hud.sidebar.push_back({" Row " + std::to_string(i), i});
            if (!scenario(chatMs, [&](int frame) {
                    fillChat(frame + 1);
                }) ||
                !scenario(sidebarMs, [&](int frame) {
                    hud.sidebar[2].name = " Online: " + std::to_string(100 + frame % 7);
                }) ||
                !scenario(fadeMs, [&](int frame) {
                    fillChat(0);
                    for (auto& line : hud.chatLines)
                        line.alpha = 1.0f - static_cast<float>((frame + 1) % 60) / 60.0f;
                }))
                return 1;
            hud.chatLines.clear();
            hud.sidebarVisible = false;
            hud.sidebar.clear();

            // The in-game HUD evaluates with an animation host: running animations keep a few
            // controls volatile while the rest is reused, every frame.
            {
                ui::AnimHost anim;
                std::unordered_map<std::string, json::Value> animCache;
                ui::UiServices animated = services;
                animated.anim = &anim;
                animated.factoryTemplate = [&](ui::DeferredFactory& factory) {
                    ui::BuildReport r;
                    return ui::CompileFactory(library, factory, r);
                };
                animated.animDef = [&](const std::string& ref, const std::string& ns) -> json::Value {
                    std::string full = ref;
                    if (!full.empty() && full[0] == '@')
                        full.erase(0, 1);
                    if (!full.contains('.'))
                        full = ns + "." + full;
                    if (const auto cached = animCache.find(full); cached != animCache.end())
                        return cached->second;
                    ui::BuildReport r;
                    json::Value props = json::Value::MakeObject();
                    if (auto node = ui::BuildTree(library, full, ui::EngineRootVariables(), r))
                        props = node->props;
                    animCache[full] = props;
                    return props;
                };
                ui::EvaluationCache c;
                for (int frame = 0; frame < 30; ++frame) { // settle entrance animations
                    anim.now = frame / 60.0;
                    ui::EvaluateTree(*tree, data, animated, c, hud.guiW, hud.guiH);
                }
                const auto start = Clock::now();
                for (int frame = 0; frame < frames; ++frame) {
                    anim.now = (30 + frame) / 60.0;
                    hud.tick = frame;
                    if (!ui::EvaluateTree(*tree, data, animated, c, hud.guiW, hud.guiH))
                        return 1;
                    animReused += c.reusedControls;
                    animRebuilt += c.rebuiltControls;
                }
                animMs += ms(start);
                // Per-state probes: which in-game state changes force large rebuilds.
                // PERLIN_UIBENCH_PROBES=1 prints the rebuilt controls and time for each.
                if (r == 0 && std::getenv("PERLIN_UIBENCH_PROBES")) {
                    double t0 = (30 + frames) / 60.0;
                    const auto probe = [&](const char* name, const auto& step) {
                        size_t rebuilt = 0;
                        const auto begin = Clock::now();
                        for (int frame = 0; frame < 60; ++frame) {
                            t0 += 1.0 / 60.0;
                            anim.now = t0;
                            hud.tick++;
                            step(frame);
                            ui::EvaluateTree(*tree, data, animated, c, hud.guiW, hud.guiH);
                            rebuilt += c.rebuiltControls;
                        }
                        std::printf("PROBE %-16s %.3f ms/frame, %zu rebuilt/frame, %zu reused\n", name, ms(begin) / 60.0,
                                    rebuilt / 60, c.reusedControls);
                    };
                    probe("idle", [](int) {});
                    probe("health", [&](int f) { hud.health = hud.displayHealth = 10.f + f % 10; });
                    probe("food", [&](int f) { hud.food = 10 + f % 10; });
                    probe("armor", [&](int f) { hud.armor = f % 20; });
                    probe("xp_level", [&](int f) { hud.xpLevel = f; });
                    probe("air", [&](int f) { hud.inWater = true; hud.air = 300 - f * 4; });
                    hud.inWater = false;
                    hud.air = 300;
                    probe("slot", [&](int f) { hud.selectedSlot = f % 9; });
                    probe("item_name", [&](int f) {
                        hud.itemName = "Item " + std::to_string(f / 20);
                        hud.itemNameAlpha = 1.f - (f % 20) / 20.f;
                        hud.itemNameSerial = static_cast<uint32_t>(f / 20);
                    });
                    probe("actionbar_text", [&](int f) {
                        hud.actionBar = "\u00a7eCoins: " + std::to_string(f);
                        hud.actionBarAlpha = 1.f;
                        hud.actionBarSerial = static_cast<uint32_t>(f);
                    });
                    probe("actionbar_fade", [&](int f) { hud.actionBarAlpha = 1.f - f / 60.f; });
                    probe("title", [&](int f) {
                        hud.title = "Round " + std::to_string(f / 10);
                        hud.subtitle = "Go!";
                        hud.titleAlpha = 1.f;
                        hud.titleSerial = static_cast<uint32_t>(f / 10);
                    });
                    hud.title.clear();
                    hud.titleAlpha = 0.f;
                    probe("bossbar", [&](int f) {
                        hud.bossBars.assign(1, {"Boss", 1.f - f / 60.f, 0, 0});
                    });
                    hud.bossBars.clear();
                    probe("slot_overlay", [&](int f) {
                        hud.slotOverlays.assign(1, {});
                        hud.slotOverlays[0].slot = f % 9;
                        hud.slotOverlays[0].text = std::to_string(f);
                    });
                    hud.slotOverlays.clear();
                    for (int i = 0; i < 9; ++i) {
                        hud.hotbar[i].name = i % 2 ? "minecraft:stone" : "minecraft:diamond_sword";
                        hud.hotbar[i].count = 64;
                    }
                    probe("hotbar_count", [&](int f) { hud.hotbar[1].count = 64 - f % 60; });
                    probe("effects_timer", [&](int f) {
                        hud.effects.resize(3);
                        for (int i = 0; i < 3; ++i) {
                            hud.effects[i].id = i + 1;
                            hud.effects[i].ticks = 6000 - f * 20;
                        }
                    });
                    hud.effects.clear();
                    probe("chat_open", [&](int f) { hud.chatOpen = (f / 10) % 2; });
                    hud.chatOpen = false;
                    probe("tab_list", [&](int f) {
                        hud.tabOpen = true;
                        hud.tabEntries.resize(20);
                        for (int i = 0; i < 20; ++i)
                            hud.tabEntries[i].name = "Player" + std::to_string(i);
                        hud.tabEntries[f % 20].latency = f;
                    });
                    hud.tabOpen = false;
                    hud.tabEntries.clear();
                    // A busy server: 50 recent messages, newest first, one new message per frame.
                    uint64_t nextId = 1;
                    const auto pushMessage = [&]() {
                        ui::HudState::RawChatMessage m;
                        m.id = nextId;
                        m.text = "\u00a77[" + std::to_string(nextId % 50) + "] Player" + std::to_string(nextId) +
                                 "\u00a7r: gg that was close " + std::to_string(nextId);
                        ++nextId;
                        hud.rawChat.insert(hud.rawChat.begin(), std::move(m));
                        if (hud.rawChat.size() > 50)
                            hud.rawChat.pop_back();
                    };
                    for (int i = 0; i < 50; ++i)
                        pushMessage();
                    probe("chat_steady50", [&](int f) { for (auto& m : hud.rawChat) m.age += 1.0 / 60.0; });
                    probe("chat_new_msg", [&](int f) {
                        if (f % 6 == 0)
                            pushMessage();
                    });
                    hud.rawChat.clear();
                }
            }
        }
        // Server forms: the form screen's worker scans its own library and builds the form, its
        // factories and the modal popup before the first form can open.
        {
            double formScan = 0, formBuild = 0;
            for (int r = 0; r < rounds; r++) {
                ui::UiLibrary formLibrary;
                formLibrary.SetRoots(roots);
                auto t = Clock::now();
                if (!formLibrary.Scan())
                    break;
                formScan += ms(t);
                t = Clock::now();
                ui::BuildReport report;
                auto form = ui::BuildTree(formLibrary, "server_form.third_party_server_screen",
                                          ui::EngineRootVariables(), report, true);
                if (form)
                    ui::WarmFormFactories(formLibrary, *form, report);
                ui::BuildReport modalReport;
                auto modal = ui::BuildTree(formLibrary, "popup_dialog.modal_dialog_popup", ui::EngineRootVariables(),
                                           modalReport, true);
                formBuild += ms(t);
            }
            std::printf("RESULT form_scan_ms=%.2f form_build_ms=%.2f\n", formScan / rounds, formBuild / rounds);
        }
        std::printf("[uibench] %zu files, %zu controls: scan %.1f ms, build %.1f ms\n", files, nodes,
                    scanMs / rounds, buildMs / rounds);
        std::printf("RESULT ui_scan=%.2f ui_build=%.2f ui_layout_ms=%.3f ui_layout_incremental_ms=%.3f\n",
                    scanMs / rounds, buildMs / rounds, layoutMs / (rounds * frames), cachedMs / (rounds * frames));
        std::printf("RESULT ui_anim_ms=%.3f (reused %.0f rebuilt %.0f per frame)\n", animMs / rounds / frames,
                    double(animReused) / rounds / frames, double(animRebuilt) / rounds / frames);
        std::printf("RESULT ui_chat_line_ms=%.3f ui_sidebar_ms=%.3f ui_chat_fade_ms=%.3f\n",
                    chatMs / (rounds * frames), sidebarMs / (rounds * frames), fadeMs / (rounds * frames));
        return 0;
    }
}
