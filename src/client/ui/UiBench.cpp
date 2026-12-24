#include "client/ui/HudData.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/ui/FormRoutes.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace perlin {
    namespace {
        using Clock = std::chrono::steady_clock;
        constexpr int kFrames = 120;
        constexpr int kWarmupFrames = 30;
        constexpr double kAnimationFps = 60.0;

        double ElapsedMs(Clock::time_point start) {
            return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }

        std::vector<std::string> UiRoots(const std::string& resourcePack) {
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
            return roots;
        }

        // Match the form worker's separate library and factory warm-up.
        void MeasureForms(const std::vector<std::string>& roots, int rounds) {
            double formScan = 0, formBuild = 0;
            for (int round = 0; round < rounds; ++round) {
                ui::UiLibrary formLibrary;
                formLibrary.SetRoots(roots);
                auto started = Clock::now();
                if (!formLibrary.Scan())
                    break;
                formScan += ElapsedMs(started);
                started = Clock::now();
                ui::BuildReport report;
                auto form = ui::BuildTree(formLibrary, "server_form.third_party_server_screen",
                                          ui::EngineRootVariables(), report, true);
                if (form)
                    ui::WarmFormFactories(formLibrary, *form, report);
                ui::BuildReport modalReport;
                auto modal = ui::BuildTree(formLibrary, "popup_dialog.modal_dialog_popup",
                                           ui::EngineRootVariables(), modalReport, true);
                formBuild += ElapsedMs(started);
            }
            std::printf("RESULT form_scan_ms=%.2f form_build_ms=%.2f\n", formScan / rounds,
                        formBuild / rounds);
        }

        void RunHudProbes(const ui::Node& tree, ui::HudState& hud, const ui::HudData& data,
                          const ui::UiServices& animated, ui::AnimHost& anim, ui::EvaluationCache& cache) {
            constexpr int probeFrames = 60;
            double elapsedSeconds = (kWarmupFrames + kFrames) / kAnimationFps;
            const auto probe = [&](const char* name, const auto& step) {
                size_t rebuilt = 0;
                const auto begin = Clock::now();
                for (int frame = 0; frame < probeFrames; ++frame) {
                    elapsedSeconds += 1.0 / kAnimationFps;
                    anim.now = elapsedSeconds;
                    hud.tick++;
                    step(frame);
                    ui::EvaluateTree(tree, data, animated, cache, hud.guiW, hud.guiH);
                    rebuilt += cache.rebuiltControls;
                }
                std::printf("PROBE %-16s %.3f ms/frame, %zu rebuilt/frame, %zu reused\n", name,
                            ElapsedMs(begin) / probeFrames, rebuilt / probeFrames, cache.reusedControls);
            };
            probe("idle", [](int) {});
            probe("health", [&](int frame) {
                hud.health = hud.displayHealth = 10.f + frame % 10;
            });
            probe("food", [&](int frame) {
                hud.food = 10 + frame % 10;
            });
            probe("armor", [&](int frame) {
                hud.armor = frame % 20;
            });
            probe("xp_level", [&](int frame) {
                hud.xpLevel = frame;
            });
            probe("air", [&](int frame) {
                hud.inWater = true;
                hud.air = 300 - frame * 4;
            });
            hud.inWater = false;
            hud.air = 300;
            probe("slot", [&](int frame) {
                hud.selectedSlot = frame % 9;
            });
            probe("item_name", [&](int frame) {
                hud.itemName = "Item " + std::to_string(frame / 20);
                hud.itemNameAlpha = 1.f - (frame % 20) / 20.f;
                hud.itemNameSerial = static_cast<uint32_t>(frame / 20);
            });
            probe("actionbar_text", [&](int frame) {
                hud.actionBar = "\u00a7eCoins: " + std::to_string(frame);
                hud.actionBarAlpha = 1.f;
                hud.actionBarSerial = static_cast<uint32_t>(frame);
            });
            probe("actionbar_fade", [&](int frame) {
                hud.actionBarAlpha = 1.f - frame / 60.f;
            });
            probe("title", [&](int frame) {
                hud.title = "Round " + std::to_string(frame / 10);
                hud.subtitle = "Go!";
                hud.titleAlpha = 1.f;
                hud.titleSerial = static_cast<uint32_t>(frame / 10);
            });
            hud.title.clear();
            hud.titleAlpha = 0.f;
            probe("bossbar", [&](int frame) {
                hud.bossBars.assign(1, {"Boss", 1.f - frame / 60.f, 0, 0});
            });
            hud.bossBars.clear();
            probe("slot_overlay", [&](int frame) {
                hud.slotOverlays.assign(1, {});
                hud.slotOverlays[0].slot = frame % 9;
                hud.slotOverlays[0].text = std::to_string(frame);
            });
            hud.slotOverlays.clear();
            for (int i = 0; i < 9; ++i) {
                hud.hotbar[i].name = i % 2 ? "minecraft:stone" : "minecraft:diamond_sword";
                hud.hotbar[i].count = 64;
            }
            probe("hotbar_count", [&](int frame) {
                hud.hotbar[1].count = 64 - frame % 60;
            });
            probe("effects_timer", [&](int frame) {
                hud.effects.resize(3);
                for (int i = 0; i < 3; ++i) {
                    hud.effects[i].id = i + 1;
                    hud.effects[i].ticks = 6000 - frame * 20;
                }
            });
            hud.effects.clear();
            probe("chat_open", [&](int frame) {
                hud.chatOpen = (frame / 10) % 2;
            });
            hud.chatOpen = false;
            probe("tab_list", [&](int frame) {
                hud.tabOpen = true;
                hud.tabEntries.resize(20);
                for (int i = 0; i < 20; ++i)
                    hud.tabEntries[i].name = "Player" + std::to_string(i);
                hud.tabEntries[frame % 20].latency = frame;
            });
            hud.tabOpen = false;
            hud.tabEntries.clear();
            // A busy server: 50 recent messages, newest first, one new message every six frames.
            uint64_t nextId = 1;
            const auto pushMessage = [&]() {
                ui::HudState::RawChatMessage message;
                message.id = nextId;
                message.text = "\u00a77[" + std::to_string(nextId % 50) + "] Player" +
                               std::to_string(nextId) + "\u00a7r: gg that was close " +
                               std::to_string(nextId);
                ++nextId;
                hud.rawChat.insert(hud.rawChat.begin(), std::move(message));
                if (hud.rawChat.size() > 50)
                    hud.rawChat.pop_back();
            };
            for (int i = 0; i < 50; ++i)
                pushMessage();
            probe("chat_steady50", [&](int) {
                for (auto& message : hud.rawChat)
                    message.age += 1.0 / kAnimationFps;
            });
            probe("chat_new_msg", [&](int frame) {
                if (frame % 6 == 0)
                    pushMessage();
            });
            hud.rawChat.clear();
        }
    }

    int RunUiBench(const std::string& resourcePack, int rounds) {
        rounds = std::max(1, rounds);
        double scanMs = 0, buildMs = 0, layoutMs = 0, cachedMs = 0, chatMs = 0, sidebarMs = 0, fadeMs = 0,
               animMs = 0;
        size_t animReused = 0, animRebuilt = 0;
        const auto roots = UiRoots(resourcePack);
        size_t nodes = 0, files = 0;
        for (int round = 0; round < rounds; ++round) {
            ui::UiLibrary library;
            library.SetRoots(roots);
            auto started = Clock::now();
            if (!library.Scan()) {
                std::printf("[uibench] no ui under %s\n", resourcePack.c_str());
                return 1;
            }
            scanMs += ElapsedMs(started);
            started = Clock::now();
            ui::BuildReport report;
            auto tree = ui::BuildTree(library, "hud.hud_screen", ui::EngineRootVariables(), report, true);
            buildMs += ElapsedMs(started);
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
            services.lineHeight = [](float scale, ui::FontKind) {
                return 9.f * scale;
            };
            services.resolveFont = [](ui::FontKind font) {
                return font;
            };
            auto warmup = ui::EvaluateTree(*tree, data, services, hud.guiW, hud.guiH);
            started = Clock::now();
            for (int frame = 0; frame < kFrames; ++frame) {
                hud.tick = frame;
                hud.xpProgress = static_cast<float>(frame % 20) / 20.f;
                auto evaluated = ui::EvaluateTree(*tree, data, services, hud.guiW, hud.guiH);
                if (!evaluated)
                    return 1;
            }
            layoutMs += ElapsedMs(started);
            // The same frames through the incremental evaluator the HUD uses in game.
            ui::EvaluationCache cache;
            ui::EvaluateTree(*tree, data, services, cache, hud.guiW, hud.guiH);
            started = Clock::now();
            for (int frame = 0; frame < kFrames; ++frame) {
                hud.tick = frame;
                hud.xpProgress = static_cast<float>(frame % 20) / 20.f;
                if (!ui::EvaluateTree(*tree, data, services, cache, hud.guiW, hud.guiH))
                    return 1;
            }
            cachedMs += ElapsedMs(started);

            // In-game HUD churn: a new chat line, a sidebar score change, and chat
            // lines fading, each measured on its own through the incremental evaluator.
            const auto scenario = [&](double& total, const auto& step) {
                ui::EvaluationCache cacheForScenario;
                step(-1);
                ui::EvaluateTree(*tree, data, services, cacheForScenario, hud.guiW, hud.guiH);
                const auto start = Clock::now();
                for (int frame = 0; frame < kFrames; ++frame) {
                    step(frame);
                    if (!ui::EvaluateTree(*tree, data, services, cacheForScenario, hud.guiW, hud.guiH))
                        return false;
                }
                total += ElapsedMs(start);
                return true;
            };
            const auto fillChat = [&](int first) {
                hud.chatLines.clear();
                for (int i = 0; i < 10; ++i) {
                    ui::HudState::ChatLine line;
                    line.text = "\u00a77Player" + std::to_string(first + i) +
                                "\u00a7r \u00bb hello there number " + std::to_string(first + i);
                    line.row = i;
                    hud.chatLines.push_back(std::move(line));
                }
            };
            hud.sidebarVisible = true;
            hud.sidebarTitle = "Bench";
            hud.sidebar.clear();
            for (int i = 0; i < 6; ++i)
                hud.sidebar.push_back({" Row " + std::to_string(i), i});
            if (!scenario(chatMs,
                          [&](int frame) {
                              fillChat(frame + 1);
                          }) ||
                !scenario(sidebarMs,
                          [&](int frame) {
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
                    ui::BuildReport factoryReport;
                    return ui::CompileFactory(library, factory, factoryReport);
                };
                animated.animDef = [&](const std::string& ref, const std::string& ns) -> json::Value {
                    std::string full = ref;
                    if (!full.empty() && full[0] == '@')
                        full.erase(0, 1);
                    if (!full.contains('.'))
                        full = ns + "." + full;
                    if (const auto cached = animCache.find(full); cached != animCache.end())
                        return cached->second;
                    ui::BuildReport factoryReport;
                    json::Value props = json::Value::MakeObject();
                    if (auto node = ui::BuildTree(library, full, ui::EngineRootVariables(), factoryReport))
                        props = node->props;
                    animCache[full] = props;
                    return props;
                };
                ui::EvaluationCache animationCache;
                for (int frame = 0; frame < kWarmupFrames; ++frame) {
                    anim.now = frame / kAnimationFps;
                    ui::EvaluateTree(*tree, data, animated, animationCache, hud.guiW, hud.guiH);
                }
                const auto start = Clock::now();
                for (int frame = 0; frame < kFrames; ++frame) {
                    anim.now = (kWarmupFrames + frame) / kAnimationFps;
                    hud.tick = frame;
                    if (!ui::EvaluateTree(*tree, data, animated, animationCache, hud.guiW, hud.guiH))
                        return 1;
                    animReused += animationCache.reusedControls;
                    animRebuilt += animationCache.rebuiltControls;
                }
                animMs += ElapsedMs(start);
                // Per-state probes: which in-game state changes force large rebuilds.
                // PERLIN_UIBENCH_PROBES=1 prints the rebuilt controls and time for each.
                if (round == 0 && std::getenv("PERLIN_UIBENCH_PROBES")) {
                    RunHudProbes(*tree, hud, data, animated, anim, animationCache);
                }
            }
        }
        MeasureForms(roots, rounds);
        std::printf("[uibench] %zu files, %zu controls: scan %.1f ms, build %.1f ms\n", files, nodes,
                    scanMs / rounds, buildMs / rounds);
        std::printf("RESULT ui_scan=%.2f ui_build=%.2f ui_layout_ms=%.3f ui_layout_incremental_ms=%.3f\n",
                    scanMs / rounds, buildMs / rounds, layoutMs / (rounds * kFrames),
                    cachedMs / (rounds * kFrames));
        std::printf("RESULT ui_anim_ms=%.3f (reused %.0f rebuilt %.0f per frame)\n",
                    animMs / rounds / kFrames, double(animReused) / rounds / kFrames,
                    double(animRebuilt) / rounds / kFrames);
        std::printf("RESULT ui_chat_line_ms=%.3f ui_sidebar_ms=%.3f ui_chat_fade_ms=%.3f\n",
                    chatMs / (rounds * kFrames), sidebarMs / (rounds * kFrames), fadeMs / (rounds * kFrames));
        return 0;
    }
}
