#include "client/systems/actor/Molang.hpp"
#include "client/systems/renderer/gpu/terrain/DrawPartition.hpp"
#include "client/systems/renderer/gpu/transfer/UniformStore.hpp"
#include "client/systems/renderer/gpu/device/GpuCore.hpp"
#include <array>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
using namespace perlin;
using namespace perlin::molang;
static uint64_t checks = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        ++checks;                                                                                            \
        if (!(x)) {                                                                                          \
            std::cerr << "failed " << __LINE__ << ": " << #x << '\n';                                        \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (0)
static bool same(const Value& a, const Value& b) {
    return a.isString == b.isString && a.s == b.s &&
           std::bit_cast<uint64_t>(a.n) == std::bit_cast<uint64_t>(b.n);
}
static const std::array<Symbol, 12> kParticleVariables = {
    Intern("emitter_age"),       Intern("emitter_lifetime"),  Intern("emitter_random_1"),
    Intern("emitter_random_2"),  Intern("emitter_random_3"),  Intern("emitter_random_4"),
    Intern("particle_age"),      Intern("particle_lifetime"), Intern("particle_random_1"),
    Intern("particle_random_2"), Intern("particle_random_3"), Intern("particle_random_4")};
// Copies the emitter table into the scope.
static void eager(Scope& s, const VariableTable& base, const std::array<double, 12>& slots) {
    s.parent = nullptr;
    s.variables = base;
    for (size_t i = 0; i < slots.size(); ++i)
        s.variables.SetNumber(kParticleVariables[i], slots[i]);
}
// Reads the emitter table through the parent link; writes stay local.
static void layered(Scope& s, const VariableTable& base, const std::array<double, 12>& slots) {
    s.parent = &base;
    s.variables.clear();
    for (size_t i = 0; i < slots.size(); ++i)
        s.variables.SetNumber(kParticleVariables[i], slots[i]);
}
int main() {
    std::mt19937 rng(20261203);
    const char* exprs[] = {"v.emitter_age",
                           "v.particle_age+v.emitter_random_1",
                           "math.sin(v.particle_random_4*360)",
                           "v.particle_lifetime>0?v.particle_age/v.particle_lifetime:0",
                           "v.custom",
                           "v.missing",
                           "v.text=='example'",
                           "v.particle_age=9;return v.particle_age;",
                           "v.custom=v.custom+1;return v.custom;",
                           "t.tmp=v.particle_age;return t.tmp;",
                           "v.curve=v.particle_age*2;return v.curve;",
                           "v.curve+v.custom"};
    std::vector<std::shared_ptr<Expr>> compiled;
    for (const auto* expression : exprs) {
        auto e = Expr::Parse(expression);
        CHECK(e->Ok());
        compiled.push_back(e);
    }
    VariableTable base{
        {"custom", Value::Num(12)}, {"text", Value::Str("Example")}, {"particle_age", Value::Num(999)}};
    Scope a, b;
    for (int i = 0; i < 30000; ++i) {
        std::array<double, 12> slots{};
        for (auto& x : slots)
            x = double(int(rng() % 20000) - 10000) / 100.0;
        if (i % 10 == 0)
            slots[6] = -0.0;
        eager(a, base, slots);
        layered(b, base, slots);
        for (auto& e : compiled) {
            CHECK(same(e->Eval(a), e->Eval(b)));
            CHECK(std::bit_cast<uint64_t>(e->Number(a)) == std::bit_cast<uint64_t>(e->Number(b)));
        }
        CHECK(b.ReadVariable("particle_age").n == 9);
        CHECK(base.at("particle_age").n == 999);
    }
    for (size_t total = 0; total < 20000; ++total) {
        std::array<gpu::DrawRange, 4> ranges{};
        const size_t n = gpu::PartitionDraws(total, ranges);
        CHECK((total < 256) == (n == 0));
        if (!n)
            continue;
        CHECK(n >= 2 && n <= 4);
        CHECK(ranges[0].first == 0);
        CHECK(ranges[n - 1].end == total);
        for (size_t i = 0; i < n; ++i) {
            CHECK(ranges[i].end - ranges[i].first >= 128);
            if (i)
                CHECK(ranges[i].first == ranges[i - 1].end);
        }
    }
    gpu::UniformStore u;
    std::array<int, 7> ids{};
    const char* names[] = {"u_modelViewProj", "u_viewProj", "u_view",     "u_proj",
                           "u_model",         "u_viewRect", "u_viewTexel"};
    for (size_t i = 0; i < ids.size(); ++i)
        ids[i] = u.Id(names[i]);
    gpu::UniformStore::Binder binder;
    binder.entries = {{ids[0], 0, 64}, {ids[4], 64, 64}, {ids[6], 128, 16}, {u.Id("unrelated"), 144, 16}};
    CHECK(binder.BuiltinMask(ids) == 81);
    CHECK(binder.BuiltinMask(ids) == 81);
    CHECK(sizeof(gpu::UiInstance) == 128);
    // Model the hot path: a dynamic particle with read-only expression inputs.
    auto expr = Expr::Parse("math.sin(v.particle_age*360)+v.particle_random_1*v.custom+v.emitter_age");
    for (int i = 0; i < 16; ++i)
        base.emplace("extra" + std::to_string(i), Value::Num(i));
    const auto bench = [&](bool borrow) {
        Scope s;
        std::array<double, 12> slots{};
        double sum = 0;
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 100000; ++i) {
            slots[6] = i * .001;
            slots[8] = .4;
            if (borrow)
                layered(s, base, slots);
            else
                eager(s, base, slots);
            sum += expr->Number(s);
        }
        return std::pair{
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), sum};
    };
    auto old = bench(false), fast = bench(true);
    CHECK(old.second == fast.second);
    std::cout << checks << " checks; 100000 particle scopes: eager " << old.first << " ms, layered "
              << fast.first << " ms\n";
}
