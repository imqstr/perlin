#include "client/systems/replay/JavaSessionCache.hpp"
#include "client/systems/model/LocalActor.hpp"
#include "client/systems/replay/ReplayPose.hpp"
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include "network/java/1.20.1/Java1201.hpp"
#include "network/java/JavaChunks.hpp"
#include "network/java/JavaEntityMetadata.hpp"
#include "network/java/JavaWire.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <ranges>

namespace perlin::replay {
    namespace {
        using java::Version;
        using java::Writer;

        constexpr size_t kChangeCap = 120000;
        constexpr size_t kMapUpdateCap = 64;
        constexpr int kMapSide = 128;

        // Packets keep the numbers of protocol 47 where the versions share a meaning, as the session
        // handlers do. The rest have a number of their own.
        enum : uint32_t {
            kJoin = 0x01,
            kEquipment = 0x04,
            kRespawn = 0x07,
            kPosition = 0x08,
            kUseBed = 0x0a,
            kAnimation = 0x0b,
            kSpawnPlayer = 0x0c,
            kSpawnObject = 0x0e,
            kSpawnMob = 0x0f,
            kSpawnPainting = 0x10,
            kSpawnOrb = 0x11,
            kDestroy = 0x13,
            kMove = 0x15,
            kLook = 0x16,
            kMoveLook = 0x17,
            kTeleport = 0x18,
            kHeadLook = 0x19,
            kAttach = 0x1b,
            kMetadata = 0x1c,
            kEffect = 0x1d,
            kRemoveEffect = 0x1e,
            kAttributes = 0x20,
            kColumn = 0x21,
            kBlocks = 0x22,
            kBlock = 0x23,
            kBlockAction = 0x24,
            kColumnBatch = 0x26,
            kExplosion = 0x27,
            kGameState = 0x2b,
            kWindowSlot = 0x2f,
            kWindowItems = 0x30,
            kSign = 0x33,
            kMap = 0x34,
            kBlockEntity = 0x35,
            kPlayerList = 0x38,
            kObjective = 0x3b,
            kScore = 0x3c,
            kDisplay = 0x3d,
            kTeam = 0x3e,
            kCamera = 0x43,
            kBorder = 0x44,
            kEntityNbt = 0x49,

            kIgnored = 0x200,
            kUnload,
            kBiomes,
            kBoss,
            kPassengers,
            kModernSpawn,
            kModernList,
            kListRemove,
            kBorderInit,
            kLatest,    // only the last packet with this number matters
            kMomentary, // recorded, but not part of the state
        };

        uint32_t Shared189(uint32_t id) {
            switch (id) {
            case 0x00: // keep alive
            case 0x32: // window transaction
            case 0x36: // sign editor
            case 0x3a: // completion
            case 0x3f: // plugin message
            case 0x40: // disconnect
            case 0x46: // compression
            case 0x48: // resource pack
                return kIgnored;
            case 0x03: // time
            case 0x05: // world spawn
            case 0x06: // health
            case 0x09: // held slot
            case 0x1f: // experience
            case 0x39: // abilities
            case 0x41: // difficulty
            case kCamera:
            case 0x47: // tab list header
                return kLatest;
            case 0x02:
            case 0x0d:
            case 0x12:
            case 0x14:
            case 0x1a:
            case kBlockAction:
            case 0x25:
            case 0x28:
            case 0x29:
            case 0x2a:
            case 0x2c:
            case 0x2d:
            case 0x2e:
            case 0x31:
            case 0x37:
            case 0x42:
            case 0x45:
                return kMomentary;
            default:
                return id;
            }
        }

        uint32_t Shared1122(uint32_t id) {
            switch (id) {
            case 0x0c:
                return kBoss;
            case 0x1d:
                return kUnload;
            case 0x1f: // keep alive
            case 0x29: // vehicle correction
                return kIgnored;
            case 0x20:
                return kColumn;
            case 0x43:
                return kPassengers;
            default:
                break;
            }
            const uint32_t shared = java::v1122::SessionHandler(id);
            return shared < 0x100 ? Shared189(shared) : kMomentary;
        }

