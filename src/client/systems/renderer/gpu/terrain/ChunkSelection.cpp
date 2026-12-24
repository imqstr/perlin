#include "client/systems/renderer/gpu/terrain/ChunkMeshStore.hpp"

#include "client/systems/renderer/gpu/terrain/TerrainDistanceSort.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainFaceSplit.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainIndexPattern.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainVertexPacking.hpp"
#include "world/level/chunk/ViewDistance.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>

namespace perlin::gpu {
    namespace {
        // CullRecord flags consumed by chunk_cull.slang, distinct from terrain_cull.slang.
        constexpr uint32_t kHiddenByCave = 1u;
        constexpr uint32_t kLodColumn = 2u;

        bool HiddenByCave(const ChunkMeshStore::Chunk& chunk, int sectionY) {
            const int bit = sectionY - chunk.visMin;
            return bit >= 0 && bit < 32 && !(chunk.secVis & (1u << bit));
        }
    }

    uint64_t ChunkMeshStore::VertexBytes() const {
        uint64_t total = 0;
        for (const Page& p : pages)
            if (p.live)
                total += p.vb.Bytes();
        return total;
    }

    uint64_t ChunkMeshStore::PackedVertexBytes() const {
        uint64_t total = 0;
        for (const Page& p : pages)
            if (p.live && (p.vb.ElementBytes() == kHalfUvVertexBytes ||
                           p.vb.ElementBytes() == kHalfPositionVertexBytes))
                total += p.vb.Bytes();
        return total;
    }

    uint64_t ChunkMeshStore::IndexBytes() const {
        return (pattern.Buffer() ? pattern.Bytes() : 0) +
               (localPattern.Buffer() ? uint64_t{kLocalIndexCount} * sizeof(uint16_t) : 0);
    }

    bool ChunkMeshStore::SectionReached(int sx, int sy, int sz, bool caveCulling) const {
        if (!caveCulling)
            return true;
        const auto it = chunks.find(Key(sx, sz));
        if (it == chunks.end() || it->second.secVis == ~0u)
            return true;
        return !HiddenByCave(it->second, sy);
    }

    void ChunkMeshStore::ClearSelections() {
        // These calls accompany a world/mesh-format reset, not an individual mesh upload. Give back
        // peak-world capacities here; ordinary queries retain them to avoid per-frame allocations.
        for (SelectionCache& selection : selections)
            selection = SelectionCache{};
        // World/format reset: no reason to retain the previous world's BFS high-water scratch.
        std::vector<const Chunk*>().swap(caveGrid);
        caveTraversal = CaveTraversal{};
    }

