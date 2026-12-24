#include "client/systems/renderer/chunk/mesh/BlockMesher.hpp"
namespace perlin {
    using namespace mesh_detail;
    std::atomic<bool> mesh_detail::gCullInnerLeaves{false};
    static std::mutex gRemapMutex;
    static std::shared_ptr<const BlockRemapTable> gRemap;
    static std::atomic<uint64_t> gRemapEpoch{0};
    thread_local bool mesh_detail::tFullbright = false;
    void MesherSetBlockRemap(std::shared_ptr<const BlockRemapTable> table) {
        {
            std::lock_guard lock(gRemapMutex);
            gRemap = std::move(table);
        }
        gRemapEpoch.fetch_add(1, std::memory_order_acq_rel);
    }

    uint64_t MesherBlockRemapEpoch() {
        return gRemapEpoch.load(std::memory_order_acquire);
    }

    static std::shared_ptr<const BlockRemapTable> CurrentRemap() {
        std::lock_guard lock(gRemapMutex);
        return gRemap;
    }
    void MesherSetCullInnerLeaves(bool on) {
        gCullInnerLeaves.store(on, std::memory_order_relaxed);
    }
    static uint16_t SectionConnectivity(const BlockCache& cache, int sy) {
        return sectionvis::ComputePadded(cache.solid, cache.yBase, sy);
    }

    namespace {
        bool Empty(const uint16_t* row) {
            uint64_t parts[4];
            std::memcpy(parts, row, sizeof(parts));
            return (parts[0] | parts[1] | parts[2] | parts[3]) == 0;
        }