        uint32_t Shared1201(uint32_t id) {
            switch (id) {
            case 0x00: // bundle
            case 0x06: // block prediction
            case 0x0f: // completion
            case 0x17: // plugin message
            case 0x1a: // disconnect
            case 0x23: // keep alive
            case 0x2e: // vehicle correction
            case 0x2f: // book
            case 0x31: // sign editor
            case 0x32: // ping
            case 0x40: // resource pack
                return kIgnored;
            case 0x01:
                return kModernSpawn;
            case 0x02:
                return kSpawnOrb;
            case 0x03:
                return kSpawnPlayer;
            case 0x08:
                return kBlockEntity;
            case 0x09:
                return kBlockAction;
            case 0x0a:
                return kBlock;
            case 0x0b:
                return kBoss;
            case 0x0d:
                return kBiomes;
            case 0x12:
                return kWindowItems;
            case 0x14:
                return kWindowSlot;
            case 0x1d:
                return kExplosion;
            case 0x1e:
                return kUnload;
            case 0x1f:
                return kGameState;
            case 0x22:
                return kBorderInit;
            case 0x47:
            case 0x48:
            case 0x49:
            case 0x4a:
            case 0x4b:
                return kBorder;
            case 0x24:
                return kColumn;
            case 0x28:
                return kJoin;
            case 0x29:
                return kMap;
            case 0x2b:
                return kMove;
            case 0x2c:
                return kMoveLook;
            case 0x2d:
                return kLook;
            case 0x39:
                return kListRemove;
            case 0x3a:
                return kModernList;
            case 0x3c:
                return kPosition;
            case 0x3e:
                return kDestroy;
            case 0x3f:
                return kRemoveEffect;
            case 0x41:
                return kRespawn;
            case 0x42:
                return kHeadLook;
            case 0x43:
                return kBlocks;
            case 0x51:
                return kDisplay;
            case 0x52:
                return kMetadata;
            case 0x53:
                return kAttach;
            case 0x55:
                return kEquipment;
            case 0x58:
                return kObjective;
            case 0x59:
                return kPassengers;
            case 0x5a:
                return kTeam;
            case 0x5b:
                return kScore;
            case 0x68:
                return kTeleport;
            case 0x6a:
                return kAttributes;
            case 0x6c:
                return kEffect;
            case 0x0c: // difficulty
            case 0x34: // abilities
            case 0x45: // server data
            case 0x4c: // camera
            case 0x4d: // held slot
            case 0x4e: // chunk centre
            case 0x4f: // view distance
            case 0x50: // world spawn
            case 0x56: // experience
            case 0x57: // health
            case 0x5c: // simulation distance
            case 0x5e: // time
            case 0x65: // tab list header
            case 0x6b: // features
            case 0x6d: // recipes
            case 0x6e: // tags
                return kLatest;
            default:
                return kMomentary;
            }
        }

        uint32_t SharedPacket(Version version, uint32_t id) {
            switch (version) {
            case Version::Release189:
                return Shared189(id);
            case Version::Release1122:
                return Shared1122(id);
            case Version::Release1201:
                return Shared1201(id);
            }
            return kIgnored;
        }

        std::string Text(std::span<const uint8_t> bytes) {
            return {bytes.begin(), bytes.end()};
        }

        std::string Number(uint64_t value) {
            return std::to_string(value);
        }

        struct NativeIds {
            uint32_t column, block, position, list, listRemove, held, camera;
        };
        constexpr NativeIds IdsOf(Version version) {
            switch (version) {
            case Version::Release1122:
                return {0x20, 0x0b, 0x2f, 0x2e, 0x2e, 0x3a, 0x39};
            case Version::Release1201:
                return {0x24, 0x0a, 0x3c, 0x3a, 0x39, 0x4d, 0x4c};
            default:
                return {0x21, 0x23, 0x08, 0x38, 0x38, 0x09, 0x43};
            }
        }

        template <class T> void Overwrite(std::vector<uint8_t>& body, size_t at, T bits) {
            for (size_t i = 0; i < sizeof(T); ++i)
                body[at + i] = static_cast<uint8_t>(bits >> (8 * (sizeof(T) - 1 - i)));
        }
        double ReadCoordinate(java::Reader& in, bool fixed) {
            return fixed ? std::bit_cast<int32_t>(in.U32()) / 32.0 : in.F64();
        }
    }

    bool IsJavaWorldPacket(Version version, uint32_t id) {
        switch (SharedPacket(version, id)) {
        case kColumn:
        case kColumnBatch:
        case kUnload:
        case kBlock:
        case kBlocks:
        case kBlockAction:
        case kBiomes:
        case kExplosion:
            return true;
        default:
            return false;
        }
    }

    bool JavaSessionCache::Keeps(Dir dir, uint32_t id) const {
        return dir == Dir::ToServer || id == entity::kLocalActorRecord ||
               SharedPacket(version, id) != kIgnored;
    }

    void JavaSessionCache::Put(Updates& updates, Entry entry, int group, std::vector<std::string> parts) {
        std::ranges::sort(parts);
        std::erase_if(updates, [&](const Update& old) {
            return old.group == group && std::ranges::includes(parts, old.parts);
        });
        updates.push_back({std::move(entry), group, std::move(parts)});
    }

    JavaSessionCache::Entry JavaSessionCache::Synthetic(uint32_t id, std::vector<uint8_t> body) {
        return {++seq, id, std::move(body)};
    }

