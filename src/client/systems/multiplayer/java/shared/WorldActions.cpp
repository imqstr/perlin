#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/java/VersionActions.hpp"
#include "client/systems/multiplayer/java/shared/JavaSessionInternal.hpp"
#include "network/java/JavaChunks.hpp"
#include "network/java/1.12.2/Java1122Registry.hpp"
#include "network/java/JavaPlayState.hpp"
#include "network/java/JavaLegacyBlocks.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "network/java/JavaLegacyText.hpp"
#include "network/java/1.12.2/Java1122SessionWire.hpp"
#include "client/systems/multiplayer/java/shared/JavaSkins.hpp"
#include "util/Log.hpp"
#include "util/ThreadPool.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <chrono>
#include <deque>
#include <exception>
#include <future>

namespace perlin {
    java::WorldActions::WorldActions(GameSession& owner) : game(owner) {}

    using java_session_detail::SaneColumn;

    namespace {
        void ParallelJavaSections(size_t count, const std::function<void(size_t)>& body) {
            // Small packets are cheaper on the packet coordinator. The budget reserves cores for mesh workers.
            if (count < 4 || DefaultRenderWorkers().decode == 0) {
                for (size_t i = 0; i < count; ++i)
                    body(i);
                return;
            }
            static ThreadPool pool(DefaultRenderWorkers().decode, false, "java-decode", true, 16);
            pool.ParallelFor(count, body);
        }
    }

    uint16_t java::WorldActions::ResolveBlock(uint16_t value) {
        auto& play = game.javaPlay;

        if (value == 0)
            return 0;
        if (value >= play.blocks.size())
            return ResolveBlock(16);
        if (play.blocksKnown[value])
            return play.blocks[value];
        const auto& registry = game.Palette().Registry();
        const auto& rules = game.javaSession->Rules();
        const auto name = rules.blockName(value);
        if (name.ends_with("_shulker_box")) {
            play.blocksKnown[value] = true;
            return play.blocks[value] = game.Palette().ShulkerBox(name, value & 7);
        }
        uint16_t local = registry.FindMatching(name, rules.blockProperties(value));
        // 1.12.2 names that Bedrock spells differently (these fell back to stone).
        if (!local && name == "minecraft:end_stone_bricks")
            local = registry.FindState("minecraft:end_bricks");
        if (!local && name == "minecraft:light_gray_glazed_terracotta")
            local = registry.FindMatching("minecraft:silver_glazed_terracotta", rules.blockProperties(value));
        if (!local && (value >> 4) == 30)
            local = registry.FindState("minecraft:cobweb");
        if (!local && (value >> 4) == 165)
            local = registry.FindState("minecraft:slime_block");
        if (!local && name == "minecraft:grass_block")
            local = registry.FindState("minecraft:grass");
        if (!local && name == "minecraft:short_grass")
            local = registry.FindState("minecraft:tallgrass");
        if (!local && name != "minecraft:air")
            local = registry.FindState("minecraft:stone");
        play.blocks[value] = local;
        play.blocksKnown[value] = true;
        return local;
    }

    template <class Get> uint16_t java::WorldActions::AppearanceOf(uint16_t raw, const Get& at) {
        auto& cache = game.javaPlay.appearanceCache;
        const auto joins = game.javaSession->Protocol() == java::Version::Release1122
                               ? physics::java189::Connects1122
                               : physics::java189::Connects;
        const auto key = java::LegacyAppearanceKey(raw, at, joins);
        if (const auto found = cache.find(key); found != cache.end())
            return found->second;
        const auto appearance = java::LegacyAppearance(key);
        const auto id = game.Palette().Registry().FindMatching(appearance.first, appearance.second);
        const uint16_t mapped = id ? id : ResolveBlock(raw);
        if (cache.size() < 16384)
            cache.emplace(key, mapped);
        return mapped;
    }

    void java::WorldActions::RefreshAppearance(int x, int y, int z, JavaBlockSnapshotReader& reader) {
        const auto raw = reader.Get(x, y, z);
        if (!raw || !java::ContextualBlock(*raw))
            return;
        const auto mapped = AppearanceOf(*raw, [&](int dx, int dy, int dz) {
            return reader.Get(x + dx, y + dy, z + dz).value_or(0);
        });
        game.NetLevel().SetJavaAppearance(x, y, z, mapped);
    }

