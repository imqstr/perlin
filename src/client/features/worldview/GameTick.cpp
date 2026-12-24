#include "client/systems/player/OffhandRules.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/hud/DialFrames.hpp"
#include <numbers>
#include <cmath>
#include "client/features/worldview/GameTick.hpp"

namespace perlin::worldview {
    namespace {
        float StepWeather(float level, float target) {
            if (level < target)
                return std::min(target, level + 0.01f);
            return std::max(target, level - 0.01f);
        }

        const hand::Rules& HandRulesOf(const GameSession& session) {
            if (session.gameEdition() == SessionEdition::Bedrock)
                return session.Carried().offhandParity ? hand::bedrockTwoHandsRules : hand::bedrockRules;
            return session.Rules().offhand ? hand::javaTwoHandsRules : hand::java189Rules;
        }
    }

    GameTick::GameTick(Deps d)
        : modHost(d.modHost), input(d.input), inputManager(d.inputManager), handRenderer(d.handRenderer),
          sounds(d.sounds), camera(d.camera), player(d.player), blockLight(d.blockLight),
          rainLevel(d.rainLevel), previousRainLevel(d.previousRainLevel), thunderLevel(d.thunderLevel),
          previousThunderLevel(d.previousThunderLevel), tickHud(std::move(d.tickHud)),
          heldItemTicks(std::move(d.heldItemTicks)) {}

    void GameTick::TickHand(GameSession* live) {
        HandRenderer::TickIn handIn;
        handIn.yaw = camera.yaw - 90.0f;
        handIn.pitch = -camera.pitch;
        handIn.main = player.Equipped().held();
        handIn.off = player.Equipped().offhand;
        handIn.slot = player.Equipped().selected;
        handIn.sneaking = player.Sneaking();
        handIn.usePressed = input.Captured() && inputManager.IsDown(Action::Use);
        if (live) {
            handIn.rules = &HandRulesOf(*live);
            handIn.attackStrength =
                live->Rules().attackCooldown ? java::Of(*live).javaPlayer.AttackStrength(1.0f) : 1.0f;
            handIn.useOff = live->Carried().useOffhand;
            handIn.useTicks = heldItemTicks ? heldItemTicks() : -1;
            for (const auto& fx : live->Player().EffectsAt(live->Movement().LastAuthTick())) {
                if (fx.id == 3 || fx.id == 26)
                    handIn.hasteAmplifier = std::max(handIn.hasteAmplifier, fx.amplifier);
                else if (fx.id == 4)
                    handIn.fatigueAmplifier = std::max(handIn.fatigueAmplifier, fx.amplifier);
            }
        }
        const ui::HudItem& userItem = handIn.useOff ? handIn.off : handIn.main;
        handIn.hasAmmo = detail::HasAmmo(player.Equipped(), live, userItem.name);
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

    void GameTick::TickGame(FrameContext& f, FrameLoop& loop) {
        auto& live = f.live;
        auto& underwater = f.underwater;
        auto& damage = loop.damage;
        auto& preview = loop.preview;
        auto& waterVisionTime = loop.waterVisionTime;
        if (loop.darknessSession != live) {
            loop.darkness = {};
            loop.darknessSession = live;
        }
        f.viewTicks = f.localPaused ? 0 : clock.advance(f.dt);
        f.partial = clock.partialTick();
        if (f.localPaused)
            return;
        for (int tick = 0; tick < f.viewTicks; ++tick) {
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
                    double ticks = preview ? loop.previewTicks : 6000.0;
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
                if (!f.replayTicks)
                    TickHand(live);
                if (live)
                    for (const auto& fx : live->Player().EffectsAt(live->Movement().LastAuthTick()))
                        if (fx.id == 30)
                            darknessTicks = fx.ticks;
            }
            loop.darkness.Tick(darknessTicks);
            waterVisionTime =
                underwater ? std::min(600, waterVisionTime + 1) : std::max(0, waterVisionTime - 10);
            if (live) {
                previousRainLevel = rainLevel;
                previousThunderLevel = thunderLevel;
                rainLevel = StepWeather(rainLevel, live->World().RainTarget());
                thunderLevel = StepWeather(thunderLevel, live->World().ThunderTarget());
            }
        }
        if (live)
            for (int tick = 0; tick < f.replayTicks.value_or(0); ++tick)
                TickHand(live);
    }
}