    JavaSessionCache::Updates* JavaSessionCache::ActorUpdates(uint32_t actor) {
        if (join && actor == self)
            return &selfUpdates;
        const auto found = actors.find(actor);
        return found == actors.end() ? nullptr : &found->second.updates;
    }

    void JavaSessionCache::OnPacket(Dir dir, uint32_t id, const std::vector<uint8_t>& body) {
        if (dir == Dir::ToServer) {
            constexpr uint32_t heldSlot = 0x09;
            if (id == heldSlot && body.size() == 2)
                latest[Number(IdsOf(version).held)] = Synthetic(IdsOf(version).held, {body[1]});
            ReadAuthInputPose({dir, 0, id, body}, pose);
            return;
        }
        Entry entry{++seq, id, body};
        if (id == entity::kLocalActorRecord) {
            uint64_t actorId = 0;
            bool removed = false;
            entity::LocalActor actor;
            if (!entity::DecodeLocalActor(body, actorId, removed, actor))
                return;
            if (removed)
                localActors.erase(actorId);
            else if (localActors.contains(actorId) || localActors.size() < entity::kLocalActorLimit)
                localActors[actorId] = std::move(entry);
            return;
        }

        java::Reader in{body};
        const uint32_t shared = SharedPacket(version, id);
        switch (shared) {
        case kIgnored:
        case kMomentary:
        case kBiomes:
        case kBlockAction:
            return;
        case kLatest:
            latest[Number(id)] = std::move(entry);
            return;
        case kJoin:
            return Join(std::move(entry), in);
        case kRespawn:
            return Respawn(std::move(entry), in);
        case kPosition:
            position = std::move(entry);
            return;
        case kColumn:
        case kColumnBatch:
        case kUnload:
        case kBlock:
        case kBlocks:
        case kExplosion:
        case kSign:
        case kBlockEntity:
            return OnWorld(shared, std::move(entry), in);
        case kSpawnPlayer:
        case kSpawnObject:
        case kSpawnMob:
        case kSpawnPainting:
        case kSpawnOrb:
        case kModernSpawn:
            return OnSpawn(shared, std::move(entry), in);
        case kMove:
        case kLook:
        case kMoveLook:
        case kTeleport:
        case kHeadLook:
            OnMove(shared, in);
            return;
        case kDestroy: {
            const uint32_t count = in.Var();
            for (uint32_t i = 0; i < count && in.ok; ++i)
                if (const uint32_t actor = in.Var(); in.ok)
                    RemoveActor(actor);
            return;
        }
        case kEquipment:
        case kUseBed:
        case kAnimation:
        case kAttach:
        case kMetadata:
        case kEffect:
        case kRemoveEffect:
        case kAttributes:
        case kPassengers:
        case kEntityNbt:
            return OnActorUpdate(shared, std::move(entry), in);
        case kPlayerList:
            return OnPlayerList(std::move(entry), in);
        case kModernList:
            return OnModernPlayerList(std::move(entry), in);
        default:
            return OnInterface(shared, std::move(entry), in);
        }
    }

    void JavaSessionCache::Join(Entry entry, java::Reader& in) {
        self = in.U32();
        if (Modern()) {
            in.Raw(3); // hardcore, game mode, previous game mode
            const uint32_t names = in.Var();
            for (uint32_t i = 0; i < names && in.ok; ++i)
                in.String();
            size_t budget = 10'000'000;
            if (in.U8() == 10) {
                in.Raw(in.U16());
                java::SkipNbtPayload(in, 10, 0, budget);
            }
            world = in.String();
            world += '\n' + in.String();
        } else {
            in.U8();
            world =
                Number(version == Version::Release1122 ? in.U32()
                                                       : static_cast<uint32_t>(static_cast<int8_t>(in.U8())));
        }
        join = std::move(entry);
        respawn.reset();
        selfUpdates.clear();
    }

    void JavaSessionCache::Respawn(Entry entry, java::Reader& in) {
        std::string next;
        if (Modern()) {
            next = in.String();
            next += '\n' + in.String();
        } else {
            next = Number(in.U32());
        }
        // The player starts over; the world only does in another dimension.
        selfUpdates.clear();
        position.reset();
        const NativeIds ids = IdsOf(version);
        latest.erase(Number(ids.held));
        latest.erase(Number(ids.camera));
        std::erase_if(latest, [](const auto& item) {
            return item.first.starts_with("inventory") || item.first.starts_with("border") ||
                   item.first == "state 3";
        });
        if (next != world) {
            columns.clear();
            changes = 0;
            actors.clear();
            localActors.clear();
            std::erase_if(listed, [](const auto& item) {
                return item.second.removed;
            });
        }
        world = std::move(next);
        respawn = std::move(entry);
    }