    void java::WorldActions::RefreshColumnBorder(int cx, int cz) {
        JavaBlockSnapshotReader reader(game.NetLevel());
        // Also refresh already-loaded columns when an adjacent column arrives or unloads.
        for (const auto& side : std::array<std::array<int, 4>, 4>{
                 {{-1, 0, 15, -1}, {1, 0, 0, -1}, {0, -1, -1, 15}, {0, 1, -1, 0}}}) {
            const int nx = cx + side[0], nz = cz + side[1];
            auto states = game.NetLevel().JavaStatesSnapshot(nx, nz);
            if (!states)
                continue;
            for (int sy = 0; sy < 16; ++sy)
                if (const auto& section = states->sections[sy]) {
                    for (int ly = 0; ly < 16; ++ly)
                        for (int i = 0; i < 16; ++i) {
                            const int lx = side[2] < 0 ? i : side[2], lz = side[3] < 0 ? i : side[3];
                            if (java::ContextualBlock((*section)[(ly * 16 + lz) * 16 + lx]))
                                RefreshAppearance(nx * 16 + lx, sy * 16 + ly, nz * 16 + lz, reader);
                        }
                }
        }
    }

    void java::WorldActions::SetBlock(int x, int y, int z, uint16_t state) {
        const auto& dimension = game.javaPlay.dimension;
        if (y < dimension.Bottom() || y >= dimension.Top())
            return;

        auto previous = game.NetLevel().GetJavaBlock(x, y, z);
        if (previous && (*previous >> 4) != (state >> 4))
            game.BlockEntities().Remove(x, y, z);
        game.NetLevel().SetJavaBlock(x, y, z, ResolveBlock(state), state);

        if (!game.javaSession->Rules().statesNeedNeighbours)
            return;

        JavaBlockSnapshotReader reader(game.NetLevel());
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                RefreshAppearance(x + dx, y, z + dz, reader);
        RefreshAppearance(x, y - 1, z, reader);
        RefreshAppearance(x, y + 1, z, reader);
    }

    bool java::WorldActions::ReadColumn1122(java::Reader& in) {
        auto column = java::v1122::ReadColumn(in, game.javaPlay.skyLight);
        if (!column || !SaneColumn(column->x, column->z))
            return false;
        // Validate NBT before replacing the previous world column.
        struct Tile {
            int x, y, z;
            json::Value nbt;
        };
        std::vector<Tile> tiles;
        for (const auto& bytes : column->blockEntities) {
            java::Reader tag{bytes};
            json::Value nbt;
            if (!java::ReadJavaNbt(tag, nbt) || tag.Remaining() || !nbt.IsObject())
                return false;
            const auto coord = [&](const char* name) -> std::optional<int> {
                const auto* value = nbt.Find(name);
                if (!value || !value->IsNumber() || !std::isfinite(value->NumberOr()) ||
                    value->NumberOr() < INT32_MIN || value->NumberOr() > INT32_MAX ||
                    std::trunc(value->NumberOr()) != value->NumberOr())
                    return std::nullopt;
                return static_cast<int>(value->NumberOr());
            };
            auto x = coord("x"), y = coord("y"), z = coord("z");
            if (!x || !y || !z || *y < 0 || *y >= 256 || *x < column->x * 16 || *x >= column->x * 16 + 16 ||
                *z < column->z * 16 || *z >= column->z * 16 + 16)
                continue;
            tiles.push_back({*x, *y, *z, std::move(nbt)});
        }
        java::Reader empty{};
        if (!ReadColumn(empty, column->x, column->z, column->mask, game.javaPlay.skyLight, column->full,
                        &*column))
            return false;
        if (column->full)
            game.BlockEntities().RemoveChunk(column->x, column->z);
        for (const auto& tile : tiles)
            game.BlockEntities().Set(tile.x, tile.y, tile.z, tile.nbt);
        return true;
    }

