#include "world/level/chunk/Chunk.hpp"

#include "util/Nbt.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/PistonArm.hpp"
#include "world/level/chunk/ChunkCodec.hpp"

#include <algorithm>
#include <mutex>
#include <string_view>

namespace perlin::server {
    namespace {
        bool Inside(int x, int y, int z) {
            return x >= 0 && x < 16 && z >= 0 && z < 16 && y >= kMinY && y < kMinY + kHeight;
        }
        size_t SectionOf(int y) {
            return static_cast<size_t>((y - kMinY) >> 4);
        }
        void SetCell(Cells16& cells, int cell, uint16_t block, uint16_t rest, bool packed) {
            if (cells.Empty()) {
                if (packed)
                    cells.Fill(rest);
                else
                    cells.FillPlain(rest);
            }
            cells.Set(cell, block);
        }
    }

    uint16_t ChunkColumn::Get(int x, int y, int z) const {
        if (!Inside(x, y, z))
            return BlockRegistry::kAir;
        const SectionPtr& s = sections[SectionOf(y)];
        return s ? s->Block(CellIndex(x, y, z)) : BlockRegistry::kAir;
    }

    void ChunkColumn::Set(int x, int y, int z, uint16_t block) {
        if (!Inside(x, y, z))
            return;
        SectionPtr& s = sections[SectionOf(y)];
        if (const ChunkSection& now = s ? *s : kEmpty; now.Uniform() && now.uniform == block)
            return;
        ChunkSection& own = OwnSection(s);
        SetCell(own.blocks, CellIndex(x, y, z), block, own.uniform, packed);
        version++;
    }

    uint16_t ChunkColumn::GetLiquid(int x, int y, int z) const {
        if (!Inside(x, y, z))
            return BlockRegistry::kAir;
        const SectionPtr& s = sections[SectionOf(y)];
        return s ? s->Liquid(CellIndex(x, y, z)) : BlockRegistry::kAir;
    }

    void ChunkColumn::SetLiquid(int x, int y, int z, uint16_t block) {
        if (!Inside(x, y, z))
            return;
        SectionPtr& s = sections[SectionOf(y)];
        if (block == BlockRegistry::kAir && (!s || s->liquid.Empty()))
            return;
        Cells16& liquid = OwnSection(s).liquid;
        SetCell(liquid, CellIndex(x, y, z), block, BlockRegistry::kAir, packed);
        if (block == BlockRegistry::kAir && liquid.AllZero(0, kCells))
            liquid.Reset();
        version++;
    }

    void ChunkColumn::FillSection(int section, uint16_t block) {
        SectionPtr& s = sections[static_cast<size_t>(section)];
        if (!s && block == BlockRegistry::kAir)
            return;
        ChunkSection& own = OwnSection(s);
        own.blocks.Reset();
        own.uniform = block;
    }

    void ChunkColumn::SetSection(int section, const uint16_t* cells) {
        if (std::all_of(cells, cells + kCells, [&](uint16_t id) {
                return id == cells[0];
            })) {
            FillSection(section, cells[0]);
            return;
        }
        Cells16& blocks = OwnSection(sections[static_cast<size_t>(section)]).blocks;
        if (packed)
            blocks.Load(cells);
        else
            blocks.LoadPlain(cells);
    }

    void ChunkColumn::SetSection(int section, SectionBlocks&& blocks) {
        SectionPtr& s = sections[static_cast<size_t>(section)];
        if (!s && blocks.Uniform() && blocks.uniform == BlockRegistry::kAir && blocks.liquid.Empty())
            return;
        static_cast<SectionBlocks&>(OwnSection(s)) = std::move(blocks);
    }

    void ChunkColumn::Pack() {
        for (SectionPtr& section : sections)
            PackSection(section);
        packed = true;
    }

    uint8_t ChunkColumn::BlockNetBiome(int x, int y, int z) const {
        y = std::clamp(y, kMinY, kMinY + kHeight - 1);
        const SectionPtr& s = sections[SectionOf(y)];
        return s ? s->Biome(CellIndex(std::clamp(x, 0, 15), y, std::clamp(z, 0, 15))) : kDefaultBiome;
    }

    // Top down, layer by layer, in the order they are first seen.
    std::vector<uint8_t> ChunkColumn::DecorationBiomes() const {
        std::array<bool, 256> seen{};
        std::vector<uint8_t> result;
        const auto add = [&](uint8_t id) {
            if (!seen[id]) {
                seen[id] = true;
                result.push_back(id);
            }
        };
        if (!hasBlockBiomes) {
            for (const uint8_t id : netBiomes)
                add(id);
            return result;
        }
        for (int section = kSections - 1; section >= 0; --section) {
            const ChunkSection& s = SectionAt(section);
            if (!s.biomes) {
                add(s.uniformBiome);
                continue;
            }
            for (int y = 15; y >= 0; --y)
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        add(s.Biome(CellIndex(x, y, z)));
        }
        return result;
    }