    void JavaSessionCache::PutChange(ColumnKey column, std::string key, Entry entry) {
        const auto found = columns.find(column);
        if (found == columns.end())
            return;
        auto& kept = found->second.changes;
        if (kept.insert_or_assign(std::move(key), std::move(entry)).second)
            ++changes;
        if (changes > kChangeCap) {
            kept.erase(std::ranges::min_element(kept, {}, [](const auto& item) {
                return item.second.seq;
            }));
            --changes;
        }
    }

    void JavaSessionCache::PutBlock(int x, int y, int z, Entry entry) {
        PutChange({x >> 4, z >> 4},
                  "block " + Number(x & 15) + " " + std::to_string(y) + " " + Number(z & 15),
                  std::move(entry));
    }

    void JavaSessionCache::OnWorld(uint32_t shared, Entry entry, java::Reader& in) {
        const auto readPosition = [&](int& x, int& y, int& z) {
            if (Modern()) {
                const uint64_t packed = in.U64();
                x = java::v763::Signed(packed >> 38, 26);
                y = java::v763::Signed(packed, 12);
                z = java::v763::Signed(packed >> 12, 26);
            } else {
                in.Position(x, y, z);
            }
            return in.ok;
        };
        const auto drop = [&](ColumnKey key) {
            const auto found = columns.find(key);
            if (found == columns.end())
                return;
            changes -= found->second.changes.size();
            columns.erase(found);
        };
        int x = 0, y = 0, z = 0;
        switch (shared) {
        case kColumn: {
            const ColumnKey key{std::bit_cast<int32_t>(in.U32()), std::bit_cast<int32_t>(in.U32())};
            const bool full = Modern() || in.U8() != 0;
            const uint32_t mask = Modern() ? 1 : version == Version::Release1122 ? in.Var() : in.U16();
            if (!in.ok)
                return;
            if (!full) {
                PutChange(key, "sections " + Number(mask), std::move(entry));
                return;
            }
            drop(key);
            if (mask || version != Version::Release189)
                columns[key].full = std::move(entry);
            return;
        }
        case kColumnBatch:
            OnColumnBatch(in);
            return;
        case kUnload: {
            const ColumnKey key{std::bit_cast<int32_t>(in.U32()), std::bit_cast<int32_t>(in.U32())};
            if (in.ok)
                drop(key);
            return;
        }
        case kBlock:
            if (readPosition(x, y, z))
                PutBlock(x, y, z, std::move(entry));
            return;
        case kBlocks: {
            ColumnKey key;
            std::string cells = "blocks";
            if (Modern()) {
                const uint64_t section = in.U64();
                key = {java::v763::Signed(section >> 42, 22), java::v763::Signed(section >> 20, 22)};
                cells += " " + std::to_string(java::v763::Signed(section, 20));
            } else {
                const int cx = std::bit_cast<int32_t>(in.U32());
                key = {cx, std::bit_cast<int32_t>(in.U32())};
            }
            const uint32_t count = in.Var();
            for (uint32_t i = 0; i < count && in.ok; ++i) {
                if (Modern()) {
                    cells += " " + Number(java::v763::VarLong(in) & 0xfff);
                } else {
                    cells += " " + Number(in.U16());
                    in.Var();
                }
            }
            if (in.ok)
                PutChange(key, std::move(cells), std::move(entry));
            return;
        }
        case kExplosion:
            OnExplosion(in);
            return;
        default:
            if (readPosition(x, y, z))
                PutChange({x >> 4, z >> 4},
                          "entity " + Number(x & 15) + " " + std::to_string(y) + " " + Number(z & 15),
                          std::move(entry));
            return;
        }
    }

    // Protocol 47 sends the first columns together. Keep them apart so each can change on its own.
    void JavaSessionCache::OnColumnBatch(java::Reader& in) {
        const bool sky = in.U8() != 0;
        const uint32_t count = in.Var();
        if (!in.ok || count > in.Remaining() / 10)
            return;
        std::vector<java::ChunkColumn> batch(count);
        for (auto& column : batch) {
            column.x = std::bit_cast<int32_t>(in.U32());
            column.z = std::bit_cast<int32_t>(in.U32());
            column.mask = in.U16();
        }
        for (const auto& column : batch) {
            const auto data = in.Raw(java::ColumnBytes(column.mask, sky, true));
            if (!in.ok)
                return;
            Writer single;
            single.U32(std::bit_cast<uint32_t>(column.x));
            single.U32(std::bit_cast<uint32_t>(column.z));
            single.U8(1);
            single.U16(column.mask);
            single.Array(data);
            Entry entry = Synthetic(IdsOf(version).column, std::move(single.bytes));
            java::Reader body{entry.body};
            // The reader looks at bytes the entry owns, and moving the entry keeps them in place.
            OnWorld(kColumn, std::move(entry), body);
        }
    }