    bool java::WorldActions::ReadColumn(java::Reader& in, int x, int z, uint16_t mask, bool sky, bool full,
                                        const java::v1122::Column* modern) {
        auto& level = game.NetLevel();

        if (!SaneColumn(x, z) || (!modern && in.Remaining() < java::ColumnBytes(mask, sky, full)))
            return false;
        if (full)
            game.javaPlay.presence.ChunkReplaced(x, z);
        level.EnsureChunk(x, z, true);
        const auto target = level.CaptureChunkWriteTarget(x, z);
        JavaChunkLight lighting;
        lighting.sky = sky;
        JavaChunkStates states;
        std::vector<Level::JavaColumnSection> prepared;
        prepared.reserve(full ? 16 : std::popcount(mask));
        std::shared_ptr<const std::array<uint8_t, 4096>> biomeColumn;
        std::vector<java::DecodedLegacySection> decoded;
        if (modern) {
            decoded.resize(modern->sections.size());
            for (size_t i = 0; i < decoded.size(); ++i) {
                decoded[i].y = modern->sections[i].y;
                decoded[i].cells = modern->sections[i].states;
                decoded[i].lighting = modern->sections[i].lighting;
            }
            if (full)
                biomeColumn = std::make_shared<const std::array<uint8_t, 4096>>(
                    java::ExpandBiomes(std::span<const uint8_t>(modern->biomes)));
        } else {
            const auto bytes = in.Raw(java::ColumnBytes(mask, sky, full));
            if (!in.ok)
                return false;
            decoded.resize(std::popcount(mask));
            size_t ordinal = 0;
            for (int y = 0; y < 16; ++y)
                if (mask & (1u << y))
                    decoded[ordinal++].y = y;
            ParallelJavaSections(decoded.size(), [&](size_t i) {
                java::DecodeLegacySection(bytes, decoded.size(), i, sky, decoded[i]);
            });
            if (full)
                biomeColumn =
                    std::make_shared<const std::array<uint8_t, 4096>>(java::ExpandBiomes(bytes.last(256)));
        }
        // Resolve IDs on the coordinator: palette insertion and its caches are mutable.
        // Workers subsequently read only this immutable table and their own section.
        std::array<uint16_t, 4096> mappedIds{};
        std::array<bool, 4096> resolved{};
        resolved[0] = true;
        uint16_t fallback = 0;
        bool fallbackResolved = false;
        for (const auto& entry : decoded) {
            uint16_t last = 0;
            for (const auto raw : entry.cells) {
                if (raw == last)
                    continue;
                last = raw;
                if (raw >= resolved.size()) {
                    if (!fallbackResolved) {
                        fallback = ResolveBlock(16);
                        fallbackResolved = true;
                    }
                } else if (!resolved[raw]) {
                    mappedIds[raw] = ResolveBlock(raw);
                    resolved[raw] = true;
                }
            }
        }
        prepared.resize(decoded.size());
        std::vector<std::vector<uint16_t>> contextual(decoded.size());
        ParallelJavaSections(decoded.size(), [&](size_t sectionIndex) {
            auto& data = decoded[sectionIndex];
            prepared[sectionIndex].y = data.y;
            lighting.sections[data.y] = std::make_shared<const std::array<uint8_t, 4096>>(data.lighting);
            if (std::ranges::none_of(data.cells, [](auto raw) {
                    return raw != 0;
                }))
                return;
            states.sections[data.y] = std::make_shared<const JavaChunkStates::Section>(data.cells);
            auto& cells = contextual[sectionIndex];
            for (size_t i = 0; i < data.cells.size(); ++i) {
                const auto raw = data.cells[i];
                data.cells[i] = raw < mappedIds.size() ? mappedIds[raw] : fallback;
                if (java::ContextualBlock(raw))
                    cells.push_back(static_cast<uint16_t>(i));
            }
        });
        if (!full)
            if (const auto previous = level.JavaStatesSnapshot(x, z))
                for (size_t i = 0; i < states.sections.size(); ++i)
                    if (!(mask & (1u << i)))
                        states.sections[i] = previous->sections[i];
        JavaBlockSnapshotReader around(level);
        for (size_t sectionIndex = 0; sectionIndex < decoded.size(); ++sectionIndex) {
            auto& data = decoded[sectionIndex];
            for (const int cell : contextual[sectionIndex]) {
                const int lx = cell & 15, y = data.y * 16 + (cell >> 8), lz = (cell >> 4) & 15;
                data.cells[cell] =
                    AppearanceOf((*states.sections[data.y])[cell], [&](int dx, int dy, int dz) -> uint16_t {
                        const int nx = lx + dx, nz = lz + dz;
                        if (((nx | nz) & ~15) == 0)
                            return states.Get(nx, y + dy, nz);
                        return around.Get(x * 16 + nx, y + dy, z * 16 + nz).value_or(0);
                    });
            }
        }
        ParallelJavaSections(decoded.size(), [&](size_t sectionIndex) {
            const auto& data = decoded[sectionIndex];
            if (states.sections[data.y])
                prepared[sectionIndex].blocks = SectionBlocks::FromCells(data.cells.data());
        });
        const bool ok = true;
        if (ok) {
            if (full) {
                for (int y = 0; y < 16; ++y)
                    if (!(mask & (1u << y)))
                        prepared.push_back({y, {}, {}});
                for (auto& entry : prepared)
                    entry.biomes = biomeColumn;
            }
            if (!level.SetJavaColumn(x, z, prepared, std::move(states), std::move(lighting), mask, full,
                                     target))
                return false;
            JavaBlockSnapshotReader reader(level);
            // Partial sections can change a door or tall plant crossing a section boundary.
            if (!full)
                for (int sy = 0; sy < 16; ++sy)
                    if (mask & (1u << sy)) {
                        const bool below = sy > 0 && !(mask & (1u << (sy - 1)));
                        const bool above = sy < 15 && !(mask & (1u << (sy + 1)));
                        if (!below && !above)
                            continue;
                        for (int lz = 0; lz < 16; ++lz)
                            for (int lx = 0; lx < 16; ++lx) {
                                if (below)
                                    RefreshAppearance(x * 16 + lx, sy * 16 - 1, z * 16 + lz, reader);
                                if (above)
                                    RefreshAppearance(x * 16 + lx, sy * 16 + 16, z * 16 + lz, reader);
                            }
                    }
            RefreshColumnBorder(x, z);
            level.MarkComplete(x, z);
            ++game.Loading().chunksReceived;
        }
        return ok;
    }

