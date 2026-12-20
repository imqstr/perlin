#include "client/systems/player/OffhandRules.hpp"
#include "client/systems/model/DialFrames.hpp"
#include "client/systems/model/SpearTiming.hpp"
#include <numbers>
#include <cmath>
#include "client/features/worldview/GameTick.hpp"
#include "client/systems/sprites/ItemData.hpp"
#include "util/Env.hpp"

namespace perlin::worldview {
    namespace {
        float StepWeather(float level, float target) {
            if (level < target)
                return std::min(target, level + 0.01f);
            return std::max(target, level - 0.01f);
        }
    }

    GameTick::GameTick(Deps d)
        : modHost(d.modHost), input(d.input), inputManager(d.inputManager), hudState(d.hudState),
          handRenderer(d.handRenderer), sounds(d.sounds), camera(d.camera), player(d.player),
          blockLight(d.blockLight), tickDebt(d.tickDebt), rainLevel(d.rainLevel),
          previousRainLevel(d.previousRainLevel), thunderLevel(d.thunderLevel),
          previousThunderLevel(d.previousThunderLevel), loop(d.loop), tickHud(std::move(d.tickHud)),
          heldItemTicks(std::move(d.heldItemTicks)) {}

    void GameTick::TickGame(FrameContext& f) {
        auto& dt = f.dt;
        auto& live = f.live;
        auto& underwater = f.underwater;
        auto& damage = loop->damage;
        auto& preview = loop->preview;
        auto& waterVisionTime = loop->waterVisionTime;
        if (loop->darknessSession != live) {
            loop->darkness = {};
            loop->darknessSession = live;
        }
        if (f.localPaused)
            return; // No accumulated catch-up ticks after leaving the menu.
        tickDebt += dt * 20.0f;
        while (tickDebt >= 1.0) {
            tickDebt -= 1.0;
            blockLight.Tick();
            damage.Tick();
            modHost.TickMods(live);
            int darknessTicks = 0;
            if (live || preview) {
                tickHud();
                {
                    static uint32_t spin = 0;
                    spin++;
                    const auto wrap = [](double v) {
                        return v - std::floor(v);
                    };
                    const bool overworld = !live || live->World().DimensionId() == 0;
                    const int spinning32 = static_cast<int>((spin * 3u) % 32u);
                    double ticks = preview ? loop->previewTicks : 6000.0;
                    if (live)
                        live->World().GetTicks(ticks);
                    if (overworld) {
                        const double d0 = wrap(ticks / 24000.0 - 0.25);
                        const double angle = (d0 * 2.0 + (0.5 - std::cos(d0 * std::numbers::pi) / 2.0)) / 3.0;
                        ui::DialFrames::clock.store(static_cast<int>(std::floor(angle * 64.0 + 0.5)) % 64);
                    } else {
                        ui::DialFrames::clock.store(static_cast<int>((spin * 5u) % 64u));
                    }
                    int compass = spinning32;
                    if (overworld && live && live->World().HasSpawn()) {
                        int spawn[3];
                        live->World().GetSpawn(spawn);
                        const double dx = spawn[0] + 0.5 - camera.x, dz = spawn[2] + 0.5 - camera.z;
                        if (dx * dx + dz * dz > 1e-6) {
                            const double rot = wrap((camera.yaw - 90.0) / 360.0);
                            const double toward = std::atan2(dz, dx) / (2.0 * std::numbers::pi);
                            const double a = wrap(0.5 - (rot - 0.25 - toward));
                            compass = (16 + static_cast<int>(std::floor(a * 32.0 + 0.5))) % 32;
                        }
                    }
                    ui::DialFrames::compass.store(compass);
                    ui::DialFrames::recovery.store(spinning32);
                    ui::DialFrames::lodestone.store(spinning32);
                }
                HandRenderer::TickIn handIn;
                handIn.yaw = camera.yaw - 90.0f;
                handIn.pitch = -camera.pitch;
                handIn.main = hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)];
                handIn.off = hudState.offhand;
                handIn.slot = std::clamp(hudState.selectedSlot, 0, 8);
                handIn.javaEdition = live && live->IsJava();
                // The hand renderer's "java1122" path is the 1.9+ one: shields, no sword
                // blocking, cooldown and off hand. 1.20.1 must use it too.
                handIn.java1122 = live && live->IsJavaModernCombat();
                if (handIn.java1122)
                    handIn.attackStrength = live->javaPlayer.AttackStrength(1.0f);
                if (live) {
                    int fast = -1, slow = -1;
                    for (const auto& fx : live->GetEffects()) {
                        if (fx.id == 3 || fx.id == 26)
                            fast = std::max(fast, fx.amplifier);
                        else if (fx.id == 4)
                            slow = std::max(slow, fx.amplifier);
                        else if (fx.id == 30)
                            darknessTicks = fx.ticks;
                    }
                    handIn.swingTicks = hand::SwingTicks(6, fast, slow);
                    const int mainTicks = handIn.javaEdition ? 6 : bedrock::BaseSwingTicks(handIn.main.name);
                    const int offTicks = handIn.javaEdition ? 6 : bedrock::BaseSwingTicks(handIn.off.name);
                    handIn.bedrockSwingTicks = hand::ModifiedSwingTicks(mainTicks, fast, slow);
                    handIn.bedrockOffSwingTicks = hand::ModifiedSwingTicks(offTicks, fast, slow);
                }
                handIn.survival = hudState.Survival();
                handIn.sneaking = player.Sneaking();
                handIn.offhandParity = live && live->BedrockOffhandParity();
                handIn.useOff = live && live->UsingOffhand();
                const ui::HudItem& userItem = handIn.useOff ? handIn.off : handIn.main;
                const bool trackedUse =
                    userItem.name == "minecraft:bow" || userItem.name == "minecraft:crossbow" ||
                    userItem.name == "minecraft:trident" || userItem.name == "minecraft:spyglass" ||
                    userItem.name == "minecraft:brush" || userItem.name == "minecraft:goat_horn" ||
                    bedrock::FindSpear(userItem.name);
                const bool rawUse = input.Captured() && inputManager.IsDown(Action::Use);
                const bool previewUse = PERLIN_ENV("PERLIN_PREVIEW_USE") != nullptr;
                const int acceptedUse = live && heldItemTicks ? heldItemTicks() : -1;
                handIn.useHeld =
                    live && !handIn.javaEdition && trackedUse && heldItemTicks && !previewUse
                        ? rawUse && acceptedUse >= 0
                        : (rawUse || previewUse) && detail::HasAmmo(hudState, live, userItem.name);
                if ((handIn.java1122 || (handIn.offhandParity && userItem.name == "minecraft:shield")) &&
                    !previewUse)
                    handIn.useHeld = acceptedUse >= 0;
                {
                    const std::string& mn = userItem.name;
                    const bool drink = mn == "minecraft:potion" || mn == "minecraft:milk_bucket" ||
                                       mn == "minecraft:honey_bottle" || mn == "minecraft:ominous_bottle";
                    const bool always =
                        mn == "minecraft:golden_apple" || mn == "minecraft:enchanted_golden_apple" ||
                        mn == "minecraft:chorus_fruit" || drink || mn == "minecraft:suspicious_stew";
                    const bool consumable = ui::IsFood(mn);
                    handIn.eating =
                        consumable && (previewUse || (handIn.survival && handIn.useHeld &&
                                                      (always || ui::CanEatNow(mn, hudState.food))));
                    if (!handIn.javaEdition && consumable)
                        handIn.consumeTicks = previewUse ? handRenderer.EatTicks() : acceptedUse;
                }
                modHost.HandTickHook(abi::Event::BeforeHandTick);
                handRenderer.Tick(handIn, modHost.ModHand());
                modHost.HandTickHook(abi::Event::AfterHandTick);
                {
                    const int et = handRenderer.EatTicks();
                    if (et >= 7 && et % 4 == 3) {
                        const std::string& mn = userItem.name;
                        const bool drink = mn == "minecraft:potion" || mn == "minecraft:milk_bucket" ||
                                           mn == "minecraft:honey_bottle" || mn == "minecraft:ominous_bottle";
                        sounds.PlayEntityEvent("minecraft:player", drink ? "drink" : "eat",
                                               glm::dvec3(camera.x, camera.y, camera.z));
                    }
                }
            }
            loop->darkness.Tick(darknessTicks);
            waterVisionTime =
                underwater ? std::min(600, waterVisionTime + 1) : std::max(0, waterVisionTime - 10);
            if (live) {
                previousRainLevel = rainLevel;
                previousThunderLevel = thunderLevel;
                rainLevel = StepWeather(rainLevel, live->World().RainTarget());
                thunderLevel = StepWeather(thunderLevel, live->World().ThunderTarget());
            }
        }
    }
}