    // The client clears the listed cells itself; no block packet follows.
    void JavaSessionCache::OnExplosion(java::Reader& in) {
        std::array<double, 3> centre{};
        for (double& value : centre)
            value = Modern() ? in.F64() : in.F32();
        in.F32();
        const uint32_t count = Modern() ? in.Var() : in.U32();
        if (!in.ok || count > in.Remaining() / 3 || !std::ranges::all_of(centre, [](double value) {
                return std::isfinite(value) && std::abs(value) < 3.0e7;
            }))
            return;
        std::array<int, 3> base{};
        for (size_t i = 0; i < base.size(); ++i)
            base[i] = static_cast<int>(Modern() ? std::floor(centre[i]) : centre[i]);
        for (uint32_t i = 0; i < count; ++i) {
            const int x = base[0] + static_cast<int8_t>(in.U8()), y = base[1] + static_cast<int8_t>(in.U8()),
                      z = base[2] + static_cast<int8_t>(in.U8());
            Writer air;
            if (Modern())
                air.U64((static_cast<uint64_t>(x) & 0x3ffffff) << 38 |
                        (static_cast<uint64_t>(z) & 0x3ffffff) << 12 | (static_cast<uint64_t>(y) & 0xfff));
            else
                air.Position(x, y, z);
            air.Var(0);
            PutBlock(x, y, z, Synthetic(IdsOf(version).block, std::move(air.bytes)));
        }
    }

    void JavaSessionCache::OnSpawn(uint32_t shared, Entry entry, java::Reader& in) {
        const bool fixed = version == Version::Release189;
        const uint32_t id = in.Var();
        Actor actor;
        if (shared == kSpawnPlayer)
            actor.uuid = Text(in.Raw(16));
        else if (shared == kModernSpawn || (!fixed && shared != kSpawnOrb))
            in.Raw(16);
        if (shared == kModernSpawn)
            in.Var();
        else if (shared == kSpawnObject)
            in.U8();
        else if (shared == kSpawnMob)
            fixed ? in.U8() : in.Var();
        if (shared != kSpawnPainting) {
            actor.position = in.at;
            in.Raw(fixed ? 12 : 24);
            const bool pitchFirst = shared == kSpawnObject || shared == kModernSpawn;
            if (shared != kSpawnOrb) {
                actor.yaw = in.at + (pitchFirst ? 1 : 0);
                actor.pitch = in.at + (pitchFirst ? 0 : 1);
                in.Raw(2);
                if (shared == kSpawnMob || shared == kModernSpawn) {
                    actor.head = in.at;
                    in.U8();
                }
            }
        }
        if (!in.ok)
            return;
        RemoveActor(id);
        actor.spawn = std::move(entry);
        actors.insert_or_assign(id, std::move(actor));
    }

    void JavaSessionCache::OnMove(uint32_t shared, java::Reader& in) {
        const bool fixed = version == Version::Release189;
        const auto found = actors.find(in.Var());
        if (found == actors.end())
            return;
        Actor& actor = found->second;
        auto& body = actor.spawn.body;
        if (shared == kHeadLook) {
            const uint8_t head = in.U8();
            if (!in.ok)
                return;
            if (actor.head) {
                body[actor.head] = head;
            } else {
                Entry entry = Synthetic(version == Version::Release1201   ? 0x42
                                        : version == Version::Release1122 ? 0x36
                                                                          : kHeadLook,
                                        {in.data.begin(), in.data.end()});
                Put(actor.updates, std::move(entry), kHeadLook, {});
            }
            return;
        }
        if (shared != kLook && actor.position) {
            java::Reader spawned{body, actor.position};
            std::array<double, 3> next{};
            for (double& value : next)
                value = ReadCoordinate(spawned, fixed);
            for (double& value : next) {
                if (shared == kTeleport)
                    value = ReadCoordinate(in, fixed);
                else
                    value +=
                        fixed ? static_cast<int8_t>(in.U8()) / 32.0 : java::v1122::RelativeCoordinate(in);
            }
            if (!in.ok)
                return;
            for (size_t i = 0; i < next.size(); ++i) {
                if (fixed)
                    Overwrite(body, actor.position + i * 4,
                              std::bit_cast<uint32_t>(static_cast<int32_t>(std::lround(next[i] * 32))));
                else
                    Overwrite(body, actor.position + i * 8, std::bit_cast<uint64_t>(next[i]));
            }
        }
        if (shared != kMove && actor.yaw) {
            const uint8_t yaw = in.U8(), pitch = in.U8();
            if (!in.ok)
                return;
            body[actor.yaw] = yaw;
            body[actor.pitch] = pitch;
        }
    }