    java::BorderBounds java::WorldActions::Border() const {
        return game.javaPlay.border.Bounds(java::WorldBorder::Clock::now());
    }

    std::map<std::string, int32_t> java::WorldActions::Statistics() const {
        return game.javaPlay.statistics;
    }

    std::string java::WorldActions::ServerBrand() const {
        return game.javaPlay.plugins.brand;
    }

    uint64_t java::WorldActions::CameraEntity() const {
        return game.javaPlay.cameraEntity;
    }

    std::pair<std::string, std::string> java::WorldActions::TabDecoration() const {
        auto& uiState = game.ServerUi();

        return {uiState.javaTabHeader, uiState.javaTabFooter};
    }

    std::vector<perlin::session::TabPlayer> java::WorldActions::TabPlayers() const {
        struct Row {
            bool spectator;
            std::string_view team, name;
            const java::TeamUpdate* style;
            perlin::session::TabPlayer* player;
        };
        auto players = game.ServerUi().PlayerList();
        std::vector<Row> rows;
        rows.reserve(players.size());
        for (auto& p : players) {
            const auto* team = game.javaPlay.teams.Find(p.name);
            rows.push_back({p.javaGameMode == 3, team ? team->id : std::string_view{}, p.name, team, &p});
        }
        std::ranges::stable_sort(rows, {}, [](const Row& row) {
            return std::tuple(row.spectator, row.team, row.name);
        });
        std::vector<perlin::session::TabPlayer> sorted;
        sorted.reserve(rows.size());
        for (const auto& row : rows) {
            auto& p = sorted.emplace_back(std::move(*row.player));
            if (!p.javaDisplayName)
                p.javaDisplayName = java::TeamBook::Format(row.style, p.name);
        }
        return sorted;
    }

    void java::WorldActions::SetSleeping(uint64_t eid, bool asleep) {
        auto& player = game.Player();

        if (eid == game.Movement().runtimeId) {
            const auto flag = proto::FlagsMetadataFlags2::Sleeping;
            if (asleep)
                player.ownFlagWords[1] |= flag;
            else
                player.ownFlagWords[1] &= ~static_cast<uint64_t>(flag);
            player.ownFlagWordsKnown[1] = true;
        }
        game.Entities().SetSleeping(eid, asleep, true);
    }

    void java::WorldActions::PredictBreak(int x, int y, int z) {
        PredictPlace(x, y, z, 0);
    }

    void java::WorldActions::PredictPlace(int x, int y, int z, uint16_t state) {
        (this->*game.javaPlay.actions->predictPlace)(x, y, z, state);
    }