    void ChunkMeshStore::Select(const Frustum& frustum, float camX, float camY, float camZ, int cullRadius,
                                bool caveCulling, double now, bool translucentOnly) {
        // UpdateCave has its own time/generation gate. It must run before the cache check so a delayed
        // connectivity refresh invalidates selection even when the camera and mesh epoch are unchanged.
        if (caveCulling && !chunks.empty())
            UpdateCave(camX, camY, camZ, now);
        selected = translucentOnly ? 1 : 0;
        SelectionCache& selection = selections[selected];
        const std::array<float, 3> camera{camX, camY, camZ};
        if (selection.valid && selection.meshEpoch == meshEpoch && selection.caveEpoch == caveEpoch &&
            selection.radius == cullRadius && selection.caveCulling == caveCulling &&
            std::memcmp(selection.camera.data(), camera.data(), sizeof(camera)) == 0 &&
            std::memcmp(selection.frustum.planes, frustum.planes, sizeof(frustum.planes)) == 0) {
            selection.reused = true;
            return;
        }
        selection.valid = false;
        selection.reused = false;
        selection.distantOrder.Invalidate();
        selection.meshEpoch = meshEpoch;
        selection.caveEpoch = caveEpoch;
        selection.frustum = frustum;
        selection.camera = camera;
        selection.radius = cullRadius;
        selection.caveCulling = caveCulling;
        for (RunCache& cache : selection.runs)
            cache.valid = false;
        selectionBuilds++;
        auto& visible = selection.visible;
        auto& visibleSections = selection.sections;
        const auto hasBlend = [](const Chunk& g) {
            return g.layerCount[static_cast<size_t>(RenderLayer::Translucent)] ||
                   g.layerCount[static_cast<size_t>(RenderLayer::TranslucentCull)];
        };
        visible.clear();
        visibleSections.clear();
        if (chunks.empty() && lods.empty()) {
            selection.valid = true;
            return;
        }
        const int cullCx = static_cast<int>(std::floor(camX / 16.0f)),
                  cullCz = static_cast<int>(std::floor(camZ / 16.0f));
        for (const Candidate& c : translucentOnly ? blended : candidates) {
            if (cullRadius > 0 && !InJavaViewDistance(cullCx, cullCz, c.cx, c.cz, cullRadius))
                continue;
            const float x0 = c.cx * 16.0f, z0 = c.cz * 16.0f;
            const uint8_t mask =
                FrustumPlaneMask(frustum.planes, x0, c.minY, z0, x0 + 16.0f, c.maxY, z0 + 16.0f);
            if (mask == kFrustumOutside)
                continue;
            const Chunk& g = *c.chunk;
            if (g.page < 0 || g.sections.empty())
                continue;
            const float dx = x0 + 8.0f - camX, dz = z0 + 8.0f - camZ;
            visible.push_back({&g, dx * dx + dz * dz, mask && g.size != 16 ? kAllFrustumPlanes : mask});
        }

        SortTerrainDistances(visible);
        const size_t realCount = visible.size();
        for (const auto& [gkey, group] : lodGroups) {
            const auto groupResult =
                frustum.Test(group.x0, group.minY, group.z0, group.x1, group.maxY, group.z1);
            if (groupResult == Frustum::Result::Outside)
                continue;
            for (const Chunk* g : group.members) {
                if (g->page < 0 || g->sections.empty() || (translucentOnly && !hasBlend(*g)))
                    continue;
                const float s = static_cast<float>(g->size);
                const float x0 = g->cx * s, z0 = g->cz * s;
                uint8_t mask = 0;
                if (groupResult != Frustum::Result::Inside) {
                    mask = FrustumPlaneMask(frustum.planes, x0, g->minY, z0, x0 + s, g->maxY, z0 + s);
                    if (mask == kFrustumOutside)
                        continue;
                }
                const float dx = x0 + s * 0.5f - camX, dz = z0 + s * 0.5f - camZ;
                visible.push_back({g, dx * dx + dz * dz, mask});
            }
        }
        std::sort(visible.begin() + static_cast<std::ptrdiff_t>(realCount), visible.end(),
                  [](const Visible& x, const Visible& y) {
                      if (x.chunk->page != y.chunk->page)
                          return x.chunk->page < y.chunk->page;
                      return x.chunk->iOff[0] < y.chunk->iOff[0];
                  });
        for (Visible& item : visible) {
            const Chunk& g = *item.chunk;
            const bool checkCaves = caveCulling && g.secVis != ~0u;
            if (!item.planeMask && !checkCaves) {
                item.whole = true;
                continue;
            }
            const float x0 = g.cx * static_cast<float>(g.size), z0 = g.cz * static_cast<float>(g.size);
            const float extent = static_cast<float>(g.size);
            item.secBegin = static_cast<uint32_t>(visibleSections.size());
            for (const Section& sec : g.sections) {
                if (checkCaves && HiddenByCave(g, sec.sy))
                    continue;
                if (!FrustumSectionVisible(frustum.planes, item.planeMask, x0, g.minY, g.maxY, z0, sec.minY,
                                           sec.maxY, x0 + extent, z0 + extent))
                    continue;
                visibleSections.push_back(&sec);
            }
            item.secEnd = static_cast<uint32_t>(visibleSections.size());
            if (item.secEnd - item.secBegin == g.sections.size()) {
                item.whole = true;
                visibleSections.resize(item.secBegin);
            }
        }
        // Retain the established sort order for translucent ties. Drop columns with
        // no surviving sections before page ordering and the per-layer walks.
        std::erase_if(visible, [](const Visible& item) {
            return !item.whole && item.secBegin == item.secEnd;
        });
        selection.valid = true;
    }

