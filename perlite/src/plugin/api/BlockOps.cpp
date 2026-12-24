#include "plugin/api/Ops.hpp"

#include "plugin/ActorApiPolicy.hpp"
#include "plugin/WorldApiPolicy.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/level/Dimensions.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace perlin::server::api {
    using abi::Op;

    namespace {
        // The default block of a name; nothing when there is no such block.
        std::optional<uint16_t> PlainBlock(const std::string& named) {
            const std::string name = FullName(named);
            if (name == "minecraft:air")
                return BlockRegistry::kAir;
            const auto& catalog = BlockCatalog::Instance();
            return catalog.Knows(name) ? std::optional(catalog.DefaultBlock(name)) : std::nullopt;
        }

        using States = std::vector<std::pair<std::string, std::string>>;

        // The block with exactly these states; its default without any.
        std::optional<uint16_t> BlockWith(const std::string& name, const States& texts) {
            if (texts.empty())
                return PlainBlock(name);
            StateList states;
            for (const auto& [key, value] : texts)
                states.emplace_back(key, ParseState(value));
            std::ranges::sort(states, {}, &StateList::value_type::first);
            const int32_t hash = BlockNetworkHash(FullName(name), states);
            const auto& catalog = BlockCatalog::Instance();
            return catalog.KnownHash(hash) ? std::optional(catalog.RegistryId(hash)) : std::nullopt;
        }

        // Numbers blocks in the order in which they are met.
        class Palette {
        public:
            uint16_t Index(uint16_t block) {
                const auto [it, fresh] = indices.try_emplace(block, static_cast<uint16_t>(blocks.size()));
                if (fresh)
                    blocks.push_back(InfoOf(block));
                return it->second;
            }
            std::vector<abi::BlockInfo> blocks;

        private:
            std::map<uint16_t, uint16_t> indices;
        };

        // The dimension's chunks when the whole region is valid and loaded.
        Result<const ChunkManager*> LoadedRegion(const Dimensions& dimensions,
                                                 const abi::ServerRegionSpec& r) {
            const int dimension = static_cast<int>(r.dimension);
            const auto range = RangeOf(dimension);
            if (!dimensions.Valid(dimension) ||
                !worldapi::Region(r.x, r.y, r.z, r.width, r.height, r.depth, range.minY, range.MaxY()))
                return Fail(Status::BadArguments);
            const ChunkManager* world = dimensions.Loaded(dimension);
            for (int x = r.x >> 4; x <= (r.x + int(r.width) - 1) >> 4; ++x)
                for (int z = r.z >> 4; z <= (r.z + int(r.depth) - 1) >> 4; ++z)
                    if (!world || !world->Column(x, z))
                        return Fail(Status::Unavailable);
            return world;
        }
    }

    void AddBlockOps(Ops& ops, Dimensions& dimensions, LevelBlocks& blocks) {
        ops.Handle<Op::SetBlock>([&](PluginCall&, const abi::BlockWrite& b) -> Result<void> {
            const auto block = PlainBlock(b.block);
            if (b.y < kMinY || b.y >= kMinY + kHeight || !block)
                return Fail(Status::BadArguments);
            const BlockPos at{kOverworld, b.x, b.y, b.z};
            if (!blocks.Read(at))
                return Fail(Status::Unavailable);
            blocks.Write(at, *block);
            return {};
        });
        ops.Handle<Op::BlockName>([&](PluginCall&, const abi::BlockCoord& at) -> Result<abi::TextMessage> {
            const auto block = blocks.Read({kOverworld, at.x, at.y, at.z});
            if (!block)
                return Fail(Status::Unavailable);
            return abi::TextMessage{BlockRegistry::Instance().Name(*block)};
        });
        ops.Handle<Op::BlockState>(
            [&](PluginCall&, const abi::BlockStateRequest& r) -> Result<abi::BlockInfo> {
                const int dimension = static_cast<int>(r.dimension);
                if (!dimensions.Valid(dimension))
                    return Fail(Status::BadArguments);
                const auto block = blocks.Read({dimension, r.x, r.y, r.z});
                return block ? InfoOf(*block) : abi::BlockInfo{};
            });
        ops.Handle<Op::BlockStateSet>([&](PluginCall&, const abi::BlockStateSetRequest& r) -> Result<void> {
            const BlockPos at{static_cast<int>(r.dimension), r.x, r.y, r.z};
            const auto range = RangeOf(at.dimension);
            const auto block = BlockWith(r.name, r.states);
            if (!dimensions.Valid(at.dimension) || r.y < range.minY || r.y > range.MaxY() || !block)
                return Fail(Status::BadArguments);
            if (!blocks.Read(at))
                return Fail(Status::Unavailable);
            blocks.Write(at, *block);
            return {};
        });
        ops.Handle<Op::Fill>([&](PluginCall&, const abi::FillRequest& r) -> Result<uint32_t> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)))
                return Fail(Status::BadArguments);
            const int dim = static_cast<int>(r.dimension);
            const DimensionRange range = RangeOf(dim);
            const int x0 = std::min(r.x0, r.x1), x1 = std::max(r.x0, r.x1);
            const int y0 = std::max(std::min(r.y0, r.y1), range.minY),
                      y1 = std::min(std::max(r.y0, r.y1), range.MaxY());
            const int z0 = std::min(r.z0, r.z1), z1 = std::max(r.z0, r.z1);
            if (!worldapi::Cell(x0, y0, z0, range.minY, range.MaxY()) ||
                !worldapi::Cell(x1, y1, z1, range.minY, range.MaxY()))
                return Fail(Status::BadArguments);
            const int64_t volume = (int64_t{x1} - x0 + 1) * (int64_t{y1} - y0 + 1) * (int64_t{z1} - z0 + 1);
            if (volume <= 0 || volume > (1 << 20))
                return Fail(Status::BadArguments);
            const auto block = PlainBlock(r.block);
            if (!block)
                return Fail(Status::BadArguments);
            uint32_t changed = 0;
            for (int x = x0; x <= x1; x++)
                for (int z = z0; z <= z1; z++)
                    for (int y = y0; y <= y1; y++) {
                        const BlockPos at{dim, x, y, z};
                        const auto there = blocks.Read(at);
                        if (!there)
                            break;
                        if (*there == *block)
                            continue;
                        blocks.Write(at, *block);
                        changed++;
                    }
            return changed;
        });
        ops.Handle<Op::ServerBlocksApply>(
            [&](PluginCall&, const abi::ServerBlocksApplyRequest& r) -> Result<uint32_t> {
                const int dimension = static_cast<int>(r.dimension);
                const auto range = RangeOf(dimension);
                if (!dimensions.Valid(dimension) || r.edits.size() > 1024)
                    return Fail(Status::BadArguments);
                // All edits are checked before the first is made.
                std::map<BlockPos, uint16_t> edits;
                for (const auto& e : r.edits) {
                    std::set<std::string> keys;
                    for (const auto& [key, value] : e.states)
                        if (key.empty() || key.size() > 128 || value.size() > 128 || !actorapi::Name(key) ||
                            !actorapi::Name(value) || !keys.insert(key).second)
                            return Fail(Status::BadArguments);
                    if (!worldapi::Cell(e.x, e.y, e.z, range.minY, range.MaxY()) || e.name.empty() ||
                        e.name.size() > 160 || !actorapi::Name(e.name) || e.states.size() > 64)
                        return Fail(Status::BadArguments);
                    const BlockPos at{dimension, e.x, e.y, e.z};
                    const auto there = blocks.Read(at);
                    if (!there)
                        return Fail(Status::Unavailable);
                    if (e.compare && uint32_t(BlockRegistry::Instance().Hash(*there)) != e.expectedHash)
                        return Fail(Status::Failed);
                    const auto block = BlockWith(e.name, e.states);
                    if (!block || !edits.emplace(at, *block).second)
                        return Fail(Status::BadArguments);
                }
                uint32_t changed = 0;
                for (const auto& [at, block] : edits)
                    if (blocks.Read(at) != block) {
                        blocks.Write(at, block);
                        ++changed;
                    }
                return changed;
            });
        ops.Handle<Op::ServerRegionRead>(
            [&](PluginCall&, const abi::ServerRegionSpec& r) -> Result<abi::ServerRegionSnapshot> {
                const auto world = LoadedRegion(dimensions, r);
                if (!world)
                    return Fail(world.error());
                abi::ServerRegionSnapshot out;
                out.region = r;
                out.indices.reserve(size_t(r.width) * r.height * r.depth);
                Palette palette;
                for (uint32_t y = 0; y < r.height; ++y)
                    for (uint32_t z = 0; z < r.depth; ++z)
                        for (uint32_t x = 0; x < r.width; ++x)
                            out.indices.push_back(
                                palette.Index((*world)->GetBlock(r.x + int(x), r.y + int(y), r.z + int(z))));
                out.palette = std::move(palette.blocks);
                return out;
            });
        ops.Handle<Op::ServerRegionSnapshotFull>(
            [&](PluginCall&, const abi::ServerRegionSpec& r) -> Result<abi::WorldVolumeSnapshot> {
                const auto world = LoadedRegion(dimensions, r);
                if (!world)
                    return Fail(world.error());
                abi::WorldVolumeSnapshot out;
                out.region = r;
                Palette palette;
                for (uint32_t y = 0; y < r.height; ++y)
                    for (uint32_t z = 0; z < r.depth; ++z)
                        for (uint32_t x = 0; x < r.width; ++x) {
                            const int wx = r.x + int(x), wy = r.y + int(y), wz = r.z + int(z);
                            const ChunkColumn& column = *(*world)->Column(wx >> 4, wz >> 4);
                            out.primary.push_back(palette.Index(column.Get(wx & 15, wy, wz & 15)));
                            out.secondary.push_back(palette.Index(column.GetLiquid(wx & 15, wy, wz & 15)));
                            out.biomes.push_back(column.BlockNetBiome(wx & 15, wy, wz & 15));
                        }
                out.palette = std::move(palette.blocks);
                return out;
            });
        ops.Handle<Op::HighestBlock>([&](PluginCall&, const abi::HighestBlockRequest& r) -> Result<int32_t> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)))
                return Fail(Status::BadArguments);
            const int dim = static_cast<int>(r.dimension);
            ChunkManager& w = dimensions.World(dim);
            if (!w.Peek({r.x >> 4, r.z >> 4}))
                return Fail(Status::Unavailable);
            const DimensionRange range = RangeOf(dim);
            for (int y = range.MaxY(); y >= range.minY; y--)
                if (w.GetBlock(r.x, y, r.z) != BlockRegistry::kAir)
                    return y;
            return Fail(Status::NotFound);
        });
    }
}