    void java::WorldActions::PlaceNow(int x, int y, int z, uint16_t state) {
        SetBlock(x, y, z, state);
    }

    void java::WorldActions::PlaceInSequence(int x, int y, int z, uint16_t state) {
        const uint16_t wireState = state == 0 ? 0 : UINT16_MAX;
        Predict1201(x, y, z, {ResolveBlock(state), state, wireState});
    }

    std::optional<std::string> java::WorldActions::NameTag(const entity::Entity& e, bool pointed,
                                                           bool withinScoreRange, bool ridden) const {
        auto& uiState = game.ServerUi();
        auto& play = game.javaPlay;

        if (e.spectator || e.isItem || e.dying || e.scale <= 0)
            return std::nullopt;
        if (!e.isPlayer) {
            // Render.canRenderName (not living): only always-shown custom names.
            // RenderArmorStand.canRenderName: getAlwaysRenderNameTag, invisible or not.
            // RenderLiving.canRenderName: visible, not ridden, and always shown or pointed at.
            if (e.nameTag.empty())
                return std::nullopt;
            const bool always = e.alwaysShowNameTag.value_or(false);
            static constexpr std::string_view kNotLiving[] = {"minecraft:minecart",
                                                              "minecraft:boat",
                                                              "minecraft:item_frame",
                                                              "minecraft:painting",
                                                              "minecraft:falling_block",
                                                              "minecraft:tnt",
                                                              "minecraft:xp_orb",
                                                              "minecraft:arrow",
                                                              "minecraft:ender_crystal",
                                                              "minecraft:leash_knot",
                                                              "minecraft:snowball",
                                                              "minecraft:egg",
                                                              "minecraft:fireball",
                                                              "minecraft:small_fireball",
                                                              "minecraft:ender_pearl",
                                                              "minecraft:wither_skull",
                                                              "minecraft:potion",
                                                              "minecraft:splash_potion",
                                                              "minecraft:xp_bottle",
                                                              "minecraft:fireworks_rocket",
                                                              "minecraft:eye_of_ender_signal",
                                                              "minecraft:fishing_hook"};
            if (e.type == "minecraft:armor_stand" || std::ranges::contains(kNotLiving, e.type))
                return always ? std::optional<std::string>(java::LegacyDisplayText(e.nameTag)) : std::nullopt;
            if (e.HiddenByMetadata() || ridden || !(always || pointed))
                return std::nullopt;
            return java::LegacyDisplayText(e.nameTag);
        }
        if (e.name.empty())
            return std::nullopt;
        // RendererLivingEntity.canRenderName for another player: a team decides alone;
        // without a team the player must be visible and carry no passenger.
        const auto* team = play.teams.Find(e.name);
        if (team) {
            if (!java::TeamBook::NameVisible(team, play.teams.Find(game.Connection().playerName), false))
                return std::nullopt;
        } else if (ridden || (e.HiddenByMetadata() && game.GameType() != 6))
            return std::nullopt;
        std::string label = java::TeamBook::Format(team, e.name);
        if (withinScoreRange && !play.displayObjectives[2].empty()) {
            auto id = play.scoreIds.find(e.name);
            auto obj = uiState.objectives.find(play.displayObjectives[2]);
            if (id != play.scoreIds.end() && obj != uiState.objectives.end()) {
                auto score = uiState.scoreValues.find({obj->first, id->second});
                if (score != uiState.scoreValues.end())
                    label += "\n§r" + std::to_string(score->second.score) + " " + obj->second.display;
            }
        }
        return java::LegacyDisplayText(label);
    }

    void java::WorldActions::ApplyMetadata(uint64_t eid, const std::vector<java::ActorField>& fields) {
        if (fields.empty())
            return;
        entity::Entity e;
        ApplyMetadata(eid, fields, game.Entities().Find(eid, e) ? &e : nullptr);
    }