    void ChunkMeshStore::BuildCullRecords(RenderLayer layer, std::vector<CullRecord>& records,
                                          std::vector<CullBucket>& buckets, bool caveCulling, bool append,
                                          std::span<const CullColumn<Chunk>> ordered) const {
        if (!append)
            records.clear();
        buckets.clear();
        const size_t slot = static_cast<size_t>(layer);
        const auto add = [&](const Chunk& g, bool lod) {
            if (g.page < 0 || !g.layerCount[slot])
                return;
            const float s = static_cast<float>(g.size);
            const float x0 = g.cx * s, z0 = g.cz * s;
            for (const Section& sec : g.sections) {
                if (!sec.count[slot])
                    continue;
                CullRecord r{};
                r.minX = x0;
                r.minY = sec.minY;
                r.minZ = z0;
                r.maxX = x0 + s;
                r.maxY = sec.maxY;
                r.maxZ = z0 + s;
                r.first = g.iOff[slot] + sec.start[slot];
                r.count = sec.count[slot];
                r.chunkX = g.cx;
                r.chunkZ = g.cz;
                if (caveCulling && !lod && g.secVis != ~0u && HiddenByCave(g, sec.sy))
                    r.flags |= kHiddenByCave;
                if (lod)
                    r.flags |= kLodColumn;
                records.push_back(r);
            }
        };
        static thread_local std::vector<CullColumn<Chunk>> scratch;
        if (ordered.empty()) {
            OrderCullColumns(chunks, lods, scratch);
            ordered = scratch;
        }
        for (const auto& column : ordered) {
            const auto& g = *column.chunk;
            if (!g.layerCount[slot])
                continue;
            const size_t first = records.size();
            add(g, column.lod);
            if (records.size() == first)
                continue;
            if (!g.contiguous[slot])
                std::sort(records.begin() + static_cast<std::ptrdiff_t>(first), records.end(),
                          [](const CullRecord& a, const CullRecord& b) {
                              return a.first < b.first;
                          });
            if (buckets.empty() || buckets.back().page != column.page)
                buckets.push_back({column.page, static_cast<uint32_t>(first), 0});
            buckets.back().count += static_cast<uint32_t>(records.size() - first);
        }
    }

    void ChunkMeshStore::CollectRuns(RenderLayer layer, bool farToNear, std::vector<Run>& out,
                                     const float* faceCamera) {
        const auto view = CollectRunsView(layer, farToNear, out, faceCamera);
        if (view.empty())
            out.clear();
        else if (view.data() != out.data() || view.size() != out.size())
            out.assign(view.begin(), view.end());
    }

    std::span<const ChunkMeshStore::Run> ChunkMeshStore::CollectRunsView(RenderLayer layer, bool farToNear,
                                                                         std::vector<Run>& scratch,
                                                                         const float* faceCamera) {
        SelectionCache& selection = selections[selected];
        // An upload/unload can invalidate the stored pointers. The normal frame calls Select first;
        // also make a caller that skipped it safe rather than dereferencing old section storage.
        if (!selection.valid || selection.meshEpoch != meshEpoch || selection.caveEpoch != caveEpoch) {
            scratch.clear();
            return scratch;
        }
        // A moving camera or incoming mesh stream normally changes selection every frame. Keep that
        // path's single output write; admit a run cache only after this selection is reused.
        if (!selection.reused) {
            BuildRuns(selection, layer, farToNear, scratch, faceCamera);
            runBuilds++;
            return scratch;
        }
        RunCache& cache = selection.runs[static_cast<size_t>(layer)];
        const bool faceCull = faceCamera != nullptr;
        if (!cache.valid || cache.farToNear != farToNear || cache.faceCull != faceCull ||
            (faceCull && std::memcmp(cache.camera.data(), faceCamera, sizeof(cache.camera)) != 0)) {
            BuildRuns(selection, layer, farToNear, cache.runs, faceCamera);
            cache.farToNear = farToNear;
            cache.faceCull = faceCull;
            if (faceCull)
                std::copy_n(faceCamera, 3, cache.camera.data());
            cache.valid = true;
            runBuilds++;
        }
        return cache.runs;
    }

