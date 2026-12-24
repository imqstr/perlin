#include "client/systems/actor/Molang.hpp"
#include "util/StableOwnerCompaction.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>
using namespace perlin;
using namespace perlin::molang;

namespace {
    struct Owner {
        uint64_t id = 0;
        bool done = false;
        std::string data;
    };
    struct Particle {
        size_t emitter;
        uint64_t id;
    };
}
TEST(MolangArrays, SharedTablesMatchCopies) {
    std::mt19937 rng(213);
    auto expr = Expr::Parse("array.frames[v.index]");
    Scope old, shared;
    for (int round = 0; round < 1000; ++round) {
        auto table = std::make_shared<ArrayTable>();
        auto& frames = (*table)["array.frames"];
        for (unsigned i = 0, n = rng() % 32; i < n; ++i)
            frames.push_back(i % 2 ? Value::Str("geometry.long_model_name_" + std::to_string(i))
                                   : Value::Num(i));
        old.arrays.clear();
        for (const auto& [name, values] : *table)
            old.arrays[name] = values;
        shared.UseArrays(table);
        table.reset(); // scope must keep the definition alive
        for (int i = -5; i < 36; ++i) {
            old.variables["index"] = shared.variables["index"] = Value::Num(i);
            const auto a = expr->Eval(old), b = expr->Eval(shared);
            EXPECT_EQ(a.n, b.n);
            EXPECT_EQ(a.s, b.s);
            EXPECT_EQ(a.isString, b.isString);
        }
    }
    std::weak_ptr<const ArrayTable> prior = shared.sharedArrays;
    Scope copied = shared;
    shared.UseArrays(nullptr);
    EXPECT_FALSE(prior.expired());
    EXPECT_FALSE(shared.FindArray("array.frames"));
    copied.UseArrays(nullptr);
    EXPECT_TRUE(prior.expired());
}

TEST(MolangArrays, ConstantExpressions) {
    for (auto text : {"0.5", "1+2*3", "-(3/4)", "1<2", "!0"}) {
        auto e = Expr::Parse(text);
        EXPECT_TRUE(e->Ok());
        EXPECT_TRUE(e->IsConstant());
        Scope a, b;
        b.variables["particle_age"] = Value::Num(99);
        EXPECT_EQ(std::bit_cast<uint64_t>(e->Number(a)), std::bit_cast<uint64_t>(e->Number(b)));
    }
    for (auto text :
         {"v.particle_age", "t.x", "q.life_time", "math.random(0,1)", "v.a=1;v.a", "array.frames[1]"}) {
        auto e = Expr::Parse(text);
        EXPECT_TRUE(e->Ok());
        EXPECT_FALSE(e->IsConstant());
    }
}

TEST(ParticleOwners, CompactLikeTheReference) {
    std::mt19937 rng(213);
    std::vector<Owner> owners;
    std::vector<Particle> particles;
    std::vector<size_t> remap;
    uint64_t next = 1;
    for (int round = 0; round < 20000; ++round) {
        for (unsigned n = rng() % 6; n > 0; --n) {
            const auto index = owners.size();
            owners.push_back({next++, false, "owner data"});
            for (unsigned k = rng() % 10; k > 0; --k)
                particles.push_back({index, owners.back().id});
        }
        for (auto& o : owners)
            o.done = (rng() % 5) == 0;
        std::erase_if(particles, [&](const Particle& p) {
            return owners[p.emitter].done;
        });
        auto expected = owners;
        std::erase_if(expected, [](const Owner& o) {
            return o.done;
        });
        const auto priorSize = owners.size(), priorCapacity = remap.capacity();
        CompactParticleOwners(owners, particles, remap, [](const Owner& o) {
            return o.done;
        });
        EXPECT_EQ(owners.size(), expected.size());
        if (owners.size() == priorSize)
            EXPECT_EQ(remap.capacity(), priorCapacity);
        for (size_t i = 0; i < owners.size(); ++i) {
            EXPECT_EQ(owners[i].id, expected[i].id);
            EXPECT_EQ(owners[i].data, expected[i].data);
        }
        for (const auto& p : particles) {
            EXPECT_LT(p.emitter, owners.size());
            EXPECT_EQ(owners[p.emitter].id, p.id);
        }
    }
}

TEST(MolangArrays, SharedTablesCanBeSwapped) {
    Scope old, shared;
    // Model the actual controller array-copy path with a representative large array.
    auto table = std::make_shared<ArrayTable>();
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 24; ++j)
            (*table)["array." + std::to_string(i)].push_back(
                Value::Str("textures/entity/long_server_model_texture_" + std::to_string(j)));
    constexpr int repeats = 100;
    size_t count = 0;
    for (int i = 0; i < repeats; ++i) {
        old.arrays.clear();
        for (const auto& [name, values] : *table)
            old.arrays[name] = values;
        count += old.FindArray("array.0")->size();
    }
    for (int i = 0; i < repeats; ++i) {
        shared.UseArrays(table);
        count += shared.FindArray("array.0")->size();
    }
    EXPECT_EQ(count, size_t(repeats) * 48);
}