        std::atomic<uint64_t> gProf[5];
        std::atomic<uint64_t> gProfChunks{0};
        uint64_t NowUs() {
            const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch());
            return static_cast<uint64_t>(elapsed.count());
        }
    }

    void MeshProfilePrint() {
        const uint64_t n = gProfChunks.load();
        if (!n)
            return;
        std::printf("[meshprof] %llu chunks: fill+classify %.2f ms, connectivity %.2f ms, lighting %.2f ms, "
                    "quads %.2f ms, total %.2f ms (avg)\n",
                    (unsigned long long)n, gProf[0] / 1000.0 / n, gProf[1] / 1000.0 / n,
                    gProf[2] / 1000.0 / n, gProf[3] / 1000.0 / n, gProf[4] / 1000.0 / n);
    }

    void BuildChunkMesh(Level& level, const ChunkPos& pos, Tessellator& tess, BlockLibrary* library,
                        BiomeTints* tints, MeshReuse* reuse, TerrainLighting terrainLighting) {
        const uint64_t t0 = NowUs();
        const LightRegistry& lights = LightRegistry::Instance();
        bool textured = library && library->Ready();
        bool haveTints = tints && tints->Ready();
        const bool blendGrass =
            textured && haveTints && (UsesBedrockStyle(terrainLighting) || tints->UsesVanillaGrassBlend());

        static thread_local BlockCache cache;
        int yLo = 0, yHi = 0;
        BlockCache::Snapshot snapshot;
        {
            std::shared_lock lk(level.mutex);
            auto it = level.chunks.find(pos);
            if (it == level.chunks.end())
                return;
            cache.legacyJava = bool(it->second.javaStates);
            for (int dz = 0; dz < 3; ++dz)
                for (int dx = 0; dx < 3; ++dx) {
                    const auto neighbor = level.chunks.find({pos.x + dx - 1, pos.z + dz - 1});
                    if (neighbor != level.chunks.end())
                        snapshot[dz * 3 + dx].emplace(neighbor->second.Clone());
                }
        }
        if (!snapshot[4]->YRange(yLo, yHi))
            return;
        const int fLo = std::max(yLo - 1, static_cast<int>(Chunk::MIN_Y));
        const int fHi = std::min(yHi + 1, static_cast<int>(Chunk::MIN_Y) + Chunk::HEIGHT - 1);
        cache.FillRaw(snapshot, fLo, fHi, blendGrass);
        // Release snapshots promptly to avoid unnecessary copy-on-write on the network thread.
        for (auto& chunk : snapshot)
            chunk.reset();
        const std::shared_ptr<const BlockRemapTable> remap = CurrentRemap();
        tFullbright = lights.PluginFullbright() || (remap && remap->fullbright);
        if (remap && !remap->map.empty()) {
            const std::vector<uint16_t>& map = remap->map;
            const size_t n = map.size();
            for (uint16_t& c : cache.cells)
                if (c < n)
                    c = map[c];
            for (uint16_t& c : cache.liquid)
                if (c < n)
                    c = map[c];
        }
        ResetBlockMemo(library);
        if (library)
            cache.Classify(library);
        else
            for (size_t i = 0; i < cache.cells.size(); i++)
                cache.solid[i] = cache.cells[i] != 0;
        // The translucent shell culls against the original solids. Opaque blocks
        // inside it need exposed faces and open section visibility.
        const bool materials = remap && !remap->materials.empty();
        static thread_local std::vector<uint8_t> shell;
        if (materials) {
            shell = cache.solid;
            std::ranges::fill(cache.aoCell, uint8_t{0xFF});
            for (size_t i = 0; i < cache.cells.size(); ++i)
                if (remap->Material(cache.cells[i]).opacity < 1.0f)
                    cache.solid[i] = 0;
        }
        int lowAir = cache.yBase + cache.yRows;
        {
            const size_t layer = static_cast<size_t>(18) * 18;
            for (int row = 0; row < cache.yRows; row++) {
                const uint8_t* s = &cache.solid[static_cast<size_t>(row) * layer];
                if (std::memchr(s, 0, layer)) {
                    lowAir = cache.yBase + row;
                    break;
                }
            }
        }
        const int faceLo = std::max(yLo, lowAir - 1);
        const uint64_t t1 = NowUs();
        for (int sy = yLo >> 4; sy <= (yHi >> 4); sy++)
            tess.AddVisibility(sy, SectionConnectivity(cache, sy));
        const uint64_t t2 = NowUs();
        static thread_local ChunkLighting::Result lighting;
        LightStore::ExtractMesh(level, lights, pos, std::max(cache.yBase, lowAir - 3),
                                cache.yBase + cache.yRows - 1, lighting);
        const uint64_t t3 = NowUs();
        // Room for the whole mesh up front: the last mesh of this chunk when there is one, else what this thread's
        // recent meshes needed. Growing the vertex array by doubling copied every vertex several times per mesh.
        static thread_local size_t typicalQuads = 6144;
        const size_t expectQuads = reuse && reuse->mesh ? reuse->mesh->Vertices().size() / 4 : typicalQuads;
        tess.Reserve(expectQuads + expectQuads / 8 + 64);

        static thread_local std::vector<uint8_t> keep;
        keep.assign(Chunk::SECTION_COUNT + 2, 0);
        const int sectionBase = Chunk::MIN_Y >> 4;
        uint64_t reuseKey = 0;
        if (reuse) {
            reuseKey = reuse->generation * 0x9E3779B97F4A7C15ull;
            for (const uint64_t v :
                 {library ? library->CacheIdentity() : uint64_t{0},
                  static_cast<uint64_t>(reinterpret_cast<uintptr_t>(tints)),
                  static_cast<uint64_t>(gMemoGlobal.load()), MesherBlockRemapEpoch(),
                  static_cast<uint64_t>(library ? library->BetterGrass() : 0),
                  static_cast<uint64_t>(library ? library->GlassMode() : 0),
                  static_cast<uint64_t>(textured) | (static_cast<uint64_t>(haveTints) << 1) |
                      (static_cast<uint64_t>(blendGrass) << 2) |
                      (static_cast<uint64_t>(terrainLighting) << 3)})
                reuseKey = (reuseKey ^ v) * 1099511628211ull;
        }
        const bool partial = reuse && reuse->mesh && reuse->key == reuseKey &&
                             reuse->cellBase == cache.yBase && reuse->cellRows == cache.yRows &&
                             reuse->lightBase == lighting.yBase && reuse->lightRows == lighting.rows &&
                             reuse->faceLo == faceLo && reuse->cells.size() == cache.cells.size() &&
                             reuse->light.size() == lighting.packed.size() &&
                             reuse->biome.size() == cache.biome.size() &&
                             reuse->grassBiomes.size() == cache.grassBiomes.size();
        if (partial) {
            constexpr size_t kRow = 18 * 18;
            const auto rowDiffers = [](const auto& a, const auto& b, int row, size_t width) {
                return std::memcmp(a.data() + static_cast<size_t>(row) * width,
                                   b.data() + static_cast<size_t>(row) * width, width * sizeof(a[0])) != 0;
            };
            for (int row = 0; row < cache.yRows; row++)
                if (rowDiffers(cache.cells, reuse->cells, row, kRow) ||
                    rowDiffers(cache.liquid, reuse->liquid, row, kRow) ||
                    rowDiffers(cache.biome, reuse->biome, row, kBiomeWidth * kBiomeWidth)) {
                    const int y = cache.yBase + row;
                    for (int sy = (y - 3) >> 4; sy <= (y + 3) >> 4; sy++)
                        if (sy - sectionBase >= 0 && sy - sectionBase < static_cast<int>(keep.size()))
                            keep[sy - sectionBase] |= 2;
                }
            for (int row = 0; row < lighting.rows; row++)
                if (rowDiffers(lighting.packed, reuse->light, row, kRow)) {
                    const int y = lighting.yBase + row;
                    for (int sy = (y - 2) >> 4; sy <= (y + 2) >> 4; sy++)
                        if (sy - sectionBase >= 0 && sy - sectionBase < static_cast<int>(keep.size()))
                            keep[sy - sectionBase] |= 2;
                }
            if (blendGrass)
                for (int sy = yLo >> 4; sy <= yHi >> 4; ++sy) {
                    const size_t start =
                        cache.GrassBiomeIndex(kGrassBiomeMin, sy * 16 + kGrassBiomeMin, kGrassBiomeMin);
                    if (std::memcmp(cache.grassBiomes.data() + start, reuse->grassBiomes.data() + start,
                                    kGrassBiomeSection) != 0)
                        keep[sy - sectionBase] |= 2;
                }
            for (auto& k : keep)
                k = k & 2 ? 0 : 1;
        }
        BlockMesher mesher(tess, cache, library, tints, lighting, pos, lights, terrainLighting);

        bool renderingShell = false;
        auto selectMaterial = [&](uint16_t id) {
            const auto material = remap->Material(id);
            const bool translucent = material.opacity < 1.0f;
            if (renderingShell != translucent) {
                shell.swap(cache.solid);
                renderingShell = translucent;
            }
            tess.SetMaterial(material.opacity, material.fullbright);
        };
        int rebuiltSections = 0, copiedSections = 0;
        for (int y = faceLo; y <= yHi; y++) {
            if ((y == faceLo || (y & 15) == 0)) {
                const int sy = y >> 4;
                if (partial && keep[sy - sectionBase]) {
                    tess.AppendSection(*reuse->mesh, sy);
                    copiedSections++;
                    y = std::min(yHi, y | 15);
                    continue;
                }
                rebuiltSections++;
            }
            tess.EnterSection(y >> 4);
            uint16_t lastId = 0;
            int lastKind = 0;
            for (int z = 0; z < 16; z++) {
                const size_t rowIndex = cache.Idx(0, y, z);
                if (Empty(&cache.liquid[rowIndex]) &&
                    (Empty(&cache.cells[rowIndex]) ||
                     (!materials && !cache.bubbleColumns && cache.Buried(y, z))))
                    continue;
                if (textured && !materials && cache.Submerged(y, z))
                    continue;
                for (int x = 0; x < 16; x++) {
                    const uint16_t here = cache.cells[rowIndex + static_cast<size_t>(x)];
                    bool liquidPass = true;
                    if (cache.liquid[rowIndex + static_cast<size_t>(x)] == 0) {
                        if (here == 0) {
                            liquidPass = false;
                        } else {
                            if (here != lastId) {
                                lastId = here;
                                lastKind = SpecialKind(here);
                            }
                            liquidPass = lastKind == 4;
                        }
                    }
                    if (liquidPass) {
                        if (materials)
                            selectMaterial(cache.liquid[rowIndex + static_cast<size_t>(x)]);
                        mesher.MeshCell(x, y, z, 0);
                    }
                    if (here != 0) {
                        if (materials)
                            selectMaterial(here);
                        mesher.MeshCell(x, y, z, 1);
                    }
                }
            }
        }
        if (materials)
            tess.SetMaterial(1.0f, false);
        if (reuse) {
            reuse->mesh.reset();
            reuse->key = reuseKey;
            reuse->cellBase = cache.yBase;
            reuse->cellRows = cache.yRows;
            reuse->lightBase = lighting.yBase;
            reuse->lightRows = lighting.rows;
            reuse->faceLo = faceLo;
            reuse->cells = cache.cells;
            reuse->liquid = cache.liquid;
            reuse->biome = cache.biome;
            reuse->grassBiomes = cache.grassBiomes;
            reuse->light = lighting.packed;
            reuse->rebuilt = rebuiltSections;
            reuse->copied = copiedSections;
        }
        typicalQuads = (typicalQuads * 3 + tess.Vertices().size() / 4) / 4;
        const uint64_t t4 = NowUs();
        gProf[0] += t1 - t0;
        gProf[1] += t2 - t1;
        gProf[2] += t3 - t2;
        gProf[3] += t4 - t3;
        gProf[4] += t4 - t0;
        gProfChunks++;
    }
}
