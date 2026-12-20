#pragma once

#include "client/systems/diagnostics/Benchmark.hpp"
#include "client/systems/model/EntityTracker.hpp"

namespace perlin::bench {
    // Keep these render-only actors separate from network, world and input
    // state. They still use the normal model, culling, lighting and item paths.
    inline void UpdateSceneActors(std::vector<entity::Entity>& actors, const Settings& settings,
                                  const Pose& pose, double t) {
        const bool swarm = settings.scene == Scene::Swarm;
        const bool labels = settings.scene == Scene::Labels;
        const bool items = settings.scene == Scene::Items;
        const bool armor = settings.scene == Scene::Armor || settings.scene == Scene::Armor32;
        const bool mixed = settings.scene == Scene::Combined;
        const bool init = actors.size() != static_cast<size_t>(settings.sceneActors);
        if (init)
            actors.resize(settings.sceneActors);
        else if (labels || items || settings.scene == Scene::Crowd || settings.scene == Scene::Horizon)
            return;
        const int width = std::clamp(static_cast<int>(std::ceil(std::sqrt(double(actors.size())))), 1, 80);
        for (size_t i = 0; i < actors.size(); ++i) {
            auto& e = actors[i];
            if (init) {
                e.runtimeId = 0x7ffe000000000000ull + i;
                e.uniqueId = static_cast<int64_t>(e.runtimeId);
                e.spawnSerial = i + 1;
                e.localOnly = true;
                e.isItem = items || (mixed && i % 5 == 0);
                e.isPlayer = armor || labels || (mixed && i % 5 == 1);
                if (e.isItem) {
                    constexpr const char* names[] = {"minecraft:diamond", "minecraft:apple",
                                                     "minecraft:iron_sword", "minecraft:ender_pearl"};
                    e.type = "minecraft:item";
                    e.itemName = names[i % 4];
                    e.itemCount = 1 + static_cast<int>(i % 64);
                    e.itemEnchanted = i % 4 == 2;
                } else if (e.isPlayer) {
                    e.type = "minecraft:player";
                    e.uuid = "scene-" + std::to_string(i);
                    if (labels) {
                        e.name = e.nameTag = "Scene player " + std::to_string(i);
                        e.nameTagKnown = true;
                        e.alwaysShowNameTag = true;
                    } else {
                        e.armor[0] = "minecraft:diamond_helmet";
                        e.armor[1] = "minecraft:diamond_chestplate";
                        e.armor[2] = "minecraft:diamond_leggings";
                        e.armor[3] = "minecraft:diamond_boots";
                        e.mainHand = "minecraft:diamond_sword";
                        e.offHand = "minecraft:shield";
                        e.armorEnchanted[1] = (i % 2) == 0;
                    }
                } else {
                    constexpr const char* mobs[] = {"minecraft:zombie",   "minecraft:cow",
                                                    "minecraft:skeleton", "minecraft:pig",
                                                    "minecraft:creeper",  "minecraft:sheep"};
                    e.type = mobs[i % 6];
                    e.health = 20;
                }
            }

            // Tiered rows occupy the forward frustum. The swarm wraps the
            // camera so a turn continuously brings different actors into view.
            const int row = static_cast<int>(i) / width % 64;
            const double phase = i % 128 * (6.283185307179586 / 128);
            const double wave = std::sin(phase + 2 * t);
            double x = 14 + row * .94;
            double z = (double(i % width) - (width - 1) * .5) * std::min(1.05, x * 1.48 / width);
            double y = -12 + row * .10 + (i / (64 * width)) * 2.3;
            float yaw = 90;
            if (swarm) {
                const double angle = phase + t * .32;
                const double r = 10 + (i / 128) % 48;
                x = r * std::cos(angle);
                z = r * std::sin(angle);
                y = -6 + wave * 4 + double(i % 17) * .5;
                yaw = static_cast<float>(std::remainder(angle * 57.295779513, 360.0));
            } else if (mixed || armor) {
                z += wave * .45;
                yaw += static_cast<float>(wave * 30);
            }
            e.pos = e.prevPos = glm::dvec3(pose.x + x, pose.y + y, pose.z + z);
            e.yaw = e.prevYaw = e.headYaw = e.prevHeadYaw = yaw;
            if (armor || (mixed && e.isPlayer))
                e.swingSerial = static_cast<uint32_t>(t * 2 + i % 3);
        }
    }
}
