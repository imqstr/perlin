#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/FixedCullPlan.hpp"
#include "client/systems/renderer/gpu/PackBlockCache.hpp"
#include "client/systems/gfx/QuadIndices.hpp"
#include "client/systems/sprites/PackFileLookup.hpp"
#include <cassert>
#include <fstream>
#include <random>
#include <thread>

using namespace perlin::gpu;
int main() {
    PackBlockCache palette;
    palette.Reset();
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < 4; ++i)
        workers.emplace_back([&] {
            for (unsigned index = 0; index < 65536; ++index) {
                auto p = palette.Get(static_cast<uint16_t>(index), [&] {
                    return PackBlock{int(index >> 1) - 1, bool(index & 1)};
                });
                assert(p.id == std::min(int(index >> 1) - 1, 32000) && p.fluid == bool(index & 1));
            }
        });
    for (auto& worker : workers)
        worker.join();
    auto p = palette.Get(65535, [] {
        std::abort();
        return PackBlock{};
    });
    assert(p.id == 32000 && p.fluid);
    palette.Reset();
    assert(palette
               .Get(65535,
                    [] {
                        return PackBlock{12, false};
                    })
               .id == 12);

    std::mt19937 rng(421);
    std::vector<uint32_t> actual(6 * 200000), expected(actual.size());
    perlin::WriteQuadIndices(expected.data(), 0, 200000);
    for (uint32_t first = 0; first < 200000;) {
        uint32_t end = std::min<uint32_t>(200000, first + 1 + rng() % 8192);
        perlin::WriteQuadSuffix(actual.data() + 6 * first, first, end);
        first = end;
    }
    assert(actual == expected);
    struct Chunk {
        int page;
        uint32_t vOff;
    };
    std::vector<std::pair<int, Chunk>> chunks, lods;
    std::vector<CullColumn<Chunk>> columns;
    for (int i = 0; i < 2000; ++i)
        (i % 5 ? chunks : lods).push_back({i, {int(rng() % 16), uint32_t(i) * 4}});
    OrderCullColumns(chunks, lods, columns);
    assert(columns.size() == 2000);
    for (size_t i = 1; i < columns.size(); ++i) {
        const auto& a = columns[i - 1];
        const auto& b = columns[i];
        assert(a.page < b.page || (a.page == b.page && a.chunk->vOff < b.chunk->vOff));
        assert(b.lod == ((b.chunk->vOff / 4) % 5 == 0));
    }
    std::vector<uint32_t> previous, next, gpu;
    FixedCullWrites plan;
    for (int step = 0; step < 3000; ++step) {
        next = previous;
        if (step % 5 == 0)
            next.resize(rng() % 16000);
        for (int i = 0; i < step % 30 && !next.empty(); ++i)
            next[rng() % next.size()] = rng();
        bool reset = step % 17 == 0;
        if (reset)
            gpu.clear();
        plan.Plan(previous, next, reset);
        gpu.resize(next.size());
        assert(plan.count <= 8);
        for (size_t i = 0; i < plan.count; ++i) {
            auto r = plan.ranges[i];
            assert(r.end <= next.size() && r.first < r.end);
            std::copy(next.begin() + r.first, next.begin() + r.end, gpu.begin() + r.first);
        }
        assert(gpu == next);
        previous.swap(next);
    }
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / ("perlin-lookup-" + std::to_string(std::random_device{}()));
    assert(fs::create_directory(dir));
    std::ofstream(dir / "Foo.png") << "test";
    perlin::ui::PackFileLookup files;
    assert(files.MayExist(1, dir.string(), "foo.PNG"));
    assert(!files.MayExist(1, dir.string(), "absent.png"));
    assert(!files.MayExist(1, dir.string(), "missing/asset.png"));
    std::ofstream(dir / "absent.png") << "test";
    assert(files.MayExist(2, dir.string(), "absent.png"));
    fs::remove_all(dir);
}