    void JavaSessionCache::RemoveActor(uint32_t id) {
        const auto found = actors.find(id);
        if (found == actors.end())
            return;
        const std::string uuid = std::move(found->second.uuid);
        actors.erase(found);
        if (const auto player = listed.find(uuid); player != listed.end() && player->second.removed)
            ForgetListed(uuid);
    }

    // Servers list a fake player only while it spawns. Its name and skin have to stay as long as it does.
    void JavaSessionCache::ForgetListed(const std::string& uuid) {
        const auto found = listed.find(uuid);
        if (found == listed.end())
            return;
        found->second.removed = std::ranges::any_of(actors, [&](const auto& item) {
            return item.second.uuid == uuid;
        });
        if (!found->second.removed)
            listed.erase(found);
    }

    void JavaSessionCache::OnActorUpdate(uint32_t shared, Entry entry, java::Reader& in) {
        const bool attach = shared == kAttach;
        const uint32_t actor = attach ? in.U32() : in.Var();
        Updates* updates = in.ok ? ActorUpdates(actor) : nullptr;
        if (!updates)
            return;
        const auto removeGroup = [&](int group) {
            std::erase_if(*updates, [&](const Update& update) {
                return update.group == group;
            });
        };
        std::vector<std::string> parts;
        switch (shared) {
        case kAnimation:
            if (in.U8() == 2 && in.ok)
                removeGroup(kUseBed);
            return;
        case kAttach:
            in.U32();
            parts.push_back(version == Version::Release189 && in.U8() ? "leash" : "seat");
            break;
        case kPassengers:
            if (in.Var() == 0) {
                removeGroup(shared);
                return;
            }
            break;
        case kEffect:
        case kRemoveEffect: {
            const std::string effect = Number(Modern() ? in.Var() : in.U8());
            if (shared == kEffect) {
                parts.push_back(effect);
                break;
            }
            std::erase_if(*updates, [&](const Update& update) {
                return update.group == kEffect && update.parts.front() == effect;
            });
            return;
        }
        case kEquipment:
            if (!Modern()) {
                parts.push_back(Number(version == Version::Release1122 ? in.Var() : in.U16()));
                break;
            }
            for (bool more = true; more;) {
                const uint8_t slot = in.U8();
                java::Slot item;
                if (!java::v763::ReadItem(in, item))
                    return;
                parts.push_back(Number(slot & 0x7f));
                more = (slot & 0x80) != 0;
            }
            break;
        case kAttributes: {
            const uint32_t count = Modern() ? in.Var() : in.U32();
            for (uint32_t i = 0; i < count && in.ok; ++i) {
                parts.push_back(in.String());
                in.F64();
                const uint32_t modifiers = in.Var();
                if (modifiers > in.Remaining() / 25)
                    return;
                in.Raw(size_t{modifiers} * 25);
            }
            break;
        }
        case kMetadata: {
            std::vector<uint8_t> fields;
            bool valid = false;
            if (Modern()) {
                std::vector<java::Metadata> values;
                valid = java::v763::ReadMetadata(in, values);
                for (const auto& value : values)
                    fields.push_back(value.index);
            } else if (version == Version::Release1122) {
                std::vector<java::v1122::MetadataValue> values;
                valid = java::v1122::ReadMetadata(in, values);
                for (const auto& value : values)
                    fields.push_back(value.index);
            } else {
                std::vector<java::Metadata> values;
                valid = java::ReadMetadata(in, values);
                for (const auto& value : values)
                    fields.push_back(value.index);
            }
            if (!valid)
                return;
            for (const uint8_t field : fields)
                parts.push_back(Number(field));
            break;
        }
        default:
            break;
        }
        if (in.ok)
            Put(*updates, std::move(entry), static_cast<int>(shared), std::move(parts));
    }

    void JavaSessionCache::OnPlayerList(Entry entry, java::Reader& in) {
        const uint32_t action = in.Var(), count = in.Var();
        for (uint32_t i = 0; i < count && in.ok; ++i) {
            const std::string uuid = Text(in.Raw(16));
            const size_t start = in.at;
            switch (action) {
            case 0: {
                in.String();
                const uint32_t properties = in.Var();
                for (uint32_t property = 0; property < properties && in.ok; ++property) {
                    in.String();
                    in.String();
                    if (in.U8())
                        in.String();
                }
                in.Var();
                in.Var();
                if (in.U8())
                    in.String();
                break;
            }
            case 1:
            case 2:
                in.Var();
                break;
            case 3:
                if (in.U8())
                    in.String();
                break;
            case 4:
                if (in.ok)
                    ForgetListed(uuid);
                continue;
            default:
                return;
            }
            if (!in.ok || (action != 0 && !listed.contains(uuid)))
                continue;
            Writer single;
            single.Var(action);
            single.Var(1);
            single.Raw({reinterpret_cast<const uint8_t*>(uuid.data()), uuid.size()});
            single.Raw(in.data.subspan(start, in.at - start));
            ListedPlayer& player = listed[uuid];
            player.removed = false;
            Put(player.updates, Synthetic(entry.id, std::move(single.bytes)), 0,
                action == 0 ? std::vector<std::string>{"0", "1", "2", "3"}
                            : std::vector<std::string>{Number(action)});
        }
    }