    void java::WorldActions::ApplyMetadata(uint64_t eid, const std::vector<java::ActorField>& fields,
                                           const entity::Entity* actor) {
        using Kind = java::ActorFieldKind;
        static constexpr std::pair<java::ActorFlag, uint64_t> actorFlags[] = {
            {java::OnFire, entity::flag::Onfire},       {java::Sneaking, entity::flag::Sneaking},
            {java::Riding, entity::flag::Riding},       {java::Sprinting, entity::flag::Sprinting},
            {java::UsingItem, entity::flag::UsingItem}, {java::Invisible, entity::flag::Invisible},
            {java::Swimming, entity::flag::Swimming},   {java::Gliding, entity::flag::Gliding}};

        auto& player = game.Player();
        auto& entities = game.Entities();
        auto& play = game.javaPlay;
        const auto& rules = game.javaSession->Rules();

        static const entity::Entity unknown;
        const auto& e = actor ? *actor : unknown;
        const bool local = eid == game.Movement().runtimeId;
        uint64_t flags = e.flags;
        if (local) {
            flags = player.ownFlagWords[0];
        }
        uint64_t touched = 0;
        const auto setFlag = [&](uint64_t flag, bool on) {
            flags = on ? flags | flag : flags & ~flag;
            touched |= flag;
        };

        for (const auto& field : fields) {
            const bool on = field.integer != 0;
            switch (field.kind) {
            case Kind::Flags:
                for (const auto& [bit, flag] : actorFlags)
                    if (field.sent & bit)
                        setFlag(flag, (field.integer & bit) != 0);
                if (local)
                    play.sprintState = (field.integer & java::Sprinting) != 0;
                break;
            case Kind::ActiveHand: {
                const bool active = (field.integer & 1) != 0;
                setFlag(entity::flag::UsingItem, active);
                if (!local) {
                    entities.SetProperty(eid, "java_active_hand", (field.integer & 2) ? 1.f : 0.f);
                } else if (std::exchange(player.serverUsingItem, active) && !active) {
                    player.serverStoppedUsingItem = true;
                }
                break;
            }
            case Kind::Air:
                if (local) {
                    player.vitals.air = std::max(0, field.integer);
                }
                break;
            case Kind::Health:
                if (!std::isfinite(field.real))
                    break;
                if (local) {
                    player.vitals.health = std::max(0.f, field.real);
                } else
                    entities.SetHealth(eid, field.real);
                break;
            case Kind::Name:
                if (!e.isPlayer || !field.text.empty())
                    entities.SetNameTag(eid, field.text);
                break;
            case Kind::NameShown:
                entities.SetAlwaysShowNameTag(eid, on);
                break;
            case Kind::SkinParts:
                if (e.isPlayer)
                    entities.SetJavaSkinParts(eid, static_cast<uint8_t>(field.integer));
                break;
            case Kind::Pose:
                if (e.isPlayer) {
                    const auto [width, height] = java::PoseBox(field.integer);
                    entities.SetBoundingBox(eid, width, height);
                }
                break;
            case Kind::Baby:
                setFlag(entity::flag::Baby, on);
                // Baby zombies are as large as the others on the 1.8.9 client.
                if (rules.legacy && rules.legacy->mobBox && !java::metadata::Zombie189({e.type})) {
                    const auto [width, height] = rules.legacy->mobBox(e.type, false);
                    const float size = on ? 0.5f : 1.0f;
                    entities.SetBoundingBox(eid, width * size, height * size);
                }
                break;
            case Kind::ArmorStand: {
                // Marker stands are point-sized, including for label placement and targeting.
                const float size = (field.integer & 0x10) ? 0.f : (field.integer & 1) ? .5f : 1.f;
                entities.SetBoundingBox(eid, .5f * size, 1.975f * size);
                break;
            }
            case Kind::Wool:
                entities.SetVariant(eid, std::nullopt, std::nullopt, field.integer & 15);
                setFlag(entity::flag::Sheared, (field.integer & 16) != 0);
                break;
            case Kind::LargeVariant: {
                const auto [width, height] = rules.legacy->mobBox(e.type, on);
                entities.SetBoundingBox(eid, width, height);
                break;
            }
            case Kind::SlimeSize:
                entities.SetScale(eid, static_cast<float>(std::clamp(field.integer, 1, 127)));
                break;
            case Kind::Item: {
                if (field.item.id < 0)
                    break;
                const auto name = rules.itemName(field.item);
                uint32_t block = 0;
                if (field.item.id <= rules.lastBlockItem)
                    block = static_cast<uint32_t>(game.Palette().RuntimeId(ResolveBlock(
                        static_cast<uint16_t>((field.item.id << 4) | (field.item.damage & 15)))));
                entities.AddItem(eid, eid, e.pos, name, field.item.count, field.item.damage, block, false,
                                 game.javaInventory.DescribeItem(field.item).headTexture);
                break;
            }
            case Kind::FramedItem:
                entities.SetHeld(eid, rules.itemName(field.item), field.item.damage,
                                 game.javaInventory.DescribeItem(field.item).headTexture);
                break;
            case Kind::FrameRotation:
                entities.SetProperty(eid, "item_frame_rotation", static_cast<float>(field.integer & 7));
                break;
            case Kind::RocketTarget: {
                if (field.integer > 0 && uint64_t(field.integer) == game.Movement().runtimeId)
                    play.attachedRockets.insert(eid);
                else
                    play.attachedRockets.erase(eid);
                break;
            }
            case Kind::BoatType:
                entities.SetVariant(eid, field.integer, std::nullopt, std::nullopt);
                break;
            case Kind::LeftPaddle:
                entities.SetProperty(eid, "java_left_paddle", on ? 1.f : 0.f);
                break;
            case Kind::RightPaddle:
                entities.SetProperty(eid, "java_right_paddle", on ? 1.f : 0.f);
                break;
            case Kind::NoGravity:
                entities.SetProperty(eid, "java_no_gravity", on ? 1.f : 0.f);
                break;
            case Kind::CommandText:
            case Kind::CommandOutput: {
                auto& [command, output] = play.commandMinecarts[eid];
                (field.kind == Kind::CommandText ? command : output) = field.text;
                break;
            }
            }
        }
        if (!touched)
            return;
        if (local) {
            player.ownFlagWords[0] = (player.ownFlagWords[0] & ~touched) | (flags & touched);
            player.ownFlagWordsKnown[0] = true;
        } else
            entities.SetFlags(eid, flags);
    }

