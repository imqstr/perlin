#include "client/systems/multiplayer/bedrock/handlers/Handlers.hpp"
#include "client/systems/particle/BlockHitEvent.hpp"
#include "util/Log.hpp"
#include "client/systems/multiplayer/bedrock/handlers/HandlerSupport.hpp"

namespace perlin {
    using namespace proto;
    using namespace handlers;

    void bedrock::Handlers::BindLevel(GameSession& game) {
        game.On<LevelEventPacket>([&game](const LevelEventPacket& p) {
            auto& changes = game.BlockChanges();
            auto& world = game.World();

            if (p.event == LevelEventPacketEvent::BlockStartBreak ||
                p.event == LevelEventPacketEvent::BlockStopBreak ||
                p.event == LevelEventPacketEvent::BlockBreakSpeed) {
                const int bx = static_cast<int>(std::floor(p.position.x)),
                          by = static_cast<int>(std::floor(p.position.y)),
                          bz = static_cast<int>(std::floor(p.position.z));
                const auto now = std::chrono::steady_clock::now();
                const auto it = std::ranges::find_if(changes.crackStates,
                                                     [&](const session::BlockChanges::CrackState& c) {
                                                         return c.x == bx && c.y == by && c.z == bz;
                                                     });
                if (p.event == LevelEventPacketEvent::BlockStopBreak) {
                    if (it != changes.crackStates.end())
                        changes.crackStates.erase(it);
                } else {
                    const bool fresh = it == changes.crackStates.end();
                    // A speed update belongs to an existing break, never to the block
                    // placed after it or to an already cancelled break.
                    if (fresh && p.event == LevelEventPacketEvent::BlockBreakSpeed)
                        return;
                    bool present = false;
                    const uint16_t cur = game.NetLevel().GetBlock(bx, by, bz, present);
                    if (!present || !cur ||
                        (!fresh && it->targetBlock != cur &&
                         p.event == LevelEventPacketEvent::BlockBreakSpeed)) {
                        if (!fresh)
                            changes.crackStates.erase(it);
                        return;
                    }
                    if (fresh) {
                        if (bx == changes.lastClearedCrack[0] && by == changes.lastClearedCrack[1] &&
                            bz == changes.lastClearedCrack[2] &&
                            now - changes.lastClearedAt < std::chrono::milliseconds(750))
                            return;
                    }
                    session::BlockChanges::CrackState* c = fresh ? &changes.crackStates.emplace_back() : &*it;
                    if (fresh || c->targetBlock != cur || p.event == LevelEventPacketEvent::BlockStartBreak) {
                        c->targetBlock = cur;
                        c->x = bx;
                        c->y = by;
                        c->z = bz;
                        c->progress = 0.0;
                    } else {
                        c->progress = std::min(
                            1.0, c->progress +
                                     c->perSecond * std::chrono::duration<double>(now - c->since).count());
                    }
                    c->since = now;
                    c->perSecond = static_cast<double>(p.data) / 65535.0 * 20.0;
                }
                return;
            }
            {
                const int ev = static_cast<int>(p.event);
                if ((ev >= 2000 && ev <= 2035) || particle::DecodeBlockHit(ev, p.data) || ev == 3610 ||
                    ev == 3611 || ev == 3614 || ev == 3615 || ev >= 16384) {
                    session::ParticleEvent pe;
                    pe.event = ev;
                    pe.x = p.position.x;
                    pe.y = p.position.y;
                    pe.z = p.position.z;
                    pe.data = static_cast<int32_t>(p.data);
                    game.Events().PushParticle(std::move(pe));
                }
            }
            const auto named = [&](const char* sound, float volume = 1.0f, float pitch = 1.0f) {
                session::SoundRequest r;
                r.name = sound;
                r.x = p.position.x;
                r.y = p.position.y;
                r.z = p.position.z;
                r.volume = volume;
                r.pitch = pitch;
                game.Events().PushSound(std::move(r));
            };
            switch (p.event) {
            case LevelEventPacketEvent::SoundClick:
                named("random.click", 1.0f, 1.0f);
                break;
            case LevelEventPacketEvent::SoundClickFail:
                named("random.click", 1.0f, 0.8f);
                break;
            case LevelEventPacketEvent::SoundShoot:
                named("random.bow");
                break;
            case LevelEventPacketEvent::SoundDoor:
                named("random.door_open");
                break;
            case LevelEventPacketEvent::SoundFizz:
                named("random.fizz", 0.5f);
                break;
            case LevelEventPacketEvent::SoundIgnite:
                named("fire.ignite");
                break;
            case LevelEventPacketEvent::SoundGhast:
                named("mob.ghast.moan");
                break;
            case LevelEventPacketEvent::SoundGhastShoot:
                named("mob.ghast.fireball");
                break;
            case LevelEventPacketEvent::SoundBlazeShoot:
                named("mob.blaze.shoot");
                break;
            case LevelEventPacketEvent::SoundEndermanTeleport:
                named("mob.endermen.portal");
                break;
            case LevelEventPacketEvent::SoundAnvilBreak:
                named("random.anvil_break");
                break;
            case LevelEventPacketEvent::SoundAnvilUse:
                named("random.anvil_use");
                break;
            case LevelEventPacketEvent::SoundAnvilFall:
                named("random.anvil_land");
                break;
            case LevelEventPacketEvent::SoundPop:
                named("random.pop");
                break;
            case LevelEventPacketEvent::SoundPortal:
                named("portal.portal");
                break;
            case LevelEventPacketEvent::SoundOrb: {
                const auto nowMs =
                    static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                              std::chrono::steady_clock::now().time_since_epoch())
                                              .count());
                const auto& orb = game.bedrockSession.lastOrb;
                const float dx = p.position.x - orb.x;
                const float dy = p.position.y - orb.y;
                const float dz = p.position.z - orb.z;
                if (nowMs - orb.timeMs < 200u && dx * dx + dy * dy + dz * dz < 9.0f)
                    break;
                named("random.orb");
                break;
            }
            case LevelEventPacketEvent::SoundTotem:
                named("random.totem");
                break;
            case LevelEventPacketEvent::SoundCamera:
                named("camera.take_picture");
                break;
            case LevelEventPacketEvent::ParticleDestroy: {
                session::SoundRequest r;
                r.kind = session::SoundRequest::Kind::Level;
                r.name = "break";
                r.x = p.position.x;
                r.y = p.position.y;
                r.z = p.position.z;
                r.extra = p.data;
                game.Events().PushSound(std::move(r));
                break;
            }
            default:
                break;
            }
            switch (p.event) {
            case LevelEventPacketEvent::StartRain:
                world.rainTarget = 1.0f;
                break;
            case LevelEventPacketEvent::StopRain:
                world.rainTarget = 0.0f;
                break;
            case LevelEventPacketEvent::StartThunder:
                world.thunderTarget = 1.0f;
                break;
            case LevelEventPacketEvent::StopThunder:
                world.thunderTarget = 0.0f;
                break;
            default:
                break;
            }
        });

        game.On<SetCommandsEnabledPacket>([&game](const SetCommandsEnabledPacket& p) {
            game.World().settings.commandsEnabled = p.enabled;
        });
        game.On<SetDifficultyPacket>([&game](const SetDifficultyPacket& p) {
            game.World().settings.difficulty = static_cast<int>(p.difficulty);
        });
        game.On<GameRulesChangedPacket>([&game](const GameRulesChangedPacket& p) {
            auto& world = game.World();

            for (const GameRuleI32& rule : p.rules) {
                std::string name = rule.name;
                std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                if (const bool* b = std::get_if<bool>(&rule.value))
                    world.settings.rules[name] = *b ? 1 : 0;
                else if (const int32_t* i = std::get_if<int32_t>(&rule.value))
                    world.settings.rules[name] = *i;
            }
            for (const GameRuleI32& rule : p.rules)
                if (EqualsIgnoreCase(rule.name, "dodaylightcycle"))
                    if (const bool* enabled = std::get_if<bool>(&rule.value))
                        game.World().SetDayCycle(*enabled);
        });

        game.On<SetSpawnPositionPacket>([&game](const SetSpawnPositionPacket& p) {
            const BlockCoordinates& world = p.worldPosition;
            const int32_t worldY = static_cast<int32_t>(world.y);
            Log("bedrock", "SetSpawnPosition type={} pos=({},{},{}) dim={} spawn=({},{},{})",
                static_cast<int>(p.spawnType), p.playerPosition.x, static_cast<int32_t>(p.playerPosition.y),
                p.playerPosition.z, p.dimension, world.x, worldY, world.z);
            if (worldY < 1000) {
                game.World().spawn[0] = world.x;
                game.World().spawn[1] = worldY;
                game.World().spawn[2] = world.z;
                game.World().haveWorldSpawn = true;
            }
        });

        game.On<UpdateBlockPacket>([&game](const UpdateBlockPacket& p) {
            auto& chunks = game.chunkPipeline;
            auto& palette = game.Palette();
            auto& level = game.NetLevel();

            std::lock_guard commitLock(chunks.commitMutex);
            if (!chunks.ChunkInputCurrent())
                return;
            const int x = p.position.x, y = static_cast<int32_t>(p.position.y), z = p.position.z;
            constexpr int kLogged = 1500;
            static int blockLogs = 0;
            if (blockLogs < kLogged || PERLIN_ENV("PERLIN_BLOCK_DEBUG")) {
                if (blockLogs < kLogged)
                    ++blockLogs;
                Log("block", "update_block ({},{},{}) layer {} id {} {} afterAuthTick={}", p.position.x,
                    p.position.y, p.position.z, p.layer, static_cast<int32_t>(p.blockRuntimeId),
                    palette.Registry().Name(palette.InternRuntime(static_cast<int32_t>(p.blockRuntimeId))),
                    game.Movement().LastAuthTick());
            }
            game.bedrockPlayer.NoteUnknownBlock(static_cast<int32_t>(p.blockRuntimeId));
            if (p.layer == 0) {
                const uint16_t id = palette.InternRuntime(static_cast<int32_t>(p.blockRuntimeId));
                if (!game.bedrockPlayer.ConfirmPlace(x, y, z, static_cast<int32_t>(p.blockRuntimeId))) {
                    chunks.RecordChunkCellUpdate(x, y, z, 0, id);
                    return;
                }
                auto& mm = mods::ModManager::Instance();
                if (mm.Wants(abi::Event::BlockChanged)) {
                    const uint16_t was = level.GetBlock(x, y, z);
                    if (was != id) {
                        abi::Writer w;
                        w.write(abi::EventBlockChanged{x, y, z, palette.Registry().Name(was),
                                                       palette.Registry().Name(id)});
                        mm.Queue(abi::Event::BlockChanged, std::move(w));
                    }
                }
                level.SetBlock(x, y, z, id);
                chunks.RecordChunkCellUpdate(x, y, z, 0, id);
                const auto now = std::chrono::steady_clock::now();
                std::erase_if(
                    game.BlockChanges().brokenSupports, [&](const session::BlockChanges::BrokenSupport& b) {
                        if (now - b.at > std::chrono::seconds(3))
                            return true;
                        if (b.x != x || b.y != y || b.z != z)
                            return false;
                        if (id != 0)
                            for (const auto& [aboveY, old] : b.above) {
                                bool loaded = false;
                                if (game.NetLevel().GetBlock(b.x, aboveY, b.z, loaded) == 0 && loaded) {
                                    game.NetLevel().SetBlock(b.x, aboveY, b.z, old);
                                    game.chunkPipeline.RecordChunkCellUpdate(b.x, aboveY, b.z, 0, old);
                                }
                            }
                        return true;
                    });
            } else if (p.layer == 1) {
                const uint16_t id = palette.InternRuntime(static_cast<int32_t>(p.blockRuntimeId));
                game.bedrockPlayer.ReceiveLiquid(x, y, z, id);
                chunks.RecordChunkCellUpdate(x, y, z, 1, id);
            }
        });

        game.On<UpdateSubchunkBlocksPacket>([&game](const UpdateSubchunkBlocksPacket& p) {
            auto& chunks = game.chunkPipeline;

            std::lock_guard commitLock(chunks.commitMutex);
            if (!chunks.ChunkInputCurrent())
                return;
            const auto sane = [&](const BlockUpdate& b) {
                const int32_t y = static_cast<int32_t>(b.position.y);
                if (y < -64 || y >= 320 || std::abs(b.position.x) > 30000000 ||
                    std::abs(b.position.z) > 30000000)
                    return false;
                return game.NetLevel().HasChunk(b.position.x >> 4, b.position.z >> 4);
            };
            static int logged = 0;
            if (logged < 100 || PERLIN_ENV("PERLIN_BLOCK_DEBUG")) {
                if (logged < 100)
                    ++logged;
                int ok = 0;
                for (const BlockUpdate& b : p.blocks)
                    ok += sane(b) ? 1 : 0;
                std::cout << "[block] update_subchunk_blocks at (" << p.x << "," << p.y << "," << p.z << ") "
                          << p.blocks.size() << " blocks (" << ok << " applied), " << p.extra.size()
                          << " extra";
                if (!p.blocks.empty())
                    std::cout << "; first (" << p.blocks[0].position.x << ","
                              << static_cast<int32_t>(p.blocks[0].position.y) << "," << p.blocks[0].position.z
                              << ") rid " << p.blocks[0].runtimeId;
                std::cout << " afterAuthTick=" << game.Movement().LastAuthTick() << std::endl;
            }
            for (const BlockUpdate& b : p.extra)
                if (sane(b)) {
                    const uint16_t id = game.Palette().InternRuntime(static_cast<int32_t>(b.runtimeId));
                    game.bedrockPlayer.ReceiveLiquid(b.position.x, static_cast<int32_t>(b.position.y),
                                                     b.position.z, id);
                    chunks.RecordChunkCellUpdate(b.position.x, static_cast<int32_t>(b.position.y),
                                                 b.position.z, 1, id);
                }
            for (const BlockUpdate& b : p.blocks) {
                if (!sane(b))
                    continue;
                game.bedrockPlayer.NoteUnknownBlock(static_cast<int32_t>(b.runtimeId));
                const uint16_t id = game.Palette().InternRuntime(static_cast<int32_t>(b.runtimeId));
                if (game.bedrockPlayer.ConfirmPlace(b.position.x, static_cast<int32_t>(b.position.y),
                                                    b.position.z, static_cast<int32_t>(b.runtimeId)))
                    game.NetLevel().SetBlock(b.position.x, static_cast<int32_t>(b.position.y), b.position.z,
                                             id);
                chunks.RecordChunkCellUpdate(b.position.x, static_cast<int32_t>(b.position.y), b.position.z,
                                             0, id);
            }
        });

        game.On<UpdateBlockSyncedPacket>([&game](const UpdateBlockSyncedPacket& p) {
            auto& chunks = game.chunkPipeline;

            std::lock_guard commitLock(chunks.commitMutex);
            if (!chunks.ChunkInputCurrent())
                return;
            const int x = p.position.x, y = static_cast<int32_t>(p.position.y), z = p.position.z;
            const uint16_t id = game.Palette().InternRuntime(static_cast<int32_t>(p.blockRuntimeId));
            if (p.layer == 0) {
                if (game.bedrockPlayer.ConfirmPlace(x, y, z, static_cast<int32_t>(p.blockRuntimeId)))
                    game.NetLevel().SetBlock(x, y, z, id);
            } else if (p.layer == 1)
                game.bedrockPlayer.ReceiveLiquid(x, y, z, id);
            if (p.layer <= 1)
                chunks.RecordChunkCellUpdate(x, y, z, p.layer, id);
        });
    }
}
