#include "server/commands/builtin/BuiltinSupport.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "server/level/Dimensions.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

namespace perlin::server {
    void RegisterBlockCommands(CommandRegistry& commands, Dimensions& dimensions, LevelBlocks& blocks) {
        const auto loaded = [&](int dim, int x, int z) {
            return dimensions.World(dim).Peek({x >> 4, z >> 4}) != nullptr;
        };
        const auto registryOf = [](const ArgValue& v) -> uint16_t {
            if (v.block >= 0)
                return static_cast<uint16_t>(v.block);
            const CatalogItem* item = BlockCatalog::Instance().ItemById(static_cast<int16_t>(v.index));
            return item ? BlockCatalog::Instance().RegistryId(item->blockHash) : BlockRegistry::kAir;
        };
        commands.Add({"setblock"}, "Change a block", true,
                     {"<position:blockpos> <block:block> [mode:enum(destroy|keep|replace)]"},
                     [&, loaded, registryOf](CommandCtx& c) {
                         const int x = static_cast<int>(c["position"].pos[0]),
                                   y = static_cast<int>(c["position"].pos[1]),
                                   z = static_cast<int>(c["position"].pos[2]);
                         const int dim = CommandDimension(c.source);
                         const DimensionRange range = RangeOf(dim);
                         if (y < range.minY || y > range.MaxY()) {
                             c.Fail("That position is outside the world");
                             return;
                         }
                         if (!loaded(dim, x, z)) {
                             c.Fail("That position is not loaded");
                             return;
                         }
                         const uint16_t block = registryOf(c["block"]);
                         const std::string mode = c.Has("mode") ? c["mode"].text : "replace";
                         if (mode == "keep" &&
                             dimensions.World(dim).GetBlock(x, y, z) != BlockRegistry::kAir) {
                             c.Fail("Could not set the block");
                             return;
                         }
                         blocks.Write({dim, x, y, z}, block);
                         c.Say("Changed the block at " + BlockPosText(x, y, z));
                     });
        // Copies the blocks of one region to another; masked skips air, move clears the source.
        commands.Add(
            {"clone"}, "Copy blocks from one region to another", true,
            {"<begin:blockpos> <end:blockpos> <destination:blockpos> [mask:enum(replace|masked)] "
             "[clone:enum(normal|force|move)]",
             "<begin:blockpos> <end:blockpos> <destination:blockpos> filtered <clone:enum(normal|force|move)> "
             "<tile:block>"},
            [&, loaded, registryOf](CommandCtx& c) {
                int lo[3], hi[3], to[3];
                for (int k = 0; k < 3; k++) {
                    const size_t i = static_cast<size_t>(k);
                    const int a = static_cast<int>(c["begin"].pos[i]), b = static_cast<int>(c["end"].pos[i]);
                    lo[k] = std::min(a, b);
                    hi[k] = std::max(a, b);
                    to[k] = static_cast<int>(c["destination"].pos[i]);
                }
                const int64_t volume =
                    static_cast<int64_t>(hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1);
                if (volume > 32768) {
                    c.Fail("Too many blocks in the specified area (maximum 32768, specified " +
                           std::to_string(volume) + ")");
                    return;
                }
                const std::string mask = c.overload == 1 ? "filtered"
                                         : c.Has("mask") ? c["mask"].text
                                                         : "replace";
                const std::string how = c.Has("clone") ? c["clone"].text : "normal";
                const bool overlap = to[0] <= hi[0] && to[0] + (hi[0] - lo[0]) >= lo[0] && to[1] <= hi[1] &&
                                     to[1] + (hi[1] - lo[1]) >= lo[1] && to[2] <= hi[2] &&
                                     to[2] + (hi[2] - lo[2]) >= lo[2];
                if (overlap && how != "force") {
                    c.Fail("Source and destination can not overlap");
                    return;
                }
                const int dim = CommandDimension(c.source);
                const DimensionRange range = RangeOf(dim);
                if (lo[1] < range.minY || hi[1] > range.MaxY() || to[1] < range.minY ||
                    to[1] + (hi[1] - lo[1]) > range.MaxY()) {
                    c.Fail("That position is outside the world");
                    return;
                }
                for (int pass = 0; pass < 2; pass++) {
                    const int ox = pass ? to[0] : lo[0], oz = pass ? to[2] : lo[2];
                    for (int x = ox >> 4; x <= (ox + hi[0] - lo[0]) >> 4; x++)
                        for (int z = oz >> 4; z <= (oz + hi[2] - lo[2]) >> 4; z++)
                            if (!loaded(dim, x * 16, z * 16)) {
                                c.Fail("That position is not loaded");
                                return;
                            }
                }
                const uint16_t tile = mask == "filtered" ? registryOf(c["tile"]) : 0;
                struct Copy {
                    int dx, dy, dz;
                    uint16_t block;
                };
                std::vector<Copy> copies;
                for (int x = lo[0]; x <= hi[0]; x++)
                    for (int y = lo[1]; y <= hi[1]; y++)
                        for (int z = lo[2]; z <= hi[2]; z++) {
                            const uint16_t b = dimensions.World(dim).GetBlock(x, y, z);
                            if (mask == "masked" && b == BlockRegistry::kAir)
                                continue;
                            if (mask == "filtered" && b != tile)
                                continue;
                            copies.push_back({x - lo[0], y - lo[1], z - lo[2], b});
                        }
                if (how == "move")
                    for (const Copy& k : copies)
                        blocks.Write({dim, lo[0] + k.dx, lo[1] + k.dy, lo[2] + k.dz}, BlockRegistry::kAir);
                int changed = 0;
                for (const Copy& k : copies) {
                    const int x = to[0] + k.dx, y = to[1] + k.dy, z = to[2] + k.dz;
                    if (dimensions.World(dim).GetBlock(x, y, z) == k.block)
                        continue;
                    blocks.Write({dim, x, y, z}, k.block);
                    changed++;
                }
                if (changed == 0)
                    c.Fail("No blocks cloned");
                else
                    c.Say(std::to_string(changed) + " blocks cloned");
            });

        // Compares two regions block by block.
        commands.Add({"testforblocks"}, "Tests whether the blocks in two regions match", true,
                     {"<begin:blockpos> <end:blockpos> <destination:blockpos> [mode:enum(all|masked)]"},
                     [&](CommandCtx& c) {
                         int lo[3], hi[3], to[3];
                         for (int k = 0; k < 3; k++) {
                             const size_t i = static_cast<size_t>(k);
                             const int a = static_cast<int>(c["begin"].pos[i]),
                                       b = static_cast<int>(c["end"].pos[i]);
                             lo[k] = std::min(a, b);
                             hi[k] = std::max(a, b);
                             to[k] = static_cast<int>(c["destination"].pos[i]);
                         }
                         const int64_t volume = static_cast<int64_t>(hi[0] - lo[0] + 1) *
                                                (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1);
                         if (volume > 524288) {
                             c.Fail("Too many blocks in the specified area (maximum 524288, specified " +
                                    std::to_string(volume) + ")");
                             return;
                         }
                         const bool masked = c.Has("mode") && c["mode"].text == "masked";
                         const int dim = CommandDimension(c.source);
                         int64_t compared = 0;
                         for (int x = lo[0]; x <= hi[0]; x++)
                             for (int y = lo[1]; y <= hi[1]; y++)
                                 for (int z = lo[2]; z <= hi[2]; z++) {
                                     const uint16_t a = dimensions.World(dim).GetBlock(x, y, z);
                                     if (masked && a == BlockRegistry::kAir)
                                         continue;
                                     const uint16_t b = dimensions.World(dim).GetBlock(
                                         to[0] + x - lo[0], to[1] + y - lo[1], to[2] + z - lo[2]);
                                     if (a != b) {
                                         c.Fail("Source and destination are not the same");
                                         return;
                                     }
                                     compared++;
                                 }
                         c.Say(std::to_string(compared) + " blocks compared");
                     });

        commands.Add(
            {"fill"}, "Fill a region with a block", true,
            {"<from:blockpos> <to:blockpos> <block:block> [mode:enum(destroy|hollow|keep|outline|replace)]",
             "<from:blockpos> <to:blockpos> <block:block> replace <filter:block>"},
            [&, loaded, registryOf](CommandCtx& c) {
                int lo[3], hi[3];
                for (int k = 0; k < 3; k++) {
                    const int a = static_cast<int>(c["from"].pos[static_cast<size_t>(k)]),
                              b = static_cast<int>(c["to"].pos[static_cast<size_t>(k)]);
                    lo[k] = std::min(a, b);
                    hi[k] = std::max(a, b);
                }
                const int64_t volume =
                    static_cast<int64_t>(hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1);
                if (volume > 32768) {
                    c.Fail("Too many blocks in the specified area (maximum 32768, specified " +
                           std::to_string(volume) + ")");
                    return;
                }
                const int dim = CommandDimension(c.source);
                const DimensionRange range = RangeOf(dim);
                if (lo[1] < range.minY || hi[1] > range.MaxY()) {
                    c.Fail("That position is outside the world");
                    return;
                }
                for (int x = lo[0] >> 4; x <= hi[0] >> 4; x++)
                    for (int z = lo[2] >> 4; z <= hi[2] >> 4; z++)
                        if (!loaded(dim, x * 16, z * 16)) {
                            c.Fail("That position is not loaded");
                            return;
                        }
                const uint16_t block = registryOf(c["block"]);
                const std::string mode =
                    c.overload == 1 ? "replace" : (c.Has("mode") ? c["mode"].text : "replace");
                const bool filtered = c.overload == 1;
                const uint16_t filter = filtered ? registryOf(c["filter"]) : 0;
                int changed = 0;
                for (int x = lo[0]; x <= hi[0]; x++)
                    for (int y = lo[1]; y <= hi[1]; y++)
                        for (int z = lo[2]; z <= hi[2]; z++) {
                            const bool edge = x == lo[0] || x == hi[0] || y == lo[1] || y == hi[1] ||
                                              z == lo[2] || z == hi[2];
                            const uint16_t current = dimensions.World(dim).GetBlock(x, y, z);
                            uint16_t put = block;
                            if (mode == "keep" && current != BlockRegistry::kAir)
                                continue;
                            if (mode == "outline" && !edge)
                                continue;
                            if (mode == "hollow" && !edge)
                                put = BlockRegistry::kAir;
                            if (filtered && current != filter)
                                continue;
                            if (current == put)
                                continue;
                            blocks.Write({dim, x, y, z}, put);
                            changed++;
                        }
                if (changed == 0)
                    c.Fail("No blocks were filled");
                else
                    c.Say(std::to_string(changed) + " blocks filled");
            });
        commands.Add({"testforblock"}, "Test whether a block is at a position", true,
                     {"<position:blockpos> <block:block>"}, [&](CommandCtx& c) {
                         const int x = static_cast<int>(c["position"].pos[0]),
                                   y = static_cast<int>(c["position"].pos[1]),
                                   z = static_cast<int>(c["position"].pos[2]);
                         const int dim = CommandDimension(c.source);
                         ChunkManager& world = dimensions.World(dim);
                         if (!world.Peek({x >> 4, z >> 4})) {
                             c.Fail("Cannot test for block outside of the world");
                             return;
                         }
                         const std::string here = BlockRegistry::Instance().Name(world.GetBlock(x, y, z));
                         std::string want = c["block"].text;
                         want = want.substr(0, want.find('['));
                         if (!want.contains(':'))
                             want = "minecraft:" + want;
                         if (here == want)
                             c.Say("Successfully found the block at " + BlockPosText(x, y, z) + ".");
                         else
                             c.Fail("The block at " + BlockPosText(x, y, z) + " is " + here +
                                    " (expected: " + want + ").");
                     });
    }
}