    using java_session_detail::SkinCacheKey;

    void java::WorldActions::PublishSkin(const std::string& uuid,
                                         const std::shared_ptr<const entity::SkinData>& data) {
        if (!data)
            return;
        for (auto& p : game.ServerUi().tabPlayers)
            if (p.uuid == uuid)
                p.skin = data;
        game.Entities().SetSkin(uuid, data);
        if (uuid == game.Connection().playerUuid && !game.javaPlay.localAppearance &&
            !data->skinRgba.empty()) {
            LoadedSkin loaded;
            loaded.skinWidth = data->skinWidth;
            loaded.skinHeight = data->skinHeight;
            loaded.skinRgba = data->skinRgba;
            loaded.capeWidth = data->capeWidth;
            loaded.capeHeight = data->capeHeight;
            loaded.capeRgba = data->capeRgba;
            loaded.slimArms = data->slim;
            loaded.skinId = data->skinId;
            loaded.capeId = data->capeRgba.empty() ? "" : std::to_string(data->serial);
            game.Connection().skin = std::move(loaded);
        }
    }

    void java::WorldActions::QueueSkin(const std::string& uuid, const java::Textures& textures) {
        auto& play = game.javaPlay;

        if (uuid.empty())
            return;
        if (auto old = play.skinRequests.find(uuid);
            old != play.skinRequests.end() && old->second == textures) {
            if (auto cached = play.skinCache.find(SkinCacheKey(textures)); cached != play.skinCache.end())
                PublishSkin(uuid, cached->second);
            return;
        }
        if (play.skinRequests.size() >= 4096 && !play.skinRequests.contains(uuid))
            return;
        play.skinRequests[uuid] = textures;
        if (auto cached = play.skinCache.find(SkinCacheKey(textures)); cached != play.skinCache.end()) {
            PublishSkin(uuid, cached->second);
            return;
        }
        const auto active = std::ranges::find(play.skinJobs, textures, &PlayState::SkinJob::textures);
        if (active != play.skinJobs.end() && active->preview) {
            PublishSkin(uuid, active->preview);
            return;
        }
        auto fallback = std::make_shared<entity::SkinData>();
        fallback->slim = java::DefaultSlim(uuid);
        fallback->skinId = fallback->slim ? "java:alex" : "java:steve";
        PublishSkin(uuid, fallback);
        if (textures.Empty()) {
            if (play.skinCache.size() < 256)
                play.skinCache.emplace(SkinCacheKey(textures), fallback);
            return;
        }
        std::erase_if(play.skinQueue, [&](const auto& req) {
            return req.uuid == uuid;
        });
        if (active == play.skinJobs.end() && play.skinQueue.size() < 512) {
            if (uuid == game.Connection().playerUuid)
                play.skinQueue.push_front({uuid, textures});
            else
                play.skinQueue.push_back({uuid, textures});
        }
    }