    void JavaSessionCache::OnModernPlayerList(Entry entry, java::Reader& in) {
        const uint8_t actions = in.U8();
        const uint32_t count = in.Var();
        std::vector<std::string> parts;
        for (int bit = 0; bit < 6; ++bit)
            if (actions & (1 << bit))
                parts.push_back(Number(bit));
        for (uint32_t i = 0; i < count && in.ok; ++i) {
            const std::string uuid = Text(in.Raw(16));
            const size_t start = in.at;
            if (actions & 1) {
                in.String();
                const uint32_t properties = in.Var();
                for (uint32_t property = 0; property < properties && in.ok; ++property) {
                    in.String();
                    in.String();
                    if (in.U8())
                        in.String();
                }
            }
            if ((actions & 2) && in.U8()) {
                in.Raw(24);
                in.Array();
                in.Array();
            }
            if (actions & 4)
                in.Var();
            if (actions & 8)
                in.U8();
            if (actions & 16)
                in.Var();
            if ((actions & 32) && in.U8())
                in.String();
            if (!in.ok || (!(actions & 1) && !listed.contains(uuid)))
                continue;
            Writer single;
            single.U8(actions);
            single.Var(1);
            single.Raw({reinterpret_cast<const uint8_t*>(uuid.data()), uuid.size()});
            single.Raw(in.data.subspan(start, in.at - start));
            ListedPlayer& player = listed[uuid];
            player.removed = false;
            Put(player.updates, Synthetic(entry.id, std::move(single.bytes)), 0, parts);
        }
    }

    void JavaSessionCache::OnInterface(uint32_t shared, Entry entry, java::Reader& in) {
        switch (shared) {
        case kListRemove: {
            const uint32_t count = in.Var();
            for (uint32_t i = 0; i < count && in.ok; ++i)
                if (const std::string uuid = Text(in.Raw(16)); in.ok)
                    ForgetListed(uuid);
            return;
        }
        case kGameState: {
            const uint8_t reason = in.U8();
            if (reason == 1 || reason == 2)
                latest["state rain"] = std::move(entry);
            else if (reason == 3 || reason == 7 || reason == 8)
                latest["state " + Number(reason)] = std::move(entry);
            return;
        }
        case kWindowItems:
            if (in.U8() == 0) {
                std::erase_if(latest, [](const auto& item) {
                    return item.first.starts_with("inventory");
                });
                latest["inventory"] = std::move(entry);
            }
            return;
        case kWindowSlot:
            if (in.U8() == 0) {
                if (Modern())
                    in.Var();
                latest["inventory " + Number(in.U16())] = std::move(entry);
            }
            return;
        case kDisplay:
            latest["display " + Number(in.U8())] = std::move(entry);
            return;
        case kBorder:
        case kBorderInit: {
            const std::string action = Modern() ? Number(entry.id) : Number(in.Var());
            if (shared == kBorderInit || (!Modern() && action == "3")) {
                std::erase_if(latest, [](const auto& item) {
                    return item.first.starts_with("border");
                });
            }
            latest["border " + action] = std::move(entry);
            return;
        }
        case kMap:
            OnMap(std::move(entry), in);
            return;
        case kBoss: {
            const std::string uuid = Text(in.Raw(16));
            const uint32_t action = in.Var();
            if (!in.ok)
                return;
            if (action <= 1)
                bosses.erase(uuid);
            if (action != 1 && (action == 0 || bosses.contains(uuid)))
                Put(bosses[uuid], std::move(entry), 0, {Number(action)});
            return;
        }
        case kTeam: {
            const std::string name = in.String();
            const uint8_t mode = in.U8();
            if (!in.ok)
                return;
            if (mode <= 1)
                teams.erase(name);
            if (mode == 1 || (mode != 0 && !teams.contains(name)))
                return;
            // Joining and leaving undo each other when they name the same members.
            const std::string part = mode < 3 ? Number(mode) : "members " + Text(in.Raw(in.Remaining()));
            Put(teams[name], std::move(entry), 0, {part});
            return;
        }
        case kObjective: {
            const std::string name = in.String();
            const uint8_t mode = in.U8();
            if (!in.ok)
                return;
            if (mode == 0) {
                objectives[name] = {std::move(entry), std::nullopt};
            } else if (const auto found = objectives.find(name); found != objectives.end()) {
                if (mode == 2) {
                    found->second.update = std::move(entry);
                } else {
                    objectives.erase(found);
                    std::erase_if(scores, [&](const auto& item) {
                        return item.first.first == name;
                    });
                }
            }
            return;
        }
        case kScore: {
            const std::string owner = in.String();
            const uint32_t action = in.Var();
            const std::string objective = in.String();
            if (!in.ok)
                return;
            if (action != 1)
                scores[{objective, owner}] = std::move(entry);
            else
                std::erase_if(scores, [&](const auto& item) {
                    return item.first.second == owner && (objective.empty() || item.first.first == objective);
                });
            return;
        }
        default:
            return;
        }
    }