    void ChunkColumn::FillBlockBiomes(int section, uint8_t networkId) {
        SectionPtr& s = sections[static_cast<size_t>(section)];
        if (s || networkId != kDefaultBiome)
            OwnSection(s).FillBiomes(networkId);
        hasBlockBiomes = true;
    }

    void ChunkColumn::SetBlockBiomes(int section, const ChunkSection& like) {
        FillBlockBiomes(section, like.uniformBiome);
        if (like.biomes)
            OwnSection(sections[static_cast<size_t>(section)]).biomes = like.biomes;
    }

    void ChunkColumn::SetBlockBiomes(int section, const uint8_t* networkIds) {
        OwnSection(sections[static_cast<size_t>(section)]).SetBiomes(networkIds);
        hasBlockBiomes = true;
    }

    ChunkColumn ChunkColumn::Clone() const {
        ChunkColumn copy = *this;
        copy.generatedNow = false;
        return copy;
    }

    size_t ChunkColumn::Bytes() const {
        size_t bytes = sizeof(*this) + generated.capacity() * sizeof(GeneratedExtra);
        for (const GeneratedExtra& extra : generated)
            bytes += extra.text.capacity();
        for (const SectionPtr& section : sections)
            if (section)
                bytes += section->Bytes();
        return bytes;
    }

    void ChunkColumn::EncodeNetwork(std::vector<uint8_t>& out, int dimension) const {
        const DimensionRange range = RangeOf(dimension);
        const int first = range.FirstSection(), end = first + range.SectionCount();
        out.reserve(out.size() + static_cast<size_t>(range.SectionCount()) * 2200 + 2048);
        for (int section = first; section < end; section++)
            ChunkCodec::WriteSubChunk(out, (kMinY >> 4) + section, SectionAt(section), [](uint16_t id) {
                return BlockRegistry::Instance().Hash(id);
            });
        for (int section = first; section < end; section++)
            ChunkCodec::WriteBiomes(out, SectionAt(section));
        out.push_back(0);
    }
}

namespace perlin::server {
    namespace {
        bool EndsWith(std::string_view s, std::string_view t) {
            return s.size() >= t.size() && s.substr(s.size() - t.size()) == t;
        }

        // The block actor (the client's block entity) a block carries, as the game names it; empty
        // for blocks that have none. The client draws chests, beds, signs, banners, skulls and the
        // rest through their block actor, so a chunk sends one for each.
        const char* ActorIdOf(std::string_view n) {
            if (n.starts_with("minecraft:"))
                n.remove_prefix(10);
            if (n == "chest" || n == "trapped_chest")
                return "Chest";
            if (n == "ender_chest")
                return "EnderChest";
            if (n == "barrel")
                return "Barrel";
            if (n == "furnace" || n == "lit_furnace")
                return "Furnace";
            if (n == "blast_furnace" || n == "lit_blast_furnace")
                return "BlastFurnace";
            if (n == "smoker" || n == "lit_smoker")
                return "Smoker";
            if (n == "bed")
                return "Bed";
            if (EndsWith(n, "_hanging_sign"))
                return "HangingSign";
            if (n == "standing_sign" || n == "wall_sign" || EndsWith(n, "_standing_sign") ||
                EndsWith(n, "_wall_sign"))
                return "Sign";
            if (n == "standing_banner" || n == "wall_banner")
                return "Banner";
            if (n == "skull" || EndsWith(n, "_skull") || EndsWith(n, "_head"))
                return n == "piston_arm_collision" ? "" : "Skull";
            if (n == "enchanting_table")
                return "EnchantTable";
            if (n == "brewing_stand")
                return "BrewingStand";
            if (n == "flower_pot")
                return "FlowerPot";
            if (n == "mob_spawner")
                return "MobSpawner";
            if (n == "bell")
                return "Bell";
            if (n == "campfire" || n == "soul_campfire")
                return "Campfire";
            if (n == "lectern")
                return "Lectern";
            if (n == "beacon")
                return "Beacon";
            if (n == "end_portal")
                return "EndPortal";
            if (n == "end_gateway")
                return "EndGateway";
            if (n == "hopper")
                return "Hopper";
            if (n == "dispenser")
                return "Dispenser";
            if (n == "dropper")
                return "Dropper";
            if (n == "jukebox")
                return "Jukebox";
            if (n == "noteblock")
                return "Music";
            if (n == "undyed_shulker_box" || EndsWith(n, "_shulker_box"))
                return "ShulkerBox";
            if (n == "cauldron")
                return "Cauldron";
            if (n == "daylight_detector" || n == "daylight_detector_inverted")
                return "DaylightDetector";
            if (n == "powered_comparator" || n == "unpowered_comparator")
                return "Comparator";
            if (n == "conduit")
                return "Conduit";
            if (n == "beehive" || n == "bee_nest")
                return "Beehive";
            if (n == "decorated_pot")
                return "DecoratedPot";
            if (n == "chiseled_bookshelf")
                return "ChiseledBookshelf";
            if (n == "vault")
                return "Vault";
            if (n == "trial_spawner")
                return "TrialSpawner";
            if (n == "crafter")
                return "Crafter";
            if (n == "sculk_sensor" || n == "calibrated_sculk_sensor")
                return n == "sculk_sensor" ? "SculkSensor" : "CalibratedSculkSensor";
            if (n == "sculk_catalyst")
                return "SculkCatalyst";
            if (n == "sculk_shrieker")
                return "SculkShrieker";
            if (n == "brushable_block" || n == "suspicious_sand" || n == "suspicious_gravel")
                return "BrushableBlock";
            if (n == "creaking_heart")
                return "CreakingHeart";
            if (n == "lodestone")
                return "Lodestone";
            if (n == "respawn_anchor")
                return "RespawnAnchor";
            if (n == "frame" || n == "glow_frame")
                return n == "frame" ? "ItemFrame" : "GlowItemFrame";
            if (n == "piston" || n == "sticky_piston")
                return "PistonArm";
            if (n == "moving_block")
                return "MovingBlock";
            return "";
        }

