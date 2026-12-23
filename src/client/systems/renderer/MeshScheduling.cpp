#include "client/systems/renderer/chunk/DirtyMeshColumns.hpp"
#include "world/level/chunk/ViewDistance.hpp"
#include <cstdio>
#include "util/Env.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "util/ThreadPool.hpp"
#include "util/WorkerPriority.hpp"
#include "util/AndroidPerformance.hpp"
#include "util/Platform.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "util/PerformancePolicy.hpp"
#include "client/systems/renderer/gpu/SafeMode.hpp"
#include "client/systems/resources/BedrockSamples.hpp"
#include "util/Resources.hpp"
#include "util/ResourcePaths.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/resources/ServerBlocks.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/ui/Crosshair.hpp"
#include <iostream>
#include "client/systems/renderer/chunk/ChunkMesher.hpp"
#include "util/Paths.hpp"
#include "world/level/lighting/LightRegistry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#include <utility>
#include "util/Log.hpp"

namespace perlin {
    namespace {
        constexpr double kUnattendedBudgetMs = 250.0;
        constexpr double kUnattendedUploadShare = 8.0;
        constexpr int kNearbyColumns = 4;
    }

    void LevelRenderer::UploadFinishedMeshes() {
        // Only transfer newly completed results, never shift the entire deferred
        // queue back into the worker queue every frame.
        {
            std::unique_lock lock(doneMutex, std::try_to_lock);
            if (lock.owns_lock() && !done.empty())
                drainedDone.swap(done);
        }
        for (auto& result : drainedDone)
            pendingUploads.push_back(std::move(result));
        drainedDone.clear();
        // A replacement for a broken block should get the first upload budget,
        // including when the previous mesh was already waiting for upload.
        if (!localBreaks.empty()) {
            const auto next = std::ranges::find_if(pendingUploads, [&](const MeshResult& result) {
                return localBreaks.contains(result.pos);
            });
            if (next != pendingUploads.end())
                std::iter_swap(next, pendingUploads.begin());
        }
        const uint32_t current = generation.load();
        const auto uploadStart = std::chrono::steady_clock::now();
        size_t& uploaded = frameUploads;
        uint64_t& bytes = frameUploadBytes;
        size_t examined = 0;
        // Without a player the limit only bounds the memory of one frame.
        const double share = pace == BuildPace::Smooth ? streamingPacer.Scale() : kUnattendedUploadShare;
        const uint64_t byteBudget =
            std::max<uint64_t>(1ull << 20, static_cast<uint64_t>(static_cast<double>(uploadBytes) * share));
        while (!pendingUploads.empty()) {
            if (examined++ && (examined % 4 == 0) && RemainingMs() <= 0)
                break;
            MeshResult& r = pendingUploads.front();
            // Never remove a replacement job's in-flight marker when an old
            // world/asset generation completes late.
            if (r.generation != current) {
                pendingUploads.pop_front();
                continue;
            }
            const auto key = meshKey.find(r.pos);
            if (!r.mesh || key == meshKey.end() || key->second != r.key ||
                !demandView.Retain(r.pos.x, r.pos.z)) {
                inFlight.erase(r.pos);
                if (key != meshKey.end() && key->second == r.key)
                    meshKey.erase(key);
                DropReuse(&r.pos);
                Recompute(r.pos);
                if (localBreaks.contains(r.pos))
                    queueForce = true;
                pendingUploads.pop_front();
                continue;
            }
            uint64_t meshBytes = r.mesh->Vertices().size() * sizeof(Vertex) + r.mesh->packVertices.size();
            for (int layer = 0; layer < kRenderLayerCount; ++layer)
                meshBytes += r.mesh->Indices(static_cast<RenderLayer>(layer)).size() * sizeof(uint32_t);
            if (!CanUploadMesh(bytes, meshBytes, byteBudget, uploaded))
                break;
            const auto u0 = std::chrono::steady_clock::now();
            // Always admit one valid result to guarantee progress for large meshes.
            if (uploaded) {
                using Ms = std::chrono::duration<double, std::milli>;
                const double remaining = std::min(Ms(maintenanceDeadline - u0).count(),
                                                  uploadBudgetMs - Ms(u0 - uploadStart).count());
                if (!streamingPacer.Fits(meshBytes, remaining))
                    break;
            }
            inFlight.erase(r.pos);
            if (wantKey.contains(r.pos))
                queueForce = true;
            else
                localBreaks.erase(r.pos);
            context.UpdateChunkMesh(r.pos.x, r.pos.z, *r.mesh, r.key);
            shown.insert(r.pos);
            const double elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - u0).count();
            streamingPacer.RecordUpload(meshBytes, elapsed);
            loadProfile.uploaded++;
            loadProfile.uploadMs += elapsed;
            if (r.mesh->Specials().empty())
                specials.erase(r.pos);
            else
                specials[r.pos] = r.mesh->Specials();
            bytes += meshBytes;
            ++uploaded;
            pendingUploads.pop_front();
        }
        if (uploaded)
            uploadedLastFrame = true;
    }

    void LevelRenderer::ResetAll(Level& level) {
        generation++;
        DropReuse(nullptr);
        {
            std::lock_guard lock(doneMutex);
            done.clear();
        }
        pendingUploads.clear();
        info.clear();
        specials.clear();
        shown.clear();
        meshKey.clear();
        wantKey.clear();
        inFlight.clear();
        demandView = {};
        streamingPacer.Reset();
        dirtyDeferred = false;
        farPositions.clear();
        evictionPending = true;
        queue.clear();
        queueHead = 0;
        queueForce = true;
        remeshOutstanding.clear();
        localBreaks.clear();
        level.MarkAllDirty();
    }

    void LevelRenderer::RemeshWaiting() {
        const auto chunks = ServerBlocks::Instance().TakeWaitingChunks();
        if (chunks.empty())
            return;
        MesherInvalidateCaches();
        PosSet targets;

        for (const auto& [cx, cz] : chunks)
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++)
                    targets.insert(ChunkPos{cx + dx, cz + dz});
        for (const auto& [pos, cancelled] : inFlight)
            targets.insert(pos);
        for (const ChunkPos& pos : targets) {

            if (meshKey.erase(pos))
                remeshOutstanding.insert(pos);
            Recompute(pos);
        }
    }

    bool LevelRenderer::AssetsBusy() const {
        return (uploadedTiles > 0 && !atlasUploaded) || assetsStale || assetJob.valid() ||
               serverPackReloadPending || BlockLibrary::CustomBuildTotal() > 0;
    }

    LevelRenderer::LoadStatus LevelRenderer::AssetStatus() const {
        LoadStatus s;
        const int total = BlockLibrary::CustomBuildTotal();
        if (total > 0) {
            const int done = std::min(BlockLibrary::CustomBuildDone(), total);
            s.message = "Building the server's custom blocks";
            s.detail = std::to_string(done) + " / " + std::to_string(total);
            s.progress = static_cast<float>(done) / static_cast<float>(total);
        } else if (serverPackReloadPending) {
            s.message = "Loading the server's resource packs";
        } else if (assetJob.valid() || assetsStale) {
            s.message = "Preparing block textures and models";
        } else if (!atlasUploaded) {
            s.message = "Uploading textures";
            if (blocks->TilesLoaded() > 0)
                s.progress = static_cast<float>(uploadedTiles) / blocks->TilesLoaded();
        }
        return s;
    }

    bool LevelRenderer::ServerBlocksSettled() {
        if (ServerBlocks::Instance().Pending() || ServerBlocks::Instance().HasWaiting())
            return false;
        for (auto it = remeshOutstanding.begin(); it != remeshOutstanding.end();) {
            if (inFlight.contains(*it) || wantKey.contains(*it))
                ++it;
            else
                it = remeshOutstanding.erase(it);
        }
        return remeshOutstanding.empty();
    }

    bool LevelRenderer::UnderCamera(const ChunkPos& pos) const {
        constexpr float reach = 8.5f;
        return std::abs(static_cast<float>(pos.x) * 16.0f + 8.0f - viewX) <= reach &&
               std::abs(static_cast<float>(pos.z) * 16.0f + 8.0f - viewZ) <= reach;
    }

    void LevelRenderer::Recompute(const ChunkPos& pos) {
        const auto self = info.find(pos);
        if (self == info.end() || !demandView.Contains(pos.x, pos.z)) {
            wantKey.erase(pos);
            return;
        }
        MeshRequest request;
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                if (dx == 0 && dz == 0)
                    request.Include(self->second.version + 1);
                else if (const auto n = info.find(ChunkPos{pos.x + dx, pos.z + dz}); n != info.end())
                    request.Neighbor(n->second.borderVersion, n->second.streaming, n->second.firstSeen);
                else
                    request.Missing(self->second.readyAt);
            }
        request.Finish(self->second.streaming, self->second.firstSeen);
        // A load ends when the columns under the camera are drawn. Mesh those with the neighbours that
        // have arrived; the others rebuild them later as usual.
        const bool awaited = fastBuild && !self->second.streaming && UnderCamera(pos) && !shown.contains(pos);
        if (awaited || localBreaks.contains(pos))
            request.earliest = 0;
        const auto built = meshKey.find(pos);
        if (built != meshKey.end() && built->second == request.key) {
            wantKey.erase(pos);
            if (!inFlight.contains(pos))
                localBreaks.erase(pos);
        } else {
            const auto [it, added] = wantKey.try_emplace(pos, request);
            if (!added && it->second.key == request.key && it->second.earliest == request.earliest)
                return;
            if (!added)
                it->second = request;
            queueForce = true;
        }
    }

    void LevelRenderer::ApplyDirty(Level& level) {
        drained.clear();
        // A queued writer may hold up every new reader. Retry after uploads
        // instead of switching to a blocking read after a run of busy frames.
        const bool unattended = pace != BuildPace::Smooth;
        const size_t limit = unattended ? 4096 : RemainingMs() < 0.5 ? 32 : 96;
        drained.reserve(limit);
        dirtyDeferred = !level.DrainDirty(drained, unattended, limit);
        if (dirtyDeferred)
            return;
        if (drained.empty())
            return;
        touchedPositions.clear();
        static thread_local DirtyMeshColumns dirtyColumns;
        const bool dense =
            drained.size() >= 32 && dirtyColumns.Reset(demandView.x, demandView.z, demandView.radius);
        if (!dense) {
            const size_t width = static_cast<size_t>(2 * std::max(demandView.radius, 0) + 7);
            touchedPositions.reserve(std::min(drained.size(), width * width) * 9);
        }
        for (const DirtyChunk& d : drained) {
            if (d.exists) {
                // Discard work started before the break. Let subsequent rebuilds
                // reach the screen even if mining continues faster than meshing.
                if (d.localBreak && demandView.Contains(d.pos.x, d.pos.z) &&
                    localBreaks.insert(d.pos).second && inFlight.contains(d.pos))
                    meshKey.erase(d.pos);
                auto [it, added] = info.try_emplace(d.pos);
                auto& old = it->second;
                // A column depends only on its neighbors' border versions and
                // streaming state. Interior edits invalidate its own mesh alone,
                // until lighting reports that they changed the border's light.
                const bool interior = !added && old.borderVersion == d.borderVersion &&
                                      old.streaming == d.streaming && old.firstSeen == d.firstSeen;
                old = {d.version, d.borderVersion, d.streaming, d.firstSeen, d.readyAt};
                if (interior) {
                    if (demandView.Contains(d.pos.x, d.pos.z)) {
                        if (dense)
                            dirtyColumns.Add(d.pos.x, d.pos.z);
                        else
                            touchedPositions.push_back(d.pos);
                    }
                    continue;
                }
            } else {
                localBreaks.erase(d.pos);
                info.erase(d.pos);
                specials.erase(d.pos);
                meshKey.erase(d.pos);
                // keepVisible invalidation deliberately clears meshKey, not shown.
                if (shown.contains(d.pos))
                    context.RemoveChunkMesh(d.pos.x, d.pos.z);
                if (const auto job = inFlight.find(d.pos); job != inFlight.end())
                    job->second->store(true, std::memory_order_relaxed);
                DropReuse(&d.pos);
                wantKey.erase(d.pos);
                shown.erase(d.pos);
            }
            if (!demandView.NearBoundary(d.pos.x, d.pos.z))
                continue;
            if (dense) {
                dirtyColumns.AddNeighborhood(d.pos.x, d.pos.z);
            } else {
                VisitDirtyNeighbors(d.pos.x, d.pos.z, [&](int x, int z) {
                    touchedPositions.push_back({x, z});
                });
            }
        }
        if (dense) {
            dirtyColumns.VisitColumns([&](int x, int z) {
                Recompute({x, z});
            });
            return;
        }
        // Batch dirty notifications in reusable contiguous storage. No node
        // allocation per neighbour, and every column is recomputed once.
        std::sort(touchedPositions.begin(), touchedPositions.end(), [](const ChunkPos& a, const ChunkPos& b) {
            return a.x != b.x ? a.x < b.x : a.z < b.z;
        });
        touchedPositions.erase(std::unique(touchedPositions.begin(), touchedPositions.end()),
                               touchedPositions.end());
        for (const ChunkPos& pos : touchedPositions)
            Recompute(pos);
    }

    void LevelRenderer::RefreshMeshDemand() {
        const MeshDemandView next{viewChunkX, viewChunkZ, EffectiveDistance()};
        if (next == demandView)
            return;
        const MeshDemandView previous = demandView;
        demandView = next;
        evictionPending = true;
        // Retained network columns are not pending mesh work. A one-column
        // camera movement only visits the newly admitted row spans.
        std::erase_if(localBreaks, [&](const ChunkPos& pos) {
            return !next.Contains(pos.x, pos.z);
        });
        std::erase_if(wantKey, [&](const auto& e) {
            return !next.Contains(e.first.x, e.first.z);
        });
        if (!info.empty()) {
            const size_t width = static_cast<size_t>(2 * next.radius + 3);
            if (info.size() < width) {
                for (const auto& [pos, ignored] : info)
                    if (next.Contains(pos.x, pos.z) && !previous.Contains(pos.x, pos.z))
                        Recompute(pos);
            } else
                next.VisitEntering(previous, [&](int x, int z) {
                    Recompute({x, z});
                });
        }
        queueForce = true;
        if (previous.radius > next.radius) {
            for (const auto& [pos, cancelled] : inFlight) {
                if (!next.Contains(pos.x, pos.z)) {
                    cancelled->store(true, std::memory_order_relaxed);
                    meshKey.erase(pos);
                }
            }
            queue.clear();
            queueHead = 0;
            EvictFarMeshes(true);
            // A large RD session can leave tens of thousands of now-empty
            // hash buckets and queue slots. Reclaim only substantial excess on
            // contractions; don't rehash during ordinary camera movement.
            const auto trimMap = [](auto& map) {
                if (map.bucket_count() > std::max<size_t>(4096, map.size() * 4))
                    map.rehash(0);
            };
            trimMap(wantKey);
            trimMap(meshKey);
            trimMap(shown);
            trimMap(specials);
            trimMap(remeshOutstanding);
            if (queue.capacity() > std::max<size_t>(4096, wantKey.size() * 4))
                decltype(queue)().swap(queue);
            farPositions.clear();
            if (farPositions.capacity() > std::max<size_t>(4096, shown.size() * 4))
                decltype(farPositions)().swap(farPositions);
            DropReuse(nullptr);
            meshObjects->ClearIdle();
            context.TrimChunkCaches();
        }
    }

    void LevelRenderer::EvictFarMeshes(bool force) {
        // A teleport can strand thousands of meshes. Collect once, then
        // distribute removals across frames. Explicit RD reductions still
        // drain immediately before trimming the arena.
        if (force || farPositions.empty()) {
            if (!force && !evictionPending)
                return;
            const auto now = std::chrono::steady_clock::now();
            if (!force && now - lastEvict < std::chrono::milliseconds(750))
                return;
            lastEvict = now;
            evictionPending = false;
            farPositions.clear();
            for (const ChunkPos& pos : shown)
                if (!demandView.Retain(pos.x, pos.z))
                    farPositions.push_back(pos);
            for (const auto& [pos, key] : meshKey)
                if (!demandView.Retain(pos.x, pos.z) && !shown.contains(pos))
                    farPositions.push_back(pos);
        }
        size_t examined = 0;
        while (!farPositions.empty()) {
            if (!force && (examined >= 64 || (examined && examined % 8 == 0 && RemainingMs() <= 0)))
                break;
            ++examined;
            const ChunkPos pos = farPositions.back();
            farPositions.pop_back();
            // The camera may have returned while an eviction was queued.
            if (demandView.Retain(pos.x, pos.z))
                continue;
            if (const auto job = inFlight.find(pos); job != inFlight.end())
                job->second->store(true, std::memory_order_relaxed);
            meshKey.erase(pos);
            specials.erase(pos);
            if (shown.erase(pos))
                context.RemoveChunkMesh(pos.x, pos.z);
            wantKey.erase(pos);
            remeshOutstanding.erase(pos);
            DropReuse(&pos);
        }
        // Every removed position was outside demand. Existing priorities
        // remain valid and Schedule already checks each pending key again.
    }

    void LevelRenderer::RebuildQueue(float camX, float camZ, const Frustum& frustum, uint64_t now) {
        const auto t0 = std::chrono::steady_clock::now();
        queue.clear();
        queueHead = 0;
        const int meshRadius = EffectiveDistance();
        queueRadius = meshRadius;
        const int camChunkX = static_cast<int>(std::floor(camX / 16.0f)),
                  camChunkZ = static_cast<int>(std::floor(camZ / 16.0f));
        queueCamX = camChunkX;
        queueCamZ = camChunkZ;
        queueWakeMs = std::numeric_limits<uint64_t>::max();
        bool hasInFlight = false;
        for (const auto& [pos, request] : wantKey) {
            // Keep the same one-column prefetch ring Java uses for tracking.
            if (!InJavaViewDistance(camChunkX, camChunkZ, pos.x, pos.z, meshRadius, 2))
                continue;
            if (!request.Ready(now)) {
                queueWakeMs = std::min(queueWakeMs, request.earliest);
                continue;
            }
            if (inFlight.contains(pos)) {
                hasInFlight = true;
                continue;
            }
            const float dx = pos.x * 16.0f + 8.0f - camX;
            const float dz = pos.z * 16.0f + 8.0f - camZ;
            const float d = dx * dx + dz * dz;
            const float x0 = pos.x * 16.0f, z0 = pos.z * 16.0f;
            const bool visible =
                frustum.Visible(x0, static_cast<float>(Chunk::MIN_Y), z0, x0 + 16.0f,
                                static_cast<float>(Chunk::MIN_Y + Chunk::HEIGHT), z0 + 16.0f);
            const float priority = localBreaks.contains(pos) ? -1.0f : visible ? d : d + 1e9f;
            queue.push_back({priority, d, pos, request.key});
        }
        // Sleep only when every pending column is waiting on time. A dirty
        // notification or view change always overrides this deadline.
        if (!queue.empty() || hasInFlight)
            queueWakeMs = 0;
        // Select the best ready jobs only after visibility/ready filtering.
        // Sorting thousands of entries that cannot be submitted this frame
        // wastes CPU and can push visible chunks out of the retained window.
        const size_t queueLimit = std::max<size_t>(128, maxInFlight * 16);
        SelectMeshQueue(queue, queueLimit, [](const Pending& a, const Pending& b) {
            return a.distance < b.distance;
        });
        queueBuilt = t0;
        queueForce = false;
        loadProfile.rebuilds++;
        loadProfile.rebuildMs +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }

    void LevelRenderer::Schedule(Level& level, float camX, float camZ, const Frustum& frustum) {
        if (wantKey.empty() || !AssetsCurrent()) {
            queue.clear();
            queueHead = 0;
            return;
        }
        const bool async = atlasUploaded && blocks->Complete() && biomeTints->Ready();
        size_t freeSlots = async ? (maxInFlight > inFlight.size() ? maxInFlight - inFlight.size() : 0) : 64;
        bool urgentOnly = false;
        if (!freeSlots && async) {
            if (localBreaks.empty() && (++urgentTick & 3) != 0)
                return;
            const size_t urgentLimit = maxInFlight + 3;
            if (inFlight.size() >= urgentLimit)
                return;
            freeSlots = urgentLimit - inFlight.size();
            urgentOnly = true;
        }

        if (async) {
            freeSlots = std::min(freeSlots, meshPool->TryAvailable());
            if (!freeSlots)
                return;
        }
        const auto tnow = std::chrono::steady_clock::now();
        const double sinceBuild = std::chrono::duration<double, std::milli>(tnow - queueBuilt).count();
        const bool drained = queueHead >= queue.size();
        const int camChunkX = static_cast<int>(std::floor(camX / 16.0f)),
                  camChunkZ = static_cast<int>(std::floor(camZ / 16.0f));
        const bool moved = camChunkX != queueCamX || camChunkZ != queueCamZ;
        // Meshes wait a moment for neighbours that may still arrive. An export holds the replay at one
        // instant, so once a pass brings no chunk change there is nothing left to wait for.
        const bool settled = pace == BuildPace::Export && !dirtyDeferred && this->drained.empty();
        const uint64_t nowMs = settled ? std::numeric_limits<uint64_t>::max() : Level::NowMs();
        if (drained && !queueForce && !moved && nowMs < queueWakeMs)
            return;
        const bool waking = drained && queueWakeMs && nowMs >= queueWakeMs;
        const bool smallQueue = wantKey.size() < 4096;
        if (waking || queueRadius != EffectiveDistance() ||
            (queueForce && (smallQueue || !localBreaks.empty() || sinceBuild > 40.0)) ||
            (drained && sinceBuild > (smallQueue ? 0.0 : 25.0)) ||
            (moved && sinceBuild > (smallQueue ? 0.0 : 120.0)) || sinceBuild > (smallQueue ? 60.0 : 250.0)) {
            if (urgentOnly && wantKey.size() > 128 && !HasUrgentMesh(camChunkX, camChunkZ, [&](int x, int z) {
                    const ChunkPos pos{x, z};
                    const auto w = wantKey.find(pos);
                    return w != wantKey.end() && w->second.Ready(nowMs) && !inFlight.contains(pos);
                }))
                return;
            RebuildQueue(camX, camZ, frustum, nowMs);
        }
        if (queueHead >= queue.size())
            return;

        if (!async) {
            const auto waitNow = std::chrono::steady_clock::now();
            if (firstWaitAt.time_since_epoch().count() == 0)
                firstWaitAt = waitNow;
            if (waitNow - firstWaitAt < std::chrono::seconds(20))
                return;
            const auto start = std::chrono::steady_clock::now();
            size_t taken = 0;
            while (queueHead < queue.size() && taken < freeSlots) {
                if (taken && (RemainingMs() <= 0 ||
                              std::chrono::steady_clock::now() - start > std::chrono::milliseconds(6)))
                    break;
                const Pending job = queue[queueHead++];
                const auto w = wantKey.find(job.pos);
                if (w == wantKey.end() || w->second.key != job.key || !w->second.Ready(nowMs) ||
                    !demandView.Contains(job.pos.x, job.pos.z))
                    continue;
                taken++;
                localBreaks.erase(job.pos);
                meshKey[job.pos] = job.key;
                wantKey.erase(job.pos);
                Tessellator mesh;
                mesh.Begin();
                BuildChunkMesh(level, job.pos, mesh, blocks.get(), biomeTints.get(), nullptr,
                               terrainLighting);
                mesh.End();
                context.UpdateChunkMesh(job.pos.x, job.pos.z, mesh, job.key);
                shown.insert(job.pos);
            }
            return;
        }

        // A custom block build is waiting for the workers to finish with the
        // live library; do not hand them new work until it has run.
        if (customBuildDraining)
            return;
        size_t admitted = 0;
        // Publish a few jobs at a time: workers can start immediately while
        // the render thread prepares the next group of snapshots.
        std::array<ThreadPool::Job, 4> batch{};
        size_t batchCount = 0;
        const auto submit = [&] {
            meshPool->SubmitBatch(std::span(batch).first(batchCount));
            batchCount = 0;
        };
        while (freeSlots > 0 && queueHead < queue.size()) {
            if (admitted && RemainingMs() <= 0)
                break;
            const Pending job = queue[queueHead];
            if (urgentOnly && job.raw > 1600.0f) {
                break;
            }
            queueHead++;
            const auto w = wantKey.find(job.pos);
            if (w == wantKey.end() || w->second.key != job.key || !w->second.Ready(nowMs) ||
                inFlight.contains(job.pos) || !demandView.Contains(job.pos.x, job.pos.z))
                continue;
            freeSlots--;
            ++admitted;
            const bool remesh = meshKey.contains(job.pos);
            meshKey[job.pos] = job.key;
            wantKey.erase(w);
            auto cancelled = std::make_shared<std::atomic_bool>(false);
            inFlight.emplace(job.pos, cancelled);
            loadProfile.submitted++;

            const uint32_t gen = generation.load();
            Level* target = &level;
            meshJobsOutstanding->fetch_add(1, std::memory_order_acq_rel);
            std::shared_ptr<void> jobToken(nullptr, [counter = meshJobsOutstanding](void*) {
                counter->fetch_sub(1, std::memory_order_acq_rel);
            });

            batch[batchCount++] = {
                [this, target, job, gen, remesh, cancelled, prioritize = fastBuild, lib = blocks,
                 tints = biomeTints, lighting = terrainLighting, jobToken = std::move(jobToken)] {
                    const auto obsolete = [&] {
                        return stopping || generation.load() != gen;
                    };
                    const auto cancel = [&] {
                        if (obsolete())
                            return true;
                        if (!cancelled->load(std::memory_order_relaxed))
                            return false;
                        std::lock_guard lock(doneMutex);
                        if (!obsolete())
                            done.push_back({job.pos, job.key, gen, {}});
                        return true;
                    };
                    if (cancel())
                        return;
                    const NormalPriorityScope priority(prioritize);
                    auto mesh = meshObjects->Acquire();
                    std::shared_ptr<MeshReuse> reuse = remesh && reuseColumns ? TakeReuse(job.pos) : nullptr;
                    if (reuse)
                        reuse->generation = gen;
                    const auto t0 = std::chrono::steady_clock::now();
                    mesh->Begin();
                    BuildChunkMesh(*target, job.pos, *mesh, lib.get(), tints.get(), reuse.get(), lighting);
                    if (cancel())
                        return;
                    mesh->End(true);
                    mesh->ComputeBounds();
                    context.PrepareChunkMesh(*mesh);
                    if (cancel())
                        return;
                    if (reuse && generation.load() == gen) {
                        reuse->mesh = mesh;
                        KeepReuse(job.pos, std::move(reuse));
                    }
                    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                                        std::chrono::steady_clock::now() - t0)
                                        .count();
                    const long long ms = us / 1000;
                    probeJobs++;
                    probeJobUs += static_cast<uint64_t>(us);
                    if (remesh)
                        probeRemesh++;
                    if (ms > 60 && diagnostics::Profile().enabled)
                        std::printf("[perf] slow chunk mesh (%d,%d): %lld ms, %zu vertices\n", job.pos.x,
                                    job.pos.z, ms, mesh->Vertices().size());
                    std::lock_guard lock(doneMutex);
                    if (generation.load() == gen && !stopping)
                        done.push_back({job.pos, job.key, gen, std::move(mesh)});
                },
                job.raw <= 1600.0f};
            if (batchCount == batch.size())
                submit();
        }
        submit();
    }

    void LevelRenderer::PrintLoadProfile() const {
        std::printf(
            "[loadprof] submitted %zu, uploaded %zu (%.3f ms each), queue rebuilds %zu (%.3f ms each)\n",
            loadProfile.submitted, loadProfile.uploaded,
            loadProfile.uploadMs / std::max<size_t>(1, loadProfile.uploaded), loadProfile.rebuilds,
            loadProfile.rebuildMs / std::max<size_t>(1, loadProfile.rebuilds));
    }

    double LevelRenderer::RemainingMs() const {
        return std::chrono::duration<double, std::milli>(maintenanceDeadline -
                                                         std::chrono::steady_clock::now())
            .count();
    }

    void LevelRenderer::FillProbe(int radius, float camX, float camZ) {
        const auto now = std::chrono::steady_clock::now();
        const int ccx = static_cast<int>(std::floor(camX / 16.0f)),
                  ccz = static_cast<int>(std::floor(camZ / 16.0f));
        if (info.empty() || probe.start.time_since_epoch().count() == 0 ||
            std::max(std::abs(ccx - probe.cx), std::abs(ccz - probe.cz)) > radius) {
            probe = {};
            probe.start = now;
            probe.cx = ccx;
            probe.cz = ccz;
        }
        int total = 0, visible = 0, settled = 0;
        for (int dz = -radius; dz <= radius; dz++)
            for (int dx = -radius; dx <= radius; dx++) {
                if (!InJavaViewDistance(0, 0, dx, dz, radius))
                    continue;
                const ChunkPos p{ccx + dx, ccz + dz};
                total++;
                if (!shown.contains(p))
                    continue;
                visible++;
                if (!wantKey.contains(p) && !inFlight.contains(p))
                    settled++;
            }
        const double ms = std::chrono::duration<double, std::milli>(now - probe.start).count();
        if (!probe.visibleMs && visible == total)
            probe.visibleMs = ms;
        if (!probe.settledMs && settled == total) {
            probe.settledMs = ms;
            std::printf("[fill] r=%d %d columns: all visible %.0f ms, all settled %.0f ms%s\n", radius, total,
                        probe.visibleMs, probe.settledMs, probe.remesh ? " (remesh)" : "");
            std::fflush(stdout);
            static int rounds =
                PERLIN_ENV("PERLIN_FILL_REMESH") ? std::atoi(PERLIN_ENV("PERLIN_FILL_REMESH")) : 0;
            if (rounds > 0) {
                rounds--;
                InvalidateMeshes();
                probe.start = std::chrono::steady_clock::now();
                probe.visibleMs = probe.settledMs = probe.lastLogMs = 0;
                probe.remesh = true;
            }
        }
        if (!probe.settledMs && ms - probe.lastLogMs >= 500.0) {
            probe.lastLogMs = ms;
            size_t finished = 0;
            {
                std::lock_guard lock(doneMutex);
                finished = done.size() + pendingUploads.size();
            }
            const uint64_t jobs = probeJobs.load();
            int unknown = 0, streaming = 0, gapWait = 0, nbrStreaming = 0;
            const uint64_t nowMs = Level::NowMs();
            for (int dz = -radius; dz <= radius; dz++)
                for (int dx = -radius; dx <= radius; dx++) {
                    const ChunkPos p{ccx + dx, ccz + dz};
                    if (!InJavaViewDistance(0, 0, dx, dz, radius) || shown.contains(p) ||
                        inFlight.contains(p))
                        continue;
                    const auto self = info.find(p);
                    if (self == info.end()) {
                        unknown++;
                        continue;
                    }
                    if (self->second.streaming) {
                        streaming++;
                        continue;
                    }
                    for (int ny = -1; ny <= 1; ny++)
                        for (int nx = -1; nx <= 1; nx++) {
                            const auto n = info.find(ChunkPos{p.x + nx, p.z + ny});
                            if (n == info.end() && nowMs - self->second.readyAt < 80) {
                                gapWait++;
                                nx = ny = 2;
                            } else if (n != info.end() && n->second.streaming &&
                                       nowMs - n->second.firstSeen < 400) {
                                nbrStreaming++;
                                nx = ny = 2;
                            }
                        }
                }
            std::printf(
                "[fill] %.0f ms: visible %d/%d settled %d known %zu want %zu inflight %zu done %zu scale %.2f "
                "jobs %llu remesh %llu avg %.1f ms | hidden: unknown %d streaming %d gap %d nbr %d\n",
                ms, visible, total, settled, info.size(), wantKey.size(), inFlight.size(), finished, 1.0,
                static_cast<unsigned long long>(jobs), static_cast<unsigned long long>(probeRemesh.load()),
                jobs ? static_cast<double>(probeJobUs.load()) / 1000.0 / static_cast<double>(jobs) : 0.0,
                unknown, streaming, gapWait, nbrStreaming);
            std::fflush(stdout);
        }
    }

    void LevelRenderer::Update(Level* level, float camX, float camZ, const Frustum& frustum,
                               Dimension dimension) {
        if (!level)
            return;
        TerrainLighting desiredLighting = TerrainLighting::Java;
        if (!options.BedrockLighting())
            desiredLighting = options.BedrockRendering() ? TerrainLighting::BedrockStyleJavaLighting
                                                         : TerrainLighting::Java;
        else if (options.BedrockRendering())
            desiredLighting = dimension == Dimension::Nether ? TerrainLighting::BedrockStyleNether
                                                             : TerrainLighting::BedrockStyle;
        else
            desiredLighting =
                dimension == Dimension::Nether ? TerrainLighting::BedrockNether : TerrainLighting::Bedrock;
        if (desiredLighting != terrainLighting) {
            terrainLighting = desiredLighting;
            InvalidateMeshes(true);
        }
        if (const uint64_t format = context.MeshFormatEpoch(); format != meshFormatSeen) {
            meshFormatSeen = format;
            InvalidateMeshes();
        }
        if (const uint64_t remap = MesherBlockRemapEpoch(); remap != remapSeen) {
            remapSeen = remap;
            InvalidateMeshes(true);
        }
        if (const uint64_t lighting = lightRegistry.PluginEpoch(); lighting != pluginLightingSeen) {
            pluginLightingSeen = lighting;
            InvalidateMeshes(true);
        }
        if (options.cullInnerLeaves != cullLeavesApplied) {
            cullLeavesApplied = options.cullInnerLeaves;
            MesherSetCullInnerLeaves(cullLeavesApplied);
            InvalidateMeshes(true);
        }
        {
            const auto now = std::chrono::steady_clock::now();
            if (lastUpdate.time_since_epoch().count() != 0) {
                const double dt = std::chrono::duration<double, std::milli>(now - lastUpdate).count();
                if (pace == BuildPace::Smooth) {
                    if (dt > 0 && dt < 250)
                        frameEma = frameEma * 0.9 + dt * 0.1;
                    streamingPacer.Observe(dt, uploadedLastFrame, !pendingUploads.empty());
                }
            }
            uploadedLastFrame = false;
            frameUploads = 0;
            frameUploadBytes = 0;
            lastUpdate = now;
            static const double scale = [] {
                const char* v = PERLIN_ENV("PERLIN_WORLD_BUDGET");
                return v ? std::clamp(std::atof(v), 0.02, 0.5) : 0.12;
            }();
            const bool smooth = pace == BuildPace::Smooth;
            const double budget =
                smooth ? MeshMaintenanceMs(frameEma, options.EffectiveFpsCap(), scale) : kUnattendedBudgetMs;
            maintenanceDeadline = now + std::chrono::microseconds(static_cast<int64_t>(budget * 1000.0));
            uploadBudgetMs = smooth ? std::max(0.20, budget * 0.65 * streamingPacer.Scale()) : budget;
        }

        viewX = camX;
        viewZ = camZ;
        viewChunkX = static_cast<int>(std::floor(camX / 16.0f));
        viewChunkZ = static_cast<int>(std::floor(camZ / 16.0f));
        if (level != lastLevel || level->clearCounter.load() != lastClear) {
            lastLevel = level;
            lastClear = level->clearCounter.load();
            ResetAll(*level);
            context.ClearChunkMeshes();
        }
        {
            frame::ProfileScope stage(frame::Profiler::MeshDemand);
            RefreshMeshDemand();
            ApplyDirty(*level);
        }
        {
            frame::ProfileScope stage(frame::Profiler::MeshUpload);
            UploadFinishedMeshes();
        }
        EvictFarMeshes();
        if (dirtyDeferred) {
            frame::ProfileScope stage(frame::Profiler::MeshDemand);
            ApplyDirty(*level);
        }
        if (static const int probeRadius =
                PERLIN_ENV("PERLIN_FILL_PROBE") ? std::atoi(PERLIN_ENV("PERLIN_FILL_PROBE")) : 0;
            probeRadius > 0)
            FillProbe(probeRadius, camX, camZ);
        frame::ProfileScope stage(frame::Profiler::MeshSchedule);
        Schedule(*level, camX, camZ, frustum);
        // Drawing an unfinished video frame costs more than finishing its terrain first.
        while (pace == BuildPace::Export && !inFlight.empty() && pendingUploads.empty() &&
               RemainingMs() > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            UploadFinishedMeshes();
            ApplyDirty(*level);
            Schedule(*level, camX, camZ, frustum);
        }
    }

    LevelRenderer::NearbyTerrain LevelRenderer::TerrainNear(const Level& level, float camX,
                                                            float camZ) const {
        const int cx = static_cast<int>(std::floor(camX / 16.0f)),
                  cz = static_cast<int>(std::floor(camZ / 16.0f));
        const int radius = std::min(kNearbyColumns, EffectiveDistance());
        for (int z = cz - radius - 1; z <= cz + radius + 1; ++z)
            for (int x = cx - radius - 1; x <= cx + radius + 1; ++x)
                if (InJavaViewDistance(cx, cz, x, z, radius) && level.ColumnReady(x, z) &&
                    !HasUploadedChunk(level, {x, z}))
                    return NearbyTerrain::Building;
        const bool inView = std::ranges::any_of(shown, [&](const ChunkPos& pos) {
            return InJavaViewDistance(cx, cz, pos.x, pos.z, EffectiveDistance());
        });
        return inView ? NearbyTerrain::Drawn : NearbyTerrain::Missing;
    }

    void LevelRenderer::CollectSpecials(float camX, float camZ, float range,
                                        std::vector<SpecialBlock>& out) const {
        if (specials.empty())
            return;
        const int reach = static_cast<int>(std::ceil(range / 16.0f)) + 1;
        const int cx = static_cast<int>(std::floor(camX / 16.0f)),
                  cz = static_cast<int>(std::floor(camZ / 16.0f));
        for (int dz = -reach; dz <= reach; dz++)
            for (int dx = -reach; dx <= reach; dx++) {
                const auto it = specials.find(ChunkPos{cx + dx, cz + dz});
                if (it != specials.end())
                    out.insert(out.end(), it->second.begin(), it->second.end());
            }
    }

    void LevelRenderer::Render(const Frustum& frustum, float camX, float camZ) {
        context.SetChunkCullRadius(EffectiveDistance());
        context.DrawChunkMeshes(frustum, camX, camZ);
    }

    std::shared_ptr<MeshReuse> LevelRenderer::TakeReuse(const ChunkPos& pos) {
        std::lock_guard lock(reuseMutex);
        for (auto it = reuseCache.begin(); it != reuseCache.end(); ++it)
            if (it->first == pos) {
                std::shared_ptr<MeshReuse> found = std::move(it->second);
                reuseBytes -= ReuseBytes(*found);
                reuseCache.erase(it);
                return found;
            }
        return std::make_shared<MeshReuse>();
    }

    size_t LevelRenderer::ReuseBytes(const MeshReuse& r) {
        return sizeof(r) + (r.mesh ? r.mesh->RetainedBytes() : 0) +
               (r.cells.capacity() + r.liquid.capacity()) * sizeof(uint16_t) + r.biome.capacity() +
               r.light.capacity();
    }

    void LevelRenderer::KeepReuse(const ChunkPos& pos, std::shared_ptr<MeshReuse> reuse) {
        // Evicted meshes can release megabytes and return objects to a
        // second pool. Destroy them after releasing the cache mutex.
        static thread_local std::vector<std::shared_ptr<MeshReuse>> retired;
        std::unique_lock lock(reuseMutex);
        if (reuse->generation != generation.load() || !reuseColumns)
            return;
        const size_t bytes = ReuseBytes(*reuse);
        if (bytes > reuseBudget)
            return;
        for (auto it = reuseCache.begin(); it != reuseCache.end(); ++it) {
            if (it->first == pos) {
                reuseBytes -= ReuseBytes(*it->second);
                retired.push_back(std::move(it->second));
                reuseCache.erase(it);
                break;
            }
        }
        while (!reuseCache.empty() &&
               (reuseCache.size() >= reuseColumns || bytes > reuseBudget - reuseBytes)) {
            reuseBytes -= ReuseBytes(*reuseCache.back().second);
            retired.push_back(std::move(reuseCache.back().second));
            reuseCache.pop_back();
        }
        reuseCache.insert(reuseCache.begin(), {pos, std::move(reuse)});
        reuseBytes += bytes;
        lock.unlock();
        retired.clear();
    }

    void LevelRenderer::DropReuse(const ChunkPos* pos) {
        std::shared_ptr<MeshReuse> removed;
        decltype(reuseCache) all;
        std::lock_guard lock(reuseMutex);
        if (!pos) {
            all.swap(reuseCache);
            reuseBytes = 0;
        } else {
            for (auto it = reuseCache.begin(); it != reuseCache.end(); ++it)
                if (it->first == *pos) {
                    removed = std::move(it->second);
                    reuseBytes -= ReuseBytes(*removed);
                    reuseCache.erase(it);
                    break;
                }
        }
    }

    void LevelRenderer::BenchmarkMeshing(Level& level, int rounds) {
        const auto start = std::chrono::steady_clock::now();
        size_t quads = 0;
        for (int r = 0; r < rounds; r++)
            for (const auto& entry : meshKey) {
                Tessellator mesh;
                mesh.Begin();
                BuildChunkMesh(level, entry.first, mesh, blocks.get(), biomeTints.get(), nullptr,
                               terrainLighting);
                mesh.End();
                quads += mesh.Vertices().size();
            }
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::printf("[meshbench] %d rounds x %zu chunks: %.1f ms total, %.3f ms/chunk, %zu vertices\n",
                    rounds, meshKey.size(), ms,
                    ms / std::max<size_t>(1, static_cast<size_t>(rounds) * meshKey.size()), quads);
    }

    void LevelRenderer::TickAnimation(uint64_t step) {
        if (!atlasUploaded)
            return;
        blocks->PollAnimation(step, [&](int tile, const uint8_t* rgba) {
            context.UpdateAtlasRegion(tile, rgba);
        });
    }
}