    void java::WorldActions::PumpSkins() {
        auto& play = game.javaPlay;

        const auto publish = [&](const Textures& textures,
                                 const std::shared_ptr<const entity::SkinData>& data) {
            bool used = false;
            for (const auto& [uuid, requested] : play.skinRequests) {
                // Pending jobs can outlive a reconnect or a changed profile.
                if (requested == textures) {
                    PublishSkin(uuid, data);
                    used = true;
                }
            }
            if (used) {
                const auto key = SkinCacheKey(textures);
                if (play.skinCache.size() >= 256 && !play.skinCache.contains(key))
                    play.skinCache.erase(play.skinCache.begin());
                play.skinCache[key] = data;
            }
        };

        using namespace std::chrono_literals;
        for (auto it = play.skinJobs.begin(); it != play.skinJobs.end();) {
            if (it->result.wait_for(0s) != std::future_status::ready) {
                if (it->skinReady.valid() && it->skinReady.wait_for(0s) == std::future_status::ready) {
                    // A worker that throws before publishing breaks its preview promise.
                    // The result future owns and reports the original error.
                    try {
                        it->preview = it->skinReady.get();
                    } catch (const std::future_error&) {}
                    if (it->preview)
                        publish(it->textures, it->preview);
                }
                ++it;
                continue;
            }
            try {
                if (auto result = it->result.get(); result && result != it->preview)
                    publish(it->textures, result);
            } catch (const std::exception& e) {
                Log("java", "could not load a player appearance: {}", e.what());
            }
            it = play.skinJobs.erase(it);
        }
        while (play.skinJobs.size() < 8 && !play.skinQueue.empty()) {
            auto request = std::move(play.skinQueue.front());
            play.skinQueue.pop_front();
            const auto current = play.skinRequests.find(request.uuid);
            if (current == play.skinRequests.end() || current->second != request.textures)
                continue;
            if (auto cached = play.skinCache.find(SkinCacheKey(request.textures));
                cached != play.skinCache.end()) {
                PublishSkin(request.uuid, cached->second);
                continue;
            }
            auto job = std::ranges::find(play.skinJobs, request.textures, &PlayState::SkinJob::textures);
            if (job != play.skinJobs.end()) {
                if (job->preview)
                    PublishSkin(request.uuid, job->preview);
                continue;
            }
            std::promise<std::shared_ptr<const entity::SkinData>> skinReady;
            auto preview = skinReady.get_future();
            auto result = std::async(std::launch::async,
                                     [textures = request.textures, ready = std::move(skinReady)]() mutable {
                                         return java::DownloadTextures(textures, std::move(ready));
                                     });
            play.skinJobs.push_back({std::move(request.textures), std::move(preview), {}, std::move(result)});
        }
    }

    bool java::WorldActions::PredictBlockState(int x, int y, int z, uint16_t wireState) {
        if (java::v763::BlockName(wireState).empty())
            return false;

        const auto [local, raw] = ResolveBlock1201(wireState);
        return Predict1201(x, y, z, {local, raw, wireState});
    }

    bool java::WorldActions::Predict1201(int x, int y, int z, java::v763::VerifiedBlock block) {
        const auto states = game.NetLevel().JavaStatesSnapshot(x >> 4, z >> 4);
        const auto dimension = Dimension1201();
        const int section = (y >> 4) - dimension.bottom;
        if (!states || !game.javaPlay.sequence || section < 0 || section >= dimension.sections)
            return false;

        const java::v763::VerifiedBlock original{game.NetLevel().GetBlock(x, y, z), states->Get(x, y, z),
                                                 states->WireState(x, y, z)};
        game.javaPlay.predictions.Predict({x, y, z}, game.javaPlay.sequence, original,
                                          game.javaPlay.position);
        game.NetLevel().SetJavaBlock(x, y, z, block.local, block.raw, block.wireState);
        return true;
    }

    bool java::WorldActions::Allied(const std::string& member) const {
        const auto* own = game.javaPlay.teams.Find(game.Connection().playerName);
        return own && game.javaPlay.teams.Find(member) == own;
    }
}