        // Block ids only ever grow, so the answer for an id is kept once known.
        const char* ActorIdCached(uint16_t id, const BlockRegistry& blocks) {
            static std::mutex lock;
            static std::vector<const char*> cache;
            {
                std::lock_guard g(lock);
                if (id < cache.size() && cache[id])
                    return cache[id];
            }
            const char* a = ActorIdOf(blocks.Name(id));
            std::lock_guard g(lock);
            if (cache.size() <= id)
                cache.resize(static_cast<size_t>(id) + 1, nullptr);
            cache[id] = a;
            return a;
        }
    }

    // The chunk's block actors, as the payload's tail carries them: one network NBT compound each.
    void ChunkColumn::AppendBlockActors(std::vector<uint8_t>& out, int chunkX, int chunkZ,
                                        int dimension) const {
        AppendBlockActorsWithLookup(*this, out, chunkX, chunkZ, dimension, [&](int x, int y, int z) {
            return (x >> 4) == chunkX && (z >> 4) == chunkZ ? Get(x & 15, y, z & 15) : uint16_t(0);
        });
    }
    void AppendBlockActorsWithLookup(const ChunkColumn& column, std::vector<uint8_t>& out, int chunkX,
                                     int chunkZ, int dimension,
                                     const std::function<uint16_t(int, int, int)>& lookup) {
        const BlockRegistry& blocks = BlockRegistry::Instance();
        const DimensionRange range = RangeOf(dimension);
        for (int sec = range.FirstSection(); sec < range.FirstSection() + range.SectionCount(); sec++) {
            const ChunkSection& s = column.SectionAt(sec);
            if (!s.MayContain([&](uint16_t block) {
                    return block != BlockRegistry::kAir && *ActorIdCached(block, blocks);
                }))
                continue;
            for (int i = 0; i < kCells; i++) {
                const uint16_t b = s.Block(SwapOrder(i));
                if (b == BlockRegistry::kAir)
                    continue;
                const char* id = ActorIdCached(b, blocks);
                if (!*id)
                    continue;
                const int lx = i >> 8, lz = (i >> 4) & 15, ly = i & 15;
                nbt::Writer w(nbt::Encoding::Network);
                if (std::string_view(id) == "PistonArm") {
                    const auto p = DecodePiston(b);
                    if (!p)
                        continue;
                    const int x = chunkX * 16 + lx, y = kMinY + sec * 16 + ly, z = chunkZ * 16 + lz;
                    WritePistonArm(w, x, y, z, p->sticky,
                                   MatchingPistonHead(*p, lookup(x + p->x, y + p->y, z + p->z)));
                    out.insert(out.end(), w.Bytes().begin(), w.Bytes().end());
                    continue;
                }
                w.BeginRoot();
                w.PutString("id", id);
                w.PutInt("x", chunkX * 16 + lx);
                w.PutInt("y", kMinY + sec * 16 + ly);
                w.PutInt("z", chunkZ * 16 + lz);
                w.PutByte("isMovable", 1);
                const std::string_view sid = id;
                if (sid == "Bed")
                    w.PutByte("color", 14); // red, the colour of the beds structures place
                else if (sid == "Banner")
                    w.PutInt("Base", 15); // white
                else if (sid == "Chest" || sid == "Barrel" || sid == "ShulkerBox")
                    w.PutByte("Findable", 0);
                w.EndCompound();
                out.insert(out.end(), w.Bytes().begin(), w.Bytes().end());
            }
        }
    }
}
