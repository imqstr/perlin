// A CPU-only companion to the in-game scene tests. Generate Bedrock terrain
// with Perlite, then measure the client without timing world generation as FPS.
#include "client/systems/renderer/chunk/SectionConnectivity.hpp"
#include "client/systems/renderer/gpu/terrain/CaveTraversal.hpp"
#include "world/level/Level.hpp"
#include "world/level/chunk/ViewDistance.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <atomic>
#include "Samples.hpp"

int main() {
    using namespace scene_test;
    using namespace perlin;
    using namespace perlin::server;
    const int r = Setting("PERLIN_SCENE_TEST_DISTANCE", 64, 2, 96);
    const int workers =
        Setting("PERLIN_SCENE_TEST_WORKERS",
                static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 8u)), 1, 32);
    const int steps = Setting("PERLIN_SCENE_TEST_STEPS", 120, 1, 10000);
    const int decorate = Setting("PERLIN_SCENE_TEST_DECORATE", std::min(r - 2, 8), 0, std::min(16, r - 2));
    const int w = 2 * r + 1;
    const auto index = [w, r](int x, int z) {
        return static_cast<size_t>((z + r) * w + x + r);
    };
    ServerConfig cfg;
    cfg.seed = Setting("PERLIN_SCENE_TEST_SEED", 8675309, 0, 2147483647);
    std::string error;
    const std::string data = SCENE_PERLITE_DATA;
    if (!BlockCatalog::Instance().Load(data + "/blocks/block_states.json", data + "/blocks/block_destroy.tsv",
                                       error, data + "/items/extra_items.txt")) {
        std::fprintf(stderr, "Block catalog error: %s\n", error.c_str());
        return 1;
    }
    auto backend = bedrock::OverworldBackend::Create(cfg, error);
    if (!backend) {
        std::fprintf(stderr, "Terrain generator error: %s\n", error.c_str());
        return 1;
    }
    std::vector<perlin::server::ChunkPos> positions;
    for (int z = -r; z <= r; ++z)
        for (int x = -r; x <= r; ++x)
            if (InJavaViewDistance(0, 0, x, z, r))
                positions.push_back({x, z});
    std::vector<ChunkColumn> columns(w * w);
    std::printf("generator=%s seed=%llu rd=%d chunks=%zu workers=%d\n", backend->Name(),
                static_cast<unsigned long long>(cfg.seed), r, positions.size(), workers);
    std::fflush(stdout);
    auto start = Clock::now();
    std::atomic<size_t> next{0};
    {
        std::vector<std::thread> jobs;
        struct JoinWorkers {
            std::vector<std::thread>& jobs;
            ~JoinWorkers() {
                for (auto& job : jobs)
                    if (job.joinable())
                        job.join();
            }
        } joinWorkers{jobs};
        jobs.reserve(backend->ThreadSafe() ? workers : 1);
        for (int i = 0; i < (backend->ThreadSafe() ? workers : 1); ++i)
            jobs.emplace_back([&] {
                for (;;) {
                    auto n = next.fetch_add(1, std::memory_order_relaxed);
                    if (n >= positions.size())
                        break;
                    const auto p = positions[n];
                    backend->Generate({&p, 1}, {&columns[index(p.x, p.z)], 1});
                }
            });
    }
    std::printf("generation_ms=%.3f\n", Ms(start));
    start = Clock::now();
    std::vector<std::pair<size_t, ChunkColumn>> decorated;
    if (decorate && backend->Decorates()) {
        for (auto p : positions) {
            if (p.x * p.x + p.z * p.z > decorate * decorate)
                continue;
            const ChunkColumn* region[kDecorationArea]{};
            for (int z = -kDecorationReach; z <= kDecorationReach; ++z)
                for (int x = -kDecorationReach; x <= kDecorationReach; ++x) {
                    auto& neighbor = columns[index(p.x + x, p.z + z)];
                    if (neighbor.generatedNow)
                        region[DecorationSlot(x, z)] = &neighbor;
                }
            auto slot = index(p.x, p.z);
            auto& output = decorated.emplace_back(slot, columns[slot].Clone()).second;
            backend->Decorate(p, region, output);
        }
        for (auto& [slot, column] : decorated)
            columns[slot] = std::move(column);
    }
    std::printf("decorated=%zu decoration_ms=%.3f\n", decorated.size(), Ms(start));
    std::fflush(stdout);
    const auto& traits = bedrock::Blocks::Get();
    std::vector<uint8_t> opaque(65536);
    for (size_t i = 0; i < BlockRegistry::Instance().Size(); ++i) {
        const auto& entry = traits.Entry(static_cast<uint16_t>(i));
        opaque[i] = opaque[i | 0x8000] = entry.full && !entry.transparent;
    }
    std::vector<gpu::CaveColumn> masks(w * w);
    std::vector<double> ingest, gather, walks;
    std::vector<perlin::Chunk> client(positions.size());
    std::array<uint16_t, kCells> flat{}, decoded{};
    uint64_t hash = 0;
    size_t sections = 0;
    for (size_t i = 0; i < positions.size(); ++i) {
        auto p = positions[i];
        auto& src = columns[index(p.x, p.z)];
        start = Clock::now();
        for (int sy = 0; sy < kSections; ++sy) {
            const auto& sec = src.SectionAt(sy);
            if (!sec.cells && sec.uniform == 0)
                continue;
            if (!sec.cells)
                flat.fill(sec.uniform);
            client[i].SetSection(sy, sec.cells ? sec.cells->data() : flat.data());
            ++sections;
        }
        ingest.push_back(Ms(start));
    }
    for (size_t i = 0; i < positions.size(); ++i) {
        const auto p = positions[i];
        start = Clock::now();
        for (int sy = 0; sy < kSections; ++sy) {
            uint16_t mask;
            uint16_t id;
            if (client[i].SectionUniform(sy, id))
                mask = opaque[id] ? 0 : sectionvis::kAllConnections;
            else {
                for (int y = 0; y < 16; ++y)
                    client[i].CopyRows(kMinY + 16 * sy + y, 0, 16, 0, 16, decoded.data() + y * 256, 16);
                sectionvis::Mask solid;
                for (size_t k = 0; k < solid.size(); ++k)
                    solid[k] = opaque[decoded[k]];
                mask = sectionvis::Compute(solid);
            }
            masks[index(p.x, p.z)].Append(mask);
            hash = hash * 1099511628211ull + mask;
        }
        gather.push_back(Ms(start));
    }
    Report("ingest_column", ingest, sections);
    Report("gather_connectivity", gather, hash);
    gpu::CaveTraversal traversal;
    hash = 0;
    for (int i = 0; i < steps; ++i) {
        start = Clock::now();
        const auto reached =
            traversal.Walk(w, w, kSections, r + i % (r + 1) - r / 2, r + (i / 3) % (r + 1) - r / 2,
                           i % 4 == 0 ? 3 : 9, [&](size_t col) {
                               return gpu::CaveColumnView{&masks[col], 0};
                           });
        walks.push_back(Ms(start));
        for (auto bits : reached)
            hash = hash * 1099511628211ull + bits;
    }
    Report("visibility_walk", walks, hash);
    std::printf("visibility_scratch_bytes=%zu\n", traversal.ScratchBytes());
}
