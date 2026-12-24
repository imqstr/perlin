#include "client/systems/renderer/gpu/pack/JavaPack.hpp"
#include "client/systems/renderer/gpu/pack/PackConvert.hpp"
#include "client/systems/javashaders/BlockStates.hpp"
#include "client/systems/javashaders/Biomes.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace perlin::gpu {
    namespace {
        const char* Alias(const std::string& n) {
            static const std::pair<const char*, const char*> table[] = {
                {"flowing_water", "water"},
                {"flowing_lava", "lava"},
                {"tallgrass", "short_grass"},
                {"grass", "grass_block"},
                {"web", "cobweb"},
                {"yellow_flower", "dandelion"},
                {"red_flower", "poppy"},
                {"reeds", "sugar_cane"},
                {"deadbush", "dead_bush"},
                {"waterlily", "lily_pad"},
                {"snow_layer", "snow"},
                {"lit_furnace", "furnace"},
                {"lit_redstone_lamp", "redstone_lamp"},
                {"lit_redstone_ore", "redstone_ore"},
                {"portal", "nether_portal"},
                {"sea_lantern", "sea_lantern"},
                {"mob_spawner", "spawner"},
                {"stonebrick", "stone_bricks"},
                {"wooden_slab", "oak_slab"},
                {"double_plant", "tall_grass"},
                {"concretePowder", "white_concrete_powder"},
                {"leaves", "oak_leaves"},
                {"leaves2", "acacia_leaves"},
                {"log", "oak_log"},
                {"log2", "acacia_log"}};
            for (const auto& e : table)
                if (n == e.first)
                    return e.second;
            return nullptr;
        }

        // Halves a tile of at least two pixels. Colours are weighted by alpha.
        void BoxDown(const uint8_t* src, int size, size_t srcPitch, uint8_t* dst, size_t dstPitch) {
            for (int y = 0; y < size / 2; y++)
                for (int x = 0; x < size / 2; x++) {
                    const uint8_t* row =
                        src + static_cast<size_t>(y) * 2 * srcPitch + static_cast<size_t>(x) * 8;
                    uint8_t* d = dst + static_cast<size_t>(y) * dstPitch + static_cast<size_t>(x) * 4;
                    uint32_t p[4];
                    std::memcpy(p, row, 8);
                    std::memcpy(p + 2, row + srcPitch, 8);
                    if ((p[0] & p[1] & p[2] & p[3]) >= 0xFF000000u) {
                        constexpr uint32_t lanes = 0x00FF00FFu;
                        uint32_t even = 0, odd = 0;
                        for (const uint32_t pixel : p) {
                            even += pixel & lanes;
                            odd += pixel >> 8 & lanes;
                        }
                        const uint32_t mean = (even >> 2 & lanes) | (odd >> 2 & lanes) << 8;
                        std::memcpy(d, &mean, 4);
                        continue;
                    }
                    uint32_t sum[3] = {0, 0, 0}, alphaSum = 0;
                    for (const uint32_t pixel : p) {
                        const uint32_t alpha = pixel >> 24;
                        for (int c = 0; c < 3; c++)
                            sum[c] += (pixel >> (c * 8) & 255u) * alpha;
                        alphaSum += alpha;
                    }
                    for (int c = 0; c < 3; c++)
                        d[c] = alphaSum ? static_cast<uint8_t>(sum[c] / alphaSum) : 0;
                    d[3] = static_cast<uint8_t>(alphaSum / 4);
                }
        }
    }

    void JavaPack::SetDimension(const std::string& folder) {
        if (instance && instance->DimensionToken() != folder)
            instance->SetDimension(folder);
        noSkyLight = folder != "world0";
    }

    void JavaPack::BuildBlockMap() {
        blockMatcher = {};
        blockIdCache.clear();
        entityIdMap.clear();
        itemIdMap.clear();
        paletteMap.Reset();
        fluidIds[0] = fluidIds[1] = -1;
        if (!instance)
            return;
        blockMatcher.Build(instance->BlockIdLines());
        entityIdMap = jshader::FlatIdMap(instance->EntityIdLines());
        itemIdMap = jshader::FlatIdMap(instance->ItemIdLines());
        jshader::JavaBlock water, lava;
        water.name = "water";
        water.props = {{"level", "0"}};
        lava.name = "lava";
        lava.props = {{"level", "0"}};
        fluidIds[0] = blockMatcher.Match(water);
        fluidIds[1] = blockMatcher.Match(lava);
    }

    PackBlock JavaPack::ResolveBlock(uint16_t palette) {
        return paletteMap.Get(palette, [&]() -> PackBlock {
            if (!blockName)
                return {};
            auto block = jshader::ToJavaBlock(blockName(palette));
            const bool fluid = block.name == "water" || block.name == "lava";
            int result = blockMatcher.Match(block);
            if (result < 0) {
                if (const char* alias = Alias(block.name)) {
                    block.name = alias;
                    result = blockMatcher.Match(block);
                }
            }
            return {result, fluid};
        });
    }

    int JavaPack::PackEntityId(const std::string& bedrockType) {
        if (bedrockType.empty() || entityIdMap.empty())
            return 0;
        auto cached = entityIdCache.find(bedrockType);
        if (cached != entityIdCache.end())
            return cached->second;
        const std::string java = jshader::JavaEntityName(bedrockType);
        auto it = entityIdMap.find(java);

        const int id = it != entityIdMap.end() ? it->second : 0;
        entityIdCache.emplace(bedrockType, id);
        return id;
    }

    int JavaPack::PackItemId(const std::string& bedrockItem) {
        if (bedrockItem.empty() || itemIdMap.empty())
            return 0;
        auto cached = itemIdCache.find(bedrockItem);
        if (cached != itemIdCache.end())
            return cached->second;
        const std::string java = jshader::JavaItemName(bedrockItem);
        auto it = itemIdMap.find(java);
        const int id = it != itemIdMap.end() ? it->second : 0;
        itemIdCache.emplace(bedrockItem, id);
        return id;
    }

    int JavaPack::PackBlockIdByName(const std::string& bedrockName) {
        if (blockMatcher.Empty() || bedrockName.empty())
            return 0;
        const auto cached = blockIdCache.find(bedrockName);
        if (cached != blockIdCache.end())
            return cached->second;
        const int id = std::max(0, blockMatcher.Match(jshader::ToJavaBlock(bedrockName)));
        blockIdCache.emplace(bedrockName, id);
        return id;
    }

    void JavaPack::SetAtlas(const uint8_t* rgba, int tilePx, int tiles) {
        if (!rgba || tilePx <= 0 || tiles <= 0)
            return;
        animationMips.clear();
        std::unique_lock layoutLock(atlasLayoutMutex);
        atlasTilePx = tilePx;
        atlasTiles = tiles;
        const int maxTex = static_cast<int>(gpu.Caps().limits.max_texture2d);
        const int capacity = tiles + std::max(256, tiles / 4);
        gridCols = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(capacity)))));
        gridCols = std::min(gridCols, std::max(1, maxTex / tilePx));
        gridRows = (capacity + gridCols - 1) / gridCols;
        if (gridRows * tilePx > maxTex) {
            gridRows = std::max(1, maxTex / tilePx);
            if (gridRows * gridCols < tiles) {
                std::fprintf(stderr, "[javapack] atlas of %d tiles (%dpx) does not fit a %d texture\n", tiles,
                             tilePx, maxTex);
                atlasTiles = gridRows * gridCols;
            }
        }
        atlasCapacity = gridRows * gridCols;
        const int W = gridCols * tilePx, H = gridRows * tilePx;
        atlasWidth = W;
        layoutLock.unlock();

        int tileLevels = 0;
        while ((tilePx >> (tileLevels + 1)) >= 2 && tileLevels < 4)
            tileLevels++;
        atlasLevels = tileLevels + 1;
        conduit::texture_desc td;
        td.format = conduit::format::rgba8_unorm;
        td.width = static_cast<uint32_t>(W);
        td.height = static_cast<uint32_t>(H);
        td.mips = static_cast<uint32_t>(atlasLevels);
        td.name = "pack atlas";
        td.usage = gpu.ScatterUsage();
        // Refresh an unchanged allocation through the normal ordered upload
        // path. Only replacing a live texture requires draining the device.
        if (atlas) {
            const auto* old = gpu.Dev().get_desc(atlas);
            if (!old || old->width != td.width || old->height != td.height || old->mips != td.mips ||
                old->format != td.format) {
                if (gpu.Api() != conduit::api::webgpu)
                    gpu.Dev().wait_idle();
                owned.erase(std::remove(owned.begin(), owned.end(), atlas), owned.end());
                gpu.DestroyTexture(atlas);
                atlas = {};
            }
        }
        if (!atlas)
            atlas = gpu.CreateSampled(td);
        if (!atlas) {
            std::fprintf(stderr, "[javapack] atlas texture creation failed (%dx%d)\n", W, H);
            return;
        }
        // A few rows of tiles at a time, or a copy of a large atlas would need several hundred megabytes.
        const size_t tileBytes = static_cast<size_t>(tilePx) * tilePx * 4;
        const int bandRows = std::clamp(
            static_cast<int>((4u << 20) / (tileBytes * static_cast<size_t>(gridCols))), 1, gridRows);
        std::vector<std::vector<uint8_t>> levels(static_cast<size_t>(atlasLevels));
        for (int firstRow = 0; firstRow < gridRows; firstRow += bandRows) {
            const int rows = std::min(bandRows, gridRows - firstRow);
            const int first = firstRow * gridCols, last = std::min(atlasTiles, first + rows * gridCols);
            for (int l = 0; l < atlasLevels; l++) {
                const int s = tilePx >> l;
                const size_t pitch = static_cast<size_t>(gridCols) * s * 4;
                std::vector<uint8_t>& level = levels[static_cast<size_t>(l)];
                level.resize(pitch * s * rows);
                if (last < first + rows * gridCols)
                    std::ranges::fill(level, uint8_t{0});
                for (int t = first; t < last; t++) {
                    const size_t column = static_cast<size_t>(t % gridCols),
                                 row = static_cast<size_t>(t / gridCols - firstRow);
                    uint8_t* tile = level.data() + row * s * pitch + column * s * 4;
                    if (l == 0) {
                        const uint8_t* source = rgba + tileBytes * static_cast<size_t>(t);
                        for (int y = 0; y < s; y++)
                            std::memcpy(tile + y * pitch, source + static_cast<size_t>(y) * s * 4,
                                        static_cast<size_t>(s) * 4);
                        continue;
                    }
                    const int larger = tilePx >> (l - 1);
                    const size_t largerPitch = static_cast<size_t>(gridCols) * larger * 4;
                    BoxDown(levels[static_cast<size_t>(l) - 1].data() + row * larger * largerPitch +
                                column * larger * 4,
                            larger, largerPitch, tile, pitch);
                }
                gpu.WriteTexture(atlas, 0, 0, static_cast<uint32_t>(firstRow * s),
                                 static_cast<uint32_t>(gridCols * s), static_cast<uint32_t>(rows * s),
                                 level.data(), 0, static_cast<uint32_t>(l));
            }
        }
    }

    bool JavaPack::AppendTiles(const uint8_t* rgba, int tilePx, int first, int tiles) {
        if (!atlas || !rgba || tilePx != atlasTilePx || first != atlasTiles || tiles > atlasCapacity ||
            tiles <= first)
            return false;
        const size_t tileBytes = static_cast<size_t>(tilePx) * tilePx * 4;
        atlasTiles = tiles;
        for (int t = first; t < tiles; t++)
            UpdateTile(t, rgba + tileBytes * static_cast<size_t>(t));
        return true;
    }

    void JavaPack::UpdateTile(int tile, const uint8_t* rgba, const uint64_t* animationKey) {
        if (!atlas || !rgba || tile < 0 || tile >= atlasTiles)
            return;
        const int gx = tile % gridCols, gy = tile / gridCols;
        // Reuse the key already computed for the native tile. Cache only
        // downsampled levels, leaving the base with the native atlas.
        if (animationKey && atlasLevels > 1) {
            const auto& chain = animationMips.Get(*animationKey, [&] {
                TileMips result;
                result.reserve(atlasLevels - 1);
                const uint8_t* pixels = rgba;
                int s = atlasTilePx;
                for (int l = 1; l < atlasLevels; ++l) {
                    const int smaller = std::max(1, s / 2);
                    auto& next = result.emplace_back(static_cast<size_t>(smaller) * smaller * 4);
                    BoxDown(pixels, s, static_cast<size_t>(s) * 4, next.data(),
                            static_cast<size_t>(smaller) * 4);
                    pixels = next.data();
                    s = smaller;
                }
                return result;
            });
            for (int l = 0; l < atlasLevels; ++l) {
                const auto s = static_cast<uint32_t>(std::max(1, atlasTilePx >> l));
                gpu.ScatterTexture(atlas, 0, static_cast<uint32_t>(gx) * s, static_cast<uint32_t>(gy) * s, s,
                                   s, l ? chain[l - 1].data() : rgba, 0, static_cast<uint32_t>(l));
            }
            return;
        }
        // ScatterTexture copies its input before returning. The base level
        // already exists in the animation cache, so only downsampled levels
        // need scratch storage.
        static thread_local std::array<std::vector<uint8_t>, 2> scratch;
        const uint8_t* pixels = rgba;
        int s = atlasTilePx;
        for (int l = 0; l < atlasLevels; l++) {
            // Animated tiles of one tick share a compute dispatch per mip (copies when unsupported).
            gpu.ScatterTexture(atlas, 0, static_cast<uint32_t>(gx * s), static_cast<uint32_t>(gy * s),
                               static_cast<uint32_t>(s), static_cast<uint32_t>(s), pixels, 0,
                               static_cast<uint32_t>(l));
            if (l + 1 >= atlasLevels)
                break;
            auto& next = scratch[l & 1];
            const int smaller = std::max(1, s / 2);
            next.resize(static_cast<size_t>(smaller) * smaller * 4);
            BoxDown(pixels, s, static_cast<size_t>(s) * 4, next.data(), static_cast<size_t>(smaller) * 4);
            pixels = next.data();
            s = smaller;
        }
    }

    void JavaPack::Convert(const Tessellator& tess, std::vector<uint8_t>& out) {
        PackConvertContext context;
        context.compactLight = meshes.ExtensionBytes() == kCompactPackBytes;
        {
            std::lock_guard lock(atlasLayoutMutex);
            context.atlasTilePx = atlasTilePx;
            context.gridCols = gridCols;
            context.gridRows = gridRows;
        }
        context.separateAo = config.separateAo;
        context.oldLighting = config.oldLighting;
        context.noSkyLight = noSkyLight;
        static const bool dropIds = std::getenv("JSHADER_NOIDS") != nullptr;
        context.dropBlockIds = dropIds;
        for (size_t i = 0; i < fluidTiles.size(); i++)
            context.fluidTiles[i] = fluidTiles[i].load();
        context.fluidIds = {fluidIds[0], fluidIds[1]};
        context.resolveBlock = [this](uint16_t block) {
            return ResolveBlock(block);
        };
        context.blockEmission = blockEmission;
        static const bool waterDebug = std::getenv("JSHADER_WATERDBG") != nullptr;
        if (waterDebug)
            context.traceTranslucent = [this](uint16_t block, int packId, uint32_t rgba) {
                static std::atomic<int> shown{0};
                if (shown++ < 6)
                    std::fprintf(stderr,
                                 "[jshader] translucent quad block=%u name='%s' packId=%d rgba=%08x\n", block,
                                 blockName ? blockName(block).c_str() : "?", packId, rgba);
            };
        ConvertQuads(tess.Vertices(), tess.Quads(), context, out);
    }

}