    void JavaSessionCache::OnMap(Entry entry, java::Reader& in) {
        const uint32_t id = in.Var();
        in.U8();
        if (Modern()) {
            in.U8();
            const uint32_t icons = in.U8() ? in.Var() : 0;
            for (uint32_t i = 0; i < icons && in.ok; ++i) {
                in.Var();
                in.Raw(3);
                if (in.U8())
                    in.String();
            }
        } else {
            if (version == Version::Release1122)
                in.U8();
            in.Raw(size_t{in.Var()} * 3);
        }
        const uint8_t width = in.U8();
        std::string part = "icons";
        if (width) {
            const uint8_t height = in.U8(), x = in.U8(), y = in.U8();
            if (width == kMapSide && height == kMapSide)
                maps.erase(id);
            part = Number(x) + " " + Number(y) + " " + Number(width) + " " + Number(height);
        }
        if (!in.ok)
            return;
        Updates& updates = maps[id];
        Put(updates, std::move(entry), 0, {std::move(part)});
        if (updates.size() > kMapUpdateCap)
            updates.erase(updates.begin() + 1);
    }

    // Placing the player ends the loading screen, and a stored correction may be relative to a pose the
    // replay does not have.
    std::optional<JavaSessionCache::Entry> JavaSessionCache::PositionPacket() const {
        if (!pose.known)
            return position;
        Writer body;
        body.F64(pose.x);
        body.F64(pose.y - kPlayerEyeHeight);
        body.F64(pose.z);
        body.F32(pose.yaw);
        body.F32(pose.pitch);
        body.U8(0);
        if (version != Version::Release189)
            body.Var(0);
        return Entry{seq, IdsOf(version).position, std::move(body.bytes)};
    }

    std::vector<Record> JavaSessionCache::Snapshot() const {
        if (!join)
            return {};
        std::vector<Record> out;
        std::vector<const Entry*> phase;
        const auto emit = [&](const Entry& entry) {
            out.push_back({Dir::ToClient, 0, entry.id, entry.body});
        };
        // Packets keep their order within a phase, and each phase only needs the ones before it.
        const auto flush = [&] {
            std::ranges::sort(phase, {}, &Entry::seq);
            for (const Entry* entry : phase)
                emit(*entry);
            phase.clear();
        };
        const auto add = [&](const Updates& updates) {
            for (const Update& update : updates)
                phase.push_back(&update.entry);
        };

        emit(*join);
        if (respawn)
            emit(*respawn);
        for (const auto& [key, entry] : latest)
            phase.push_back(&entry);
        flush();
        for (const auto& [uuid, player] : listed)
            add(player.updates);
        for (const auto& [name, objective] : objectives) {
            phase.push_back(&objective.create);
            if (objective.update)
                phase.push_back(&*objective.update);
        }
        for (const auto& [key, entry] : scores)
            phase.push_back(&entry);
        for (const auto& group : {&teams, &bosses})
            for (const auto& [key, updates] : *group)
                add(updates);
        for (const auto& [id, updates] : maps)
            add(updates);
        flush();
        for (const auto& [key, column] : columns)
            phase.push_back(&column.full);
        flush();
        for (const auto& [key, column] : columns)
            for (const auto& [cell, entry] : column.changes)
                phase.push_back(&entry);
        flush();
        for (const auto& [id, actor] : actors)
            phase.push_back(&actor.spawn);
        flush();
        for (const auto& [id, actor] : actors)
            add(actor.updates);
        add(selfUpdates);
        flush();
        for (const auto& [id, entry] : localActors)
            phase.push_back(&entry);
        flush();
        const NativeIds ids = IdsOf(version);
        for (const auto& [uuid, player] : listed) {
            if (!player.removed)
                continue;
            Writer remove;
            if (!Modern())
                remove.Var(4);
            remove.Var(1);
            remove.Raw({reinterpret_cast<const uint8_t*>(uuid.data()), uuid.size()});
            out.push_back({Dir::ToClient, 0, ids.listRemove, std::move(remove.bytes)});
        }
        if (const auto placed = PositionPacket())
            emit(*placed);
        return out;
    }
}