    void ChunkMeshStore::BuildRuns(SelectionCache& selection, RenderLayer layer, bool farToNear,
                                   std::vector<Run>& out, const float* faceCamera) const {
        out.clear();
        const auto& visible = selection.visible;
        const auto& visibleSections = selection.sections;
        const size_t slot = static_cast<size_t>(layer);
        const int split = SplitSlot(layer);
        const auto push = [&](uint32_t page, uint32_t start, uint32_t count) {
            if (!out.empty() && out.back().page == page && out.back().first + out.back().count == start)
                out.back().count += count;
            else
                out.push_back({page, start, count});
        };
        const auto emit = [&](const Visible& item) {
            const Chunk& g = *item.chunk;
            if (!g.layerCount[slot])
                return;
            if (item.whole && (!faceCamera || split < 0) && g.contiguous[slot]) {
                push(static_cast<uint32_t>(g.page), g.iOff[slot], g.layerCount[slot]);
                return;
            }
            constexpr float margin = 0.5f;
            const float s = static_cast<float>(g.size);
            const float x0 = static_cast<float>(g.cx) * s, z0 = static_cast<float>(g.cz) * s;
            uint32_t columnMask = 1u << 3;
            if (faceCamera && split >= 0) {
                columnMask |= (faceCamera[0] > x0 - margin ? 1u << 0 : 0u);
                columnMask |= (faceCamera[2] > z0 - margin ? 1u << 2 : 0u);
                columnMask |= (faceCamera[2] < z0 + s + margin ? 1u << 4 : 0u);
                columnMask |= (faceCamera[0] < x0 + s + margin ? 1u << 6 : 0u);
            }
            const auto emitSection = [&](const Section& sec) {
                if (!sec.count[slot])
                    return;
                const uint32_t first = g.iOff[slot] + sec.start[slot];
                if (faceCamera && HasCompleteFaceSplit(sec, layer)) {
                    const auto& faces = sec.faces[static_cast<size_t>(split)];
                    // Face groups: 0 +x, 1 +y, 2 +z, 3 any, 4 -z, 5 -y, 6 -x, by the side the camera must be on.
                    uint32_t mask = columnMask;
                    if (faceCamera[1] > sec.minY - margin)
                        mask |= 1u << 1;
                    if (faceCamera[1] < sec.maxY + margin)
                        mask |= 1u << 5;
                    uint32_t offset = first;
                    for (int k = 0; k < kFaceGroups; k++) {
                        const uint32_t n = faces[static_cast<size_t>(k)];
                        if (n && (mask & (1u << k)))
                            push(static_cast<uint32_t>(g.page), offset, n);
                        offset += n;
                    }
                    return;
                }
                push(static_cast<uint32_t>(g.page), first, sec.count[slot]);
            };
            if (item.whole) {
                for (const auto& section : g.sections)
                    emitSection(section);
            } else {
                for (uint32_t i = item.secBegin; i < item.secEnd; ++i)
                    emitSection(*visibleSections[i]);
            }
        };
        if (farToNear) {
            for (auto it = visible.rbegin(); it != visible.rend(); ++it)
                emit(*it);
            return;
        }
        constexpr float kNearSq = 40.0f * 40.0f;
        size_t i = 0;
        for (; i < visible.size() && visible[i].distance <= kNearSq; i++)
            emit(visible[i]);
        const size_t nearRuns = out.size();
        const auto distant = std::span<const Visible>(visible).subspan(i);
        if (distant.empty())
            return;
        // For opaque layers, section ranges are already increasing within
        // each allocation. Share the sorted distant-column order across layers.
        if (distant.size() > 1) {
            auto& order = selection.distantOrder;
            order.Build(distant);
            const int page = nearRuns ? static_cast<int>(out.back().page) : -1;
            const uint64_t tail = nearRuns ? uint64_t{out.back().first} + out.back().count : 0;
            if (order.CanStream(distant, page, tail)) {
                for (size_t n : order.Indices())
                    emit(distant[n]);
                return;
            }
        }
        for (; i < visible.size(); i++)
            emit(visible[i]);
        if (out.size() - nearRuns < 2)
            return;
        std::sort(out.begin() + static_cast<std::ptrdiff_t>(nearRuns), out.end(),
                  [](const Run& a, const Run& b) {
                      return a.page != b.page ? a.page < b.page : a.first < b.first;
                  });
        size_t w = nearRuns;
        for (size_t r = nearRuns; r < out.size(); r++) {
            if (w > nearRuns && out[w - 1].page == out[r].page &&
                out[w - 1].first + out[w - 1].count == out[r].first)
                out[w - 1].count += out[r].count;
            else
                out[w++] = out[r];
        }
        out.resize(w);
    }

    void ChunkMeshStore::UpdateCave(float camX, float camY, float camZ, double frameSeconds) {
        const int cameraChunkX = static_cast<int>(std::floor(camX / 16.0f)),
                  cameraChunkZ = static_cast<int>(std::floor(camZ / 16.0f));
        const int cameraSectionY = static_cast<int>(std::floor(camY / 16.0f));
        const bool changedSection =
            caveCam[0] != cameraChunkX || caveCam[1] != cameraSectionY || caveCam[2] != cameraChunkZ;
        if (!changedSection) {
            if (caveGeneration == generation)
                return;
            constexpr double refreshIntervalSeconds = 0.15;
            if (frameSeconds - caveLastRun < refreshIntervalSeconds)
                return;
        }
        caveLastRun = frameSeconds;
        caveEpoch++;

        int minX = INT_MAX, maxX = INT_MIN, minZ = INT_MAX, maxZ = INT_MIN, minSection = INT_MAX,
            maxSection = INT_MIN;
        bool allData = true;
        for (auto& entry : chunks) {
            Chunk& chunk = entry.second;
            chunk.secVis = ~0u;
            if (!chunk.conn.count) {
                allData = false;
                continue;
            }
            minX = std::min(minX, chunk.cx);
            maxX = std::max(maxX, chunk.cx);
            minZ = std::min(minZ, chunk.cz);
            maxZ = std::max(maxZ, chunk.cz);
            minSection = std::min(minSection, chunk.visMin);
            maxSection = std::max(maxSection, chunk.visMin + static_cast<int>(chunk.conn.count) - 1);
        }
        caveGeneration = generation;
        caveCam[0] = cameraChunkX;
        caveCam[1] = cameraSectionY;
        caveCam[2] = cameraChunkZ;
        if (!allData || minX > maxX || minSection > maxSection)
            return;
        minSection = std::min(minSection, cameraSectionY);
        maxSection = std::max(maxSection, cameraSectionY);
        if (cameraChunkX < minX || cameraChunkX > maxX || cameraChunkZ < minZ || cameraChunkZ > maxZ)
            return;
        const int width = maxX - minX + 1, depth = maxZ - minZ + 1, height = maxSection - minSection + 1;
        if (height > 32)
            return;

        caveGrid.assign(static_cast<size_t>(width) * depth, nullptr);
        for (const auto& entry : chunks)
            caveGrid[static_cast<size_t>(entry.second.cz - minZ) * width + (entry.second.cx - minX)] =
                &entry.second;

        const auto reached = caveTraversal.Walk(
            width, depth, height, cameraChunkX - minX, cameraChunkZ - minZ, cameraSectionY - minSection,
            [&](size_t column) {
                const Chunk* chunk = caveGrid[column];
                return chunk ? CaveColumnView{&chunk->conn, static_cast<unsigned>(chunk->visMin - minSection)}
                             : CaveColumnView{};
            });
        for (auto& entry : chunks) {
            Chunk& chunk = entry.second;
            const uint32_t columnMask =
                reached[static_cast<size_t>(chunk.cz - minZ) * width + (chunk.cx - minX)];
            const int shift = chunk.visMin - minSection;
            chunk.secVis = shift >= 0 ? (columnMask >> shift) : (columnMask << -shift);
        }
    }
}
