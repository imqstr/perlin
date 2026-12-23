#include "world/level/levelgen/bedrock/Features.hpp"
#include "world/level/levelgen/bedrock/Biomes.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"
#include "world/level/levelgen/bedrock/Surface.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include "protocol/NbtTree.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <iterator>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <unordered_map>

namespace perlin::server::bedrock {
    bool OreRequiresExposureCheck(MersenneTwister& random, double discardChance) {
        return discardChance > 0.0 && (discardChance >= 1.0 || random.NextFloat() < discardChance);
    }
    float FeatureMolangNoise(float x, float z) {
        // One fixed-seed 2D simplex octave: BDS query.noise, not world noise.
        static const auto noise = [] {
            MersenneTwister r(2345);
            return PerlinSimplex(r, 1, false);
        }();
        return noise.Sum2d(x, z);
    }
    namespace {
        using V = json::View;
        using Tags = std::set<std::string, std::less<>>;
        constexpr int MaxIterations = 512;
        constexpr int MaxDepth = 16;
        constexpr int MaxOps = 12000;
        constexpr int MaxReach = 24; // includes the offset and radius of the largest ore veins
        constexpr int ViewSide = 16 + 2 * MaxReach;

        std::optional<bool> MatchBiome(const V& f, const Tags& tags) {
            if (f.isNull())
                return true;
            if (f.isArray()) {
                bool all = true;
                for (const auto& v : f.items()) {
                    auto b = MatchBiome(v, tags);
                    if (!b)
                        return {};
                    all &= *b;
                }
                return all;
            }
            if (!f.isObject())
                return {};
            if (f.contains("test")) {
                if (f["test"].str() != "has_biome_tag" || !f["value"].isString())
                    return {};
                bool has = tags.contains(f["value"].str());
                auto op = f["operator"].str("==");
                if (op == "==" || op == "equals")
                    return has;
                if (op == "!=" || op == "not")
                    return !has;
                return {};
            }
            bool result = true;
            for (const auto& [k, v] : f.members()) {
                if (!v.isArray() || (k != "any_of" && k != "all_of" && k != "none_of"))
                    return {};
                bool any = false, all = true;
                for (const auto& child : v.items()) {
                    auto b = MatchBiome(child, tags);
                    if (!b)
                        return {};
                    any |= *b;
                    all &= *b;
                }
                result &= k == "any_of" ? any : k == "all_of" ? all : !any;
            }
            return result;
        }

        struct BlockSpec {
            std::string name;
            StateList states;
            std::vector<Tag> tags;
            bool gravel = false;
            bool Matches(BlockId b) const {
                const auto& blocks = Blocks::Get();
                if (!tags.empty() || gravel)
                    return (gravel && blocks.NameIs(b, "minecraft:gravel")) ||
                           std::ranges::any_of(tags, [&](Tag t) {
                               return blocks.Is(b, t);
                           });
                if (name.empty() || !blocks.NameIs(b, name))
                    return false;
                for (const auto& [k, v] : states) {
                    const auto* actual = blocks.State(b, k);
                    if (!actual || *actual != v)
                        return false;
                }
                return true;
            }
            std::optional<BlockId> Resolve() const {
                if (name.empty() || !tags.empty() || gravel || !BlockCatalog::Instance().Knows(name))
                    return {};
                const auto& blocks = Blocks::Get();
                BlockId id = blocks.Id(name, states);
                return Matches(id) ? std::optional<BlockId>(id) : std::nullopt;
            }
        };

        // Some BDS feature JSON still uses pre-flattening block names. The runtime
        // palette, unlike those documents, uses today's separate block names.
        std::optional<BlockSpec> Spec(const V& v) {
            BlockSpec s;
            if (v.isString())
                s.name = v.str();
            else if (v.isObject()) {
                s.name = v["name"].str();
                if (s.name.empty() && v["tags"].isString()) {
                    std::string q = v["tags"].str();
                    if (!q.starts_with("query.any_tag(") || !q.ends_with(')'))
                        return {};
                    for (size_t a = q.find('\''); a != std::string::npos;) {
                        const size_t b = q.find('\'', a + 1);
                        if (b == std::string::npos)
                            return {};
                        std::string name = q.substr(a + 1, b - a - 1);
                        if (name.starts_with("minecraft:"))
                            name.erase(0, 10);
                        if (name == "dirt")
                            s.tags.push_back(Tag::Dirt);
                        else if (name == "leaves")
                            s.tags.push_back(Tag::Leaves);
                        else if (name == "logs")
                            s.tags.push_back(Tag::Logs);
                        else if (name == "sand")
                            s.tags.push_back(Tag::Sand);
                        else if (name == "gravel")
                            s.gravel = true;
                        else if (name == "mud")
                            s.tags.push_back(Tag::Mud);
                        else if (name == "air")
                            s.tags.push_back(Tag::Air);
                        else if (name == "replaceable")
                            s.tags.push_back(Tag::Replaceable);
                        else
                            return {};
                        a = q.find('\'', b + 1);
                    }
                    return s.tags.empty() && !s.gravel ? std::nullopt
                                                       : std::optional<BlockSpec>(std::move(s));
                }
                for (const auto& [k, val] : v["states"].members()) {
                    if (val.isBool())
                        s.states.emplace_back(k, val.boolean());
                    else if (val.isNumber())
                        s.states.emplace_back(k, static_cast<int32_t>(val.int64()));
                    else if (val.isString())
                        s.states.emplace_back(k, val.str());
                    else
                        return {};
                }
            }
            if (s.name.empty())
                return {};
            if (!s.name.contains(':'))
                s.name = "minecraft:" + s.name;
            auto flatten = [&](std::string_view key, std::string_view suffix) {
                for (auto it = s.states.begin(); it != s.states.end(); ++it)
                    if (it->first == key) {
                        if (auto* type = std::get_if<std::string>(&it->second)) {
                            s.name = "minecraft:" + *type + std::string(suffix);
                            s.states.erase(it);
                            return true;
                        }
                        return false;
                    }
                return false;
            };
            if (s.name == "minecraft:log") {
                if (!flatten("old_log_type", "_log"))
                    s.name = "minecraft:oak_log";
            } else if (s.name == "minecraft:log2") {
                if (!flatten("new_log_type", "_log"))
                    s.name = "minecraft:acacia_log";
            } else if (s.name == "minecraft:leaves") {
                if (!flatten("old_leaf_type", "_leaves"))
                    s.name = "minecraft:oak_leaves";
            } else if (s.name == "minecraft:leaves2") {
                if (!flatten("new_leaf_type", "_leaves"))
                    s.name = "minecraft:acacia_leaves";
            } else if (s.name == "minecraft:big_dripleaf" || s.name == "minecraft:small_dripleaf_block") {
                for (auto& [key, val] : s.states)
                    if (key == "direction")
                        if (auto n = std::get_if<int32_t>(&val); n && *n >= 0 && *n < 4) {
                            static constexpr const char* dirs[] = {"south", "west", "north", "east"};
                            key = "minecraft:cardinal_direction";
                            val = std::string(dirs[*n]);
                            break;
                        }
            } else if (s.name == "minecraft:stone") {
                if (!flatten("stone_type", "")) {
                    auto it = std::ranges::find_if(s.states, [](const auto& v) {
                        return v.first == "stone_type";
                    });
                    if (it != s.states.end())
                        if (auto* n = std::get_if<int32_t>(&it->second); n && *n == 0)
                            s.states.erase(it);
                }
            } else if (s.name == "minecraft:dirt") {
                auto it = std::ranges::find_if(s.states, [](const auto& e) {
                    return e.first == "dirt_type";
                });
                if (it != s.states.end()) {
                    if (auto* type = std::get_if<std::string>(&it->second); type && *type == "coarse")
                        s.name = "minecraft:coarse_dirt";
                    s.states.erase(it);
                }
            } else if (s.name == "minecraft:grass")
                s.name = "minecraft:grass_block";
            else if (s.name == "minecraft:tallgrass") {
                s.name = "minecraft:short_grass";
                for (const auto& [key, val] : s.states)
                    if (key == "tall_grass_type")
                        if (auto t = std::get_if<std::string>(&val); t && *t == "fern")
                            s.name = "minecraft:fern";
                s.states.clear();
            }
            return s;
        }
        std::vector<BlockSpec> Specs(const V& v) {
            std::vector<BlockSpec> out;
            if (v.isArray()) {
                for (const auto& item : v.items())
                    if (auto s = Spec(item))
                        out.push_back(std::move(*s));
            } else if (auto s = Spec(v))
                out.push_back(std::move(*s));
            return out;
        }
        std::optional<BlockId> Block(const V& v) {
            auto s = Spec(v);
            return s ? s->Resolve() : std::nullopt;
        }
        bool Matches(const std::vector<BlockSpec>& specs, BlockId b) {
            return std::ranges::any_of(specs, [&](const BlockSpec& s) {
                return s.Matches(b);
            });
        }
        bool IsNumber(const V& v) {
            return v.isNumber();
        }
        // The supported subset of MoLang is deliberately parsed, not evaluated as code.
        // Reject expressions whose noise sources or variables have no implementation.
        struct Scalar {
            enum Type { Constant, Height, SolidHeight, Random, Invalid } type = Invalid;
            double a = 0, b = 0;
            static std::optional<double> Number(std::string_view s) {
                const std::string text(s);
                char* end = nullptr;
                const double n = std::strtod(text.c_str(), &end);
                if (end == text.c_str() || *end || !std::isfinite(n) || std::abs(n) > 4096)
                    return {};
                return n;
            }
            static Scalar Parse(const V& v, bool height) {
                if (IsNumber(v))
                    return std::abs(v.number()) <= 4096 ? Scalar{Constant, v.number(), 0} : Scalar{};
                if (!v.isString())
                    return {};
                std::string t;
                for (unsigned char c : v.str())
                    if (!std::isspace(c))
                        t += static_cast<char>(std::tolower(c));
                if (auto n = Number(t))
                    return {Constant, *n, 0};
                if (t.starts_with("math.random(") && t.ends_with(')')) {
                    const auto comma = t.find(',');
                    if (comma == std::string::npos)
                        return {};
                    const auto lo = Number(std::string_view(t).substr(12, comma - 12)),
                               hi = Number(std::string_view(t).substr(comma + 1, t.size() - comma - 2));
                    if (lo && hi && *lo <= *hi)
                        return {Random, *lo, *hi};
                }
                if (height)
                    for (const auto& [prefix, kind] : std::array<std::pair<std::string_view, Type>, 2>{
                             {{"query.heightmap(variable.worldx,variable.worldz)", Height},
                              {"query.above_top_solid(variable.worldx,variable.worldz)", SolidHeight}}}) {
                        if (!t.starts_with(prefix))
                            continue;
                        std::string_view tail = std::string_view(t).substr(prefix.size());
                        double mul = 1, add = 0;
                        if (tail.starts_with('*')) {
                            tail.remove_prefix(1);
                            auto split = tail.find_first_of("+-", 1);
                            auto n = Number(tail.substr(0, split));
                            if (!n)
                                return {};
                            mul = *n;
                            tail = split == std::string_view::npos ? std::string_view{} : tail.substr(split);
                        }
                        if (!tail.empty()) {
                            const bool neg = tail.front() == '-';
                            if (tail.front() != '+' && !neg)
                                return {};
                            auto n = Number(tail.substr(1));
                            if (!n)
                                return {};
                            add = neg ? -*n : *n;
                        }
                        return {kind, mul, add};
                    }
                return {};
            }
            int Sample(MersenneTwister& r, int h = 0, int solid = 0) const {
                double n = type == Height        ? h * a + b
                           : type == SolidHeight ? solid * a + b
                           : type == Random      ? a + (b - a) * r.NextFloat()
                                                 : a;
                return static_cast<int>(std::clamp(n, -4096.0, 4096.0));
            }
            bool Valid() const {
                return type != Invalid;
            }
            bool Surface() const {
                return type == Height || type == SolidHeight;
            }
        };
        struct Coord {
            enum Type { Constant, Uniform, Triangle, Gaussian, Surface, Unsupported } type = Unsupported;
            int low = 0, high = 0;
            Scalar a, b;
            static Coord Parse(const V& v, bool surface) {
                if (auto e = Scalar::Parse(v, surface); e.Valid()) {
                    Coord c;
                    c.type = e.Surface() ? Surface : Constant;
                    c.low = static_cast<int>(e.a);
                    c.a = e;
                    return c;
                }
                const auto& e = v["extent"];
                if (!e.isArray() || e.size() != 2)
                    return {};
                auto lo = Scalar::Parse(e[0], surface), hi = Scalar::Parse(e[1], surface);
                if (!lo.Valid() || !hi.Valid())
                    return {};
                const auto d = v["distribution"].str();
                Coord c;
                c.type = d == "uniform"    ? Uniform
                         : d == "triangle" ? Triangle
                         : d == "gaussian" ? Gaussian
                                           : Unsupported;
                c.a = lo;
                c.b = hi;
                return c;
            }
            bool UsesSurface() const {
                return type == Surface || a.Surface() || b.Surface();
            }
            int Sample(MersenneTwister& r, int h = 0, int solid = 0) const {
                const int lo = a.Valid() ? a.Sample(r, h, solid) : low,
                          hi = b.Valid() ? b.Sample(r, h, solid) : high;
                if (type == Constant || type == Surface || hi <= lo)
                    return lo;
                const int n = hi - lo;
                if (type == Uniform)
                    return lo + r.NextInt(n);
                if (type == Triangle)
                    return lo + r.NextInt(n / 2 + 1) + r.NextInt((n + 1) / 2 + 1);
                return std::clamp(static_cast<int>(std::lround((lo + hi) * .5 + r.NextGaussian() * n / 6.0)),
                                  lo, hi - 1);
            }
        };
        struct Distribution {
            Coord x, y, z;
            int iterations = 0;
            int noiseIterations = 0;
            bool plainsGrassCount = false;
            Scalar iterationExpr;
            double chance = 1;
            bool biomeBeeChance = false;
            int chanceNumerator = 0, chanceDenominator = 0;
            bool Passes(MersenneTwister& r) const {
                if (chance >= 1)
                    return true;
                if (chance <= 0)
                    return false;
                if (chanceDenominator > 0)
                    return r.NextInt(chanceDenominator) < chanceNumerator;
                return r.NextFloat() < chance;
            }
            bool project = false;
            std::string order = "xzy";
            int Iterations(MersenneTwister& r) const {
                return iterationExpr.Valid() ? std::clamp(iterationExpr.Sample(r), 0, MaxIterations)
                                             : iterations;
            }
            bool Valid() const {
                return (iterations > 0 || noiseIterations > 0 || plainsGrassCount || iterationExpr.Valid()) &&
                       x.type != Coord::Unsupported && y.type != Coord::Unsupported &&
                       z.type != Coord::Unsupported;
            }
            static Distribution Parse(const V& d, bool) {
                Distribution out;
                out.iterationExpr = Scalar::Parse(d["iterations"], false);
                if (!out.iterationExpr.Valid()) {
                    auto expr = d["iterations"].str();
                    std::erase_if(expr, [](unsigned char c) {
                        return std::isspace(c);
                    });
                    if (expr == "math.ceil(query.noise(variable.originx/80.0,variable.originz/80.0)*120.0)")
                        out.noiseIterations = 120;
                    else if (expr ==
                             "math.ceil(query.noise(variable.originx/80.0,variable.originz/80.0)*80.0)")
                        out.noiseIterations = 80;
                    else if (expr ==
                             "(query.noise((variable.originx+8)/200.0,(variable.originz+8)/200.0)<-0.8)?5:10")
                        out.plainsGrassCount = true;
                    else
                        return out;
                }
                if (out.iterationExpr.type == Scalar::Constant) {
                    out.iterations = static_cast<int>(
                        std::clamp(out.iterationExpr.a, 0.0, static_cast<double>(MaxIterations)));
                    out.iterationExpr = {};
                }
                out.x = Coord::Parse(d["x"], false);
                out.z = Coord::Parse(d["z"], false);
                out.y = Coord::Parse(d["y"], true);
                const auto& c = d["scatter_chance"];
                if (IsNumber(c))
                    out.chance = std::clamp(c.number() / 100.0, 0.0, 1.0);
                else if (c.isObject() && c["denominator"].number() > 0) {
                    out.chance = std::clamp(c["numerator"].number() / c["denominator"].number(), 0.0, 1.0);
                    const auto den = c["denominator"].number(), num = c["numerator"].number();
                    if (den <= INT32_MAX && den == std::floor(den) && num >= 0 && num <= den &&
                        num == std::floor(num)) {
                        out.chanceDenominator = static_cast<int>(den);
                        out.chanceNumerator = static_cast<int>(num);
                    }
                } else if (c.isString() && c.str() == "variable.is_legacy ? 0.0 : 100.0")
                    out.chance = 1;
                else if (c.isString() && c.str().starts_with("query.has_biome_tag('bee_habitat') ?") &&
                         c.str().find("0.035") != std::string::npos)
                    out.biomeBeeChance = true;
                else if (!c.isNull()) {
                    out.iterations = 0;
                    out.noiseIterations = 0;
                    out.plainsGrassCount = false;
                    out.iterationExpr = {};
                }
                out.project = d["project_input_to_floor"].boolean();
                out.order = d["coordinate_eval_order"].str("xzy");
                if (out.order.size() != 3 || out.order.find('x') == std::string::npos ||
                    out.order.find('y') == std::string::npos || out.order.find('z') == std::string::npos) {
                    out.iterations = 0;
                    out.noiseIterations = 0;
                    out.plainsGrassCount = false;
                    out.iterationExpr = {};
                }
                return out;
            }
        };

        struct RegionView final : BlockView {
            RegionView(ChunkPos destination, ChunkPos origin, const ChunkColumn* const* columns,
                       ChunkColumn& target)
                : dst(destination), src(origin), region(columns), out(target) {
                heightCache.fill(NoHeight);
                solidCache.fill(NoHeight);
                changedColumns.fill(0);
            }
            ChunkPos dst, src;
            const ChunkColumn* const* region;
            ChunkColumn& out;
            std::unordered_map<uint32_t, BlockId> changed;
            int operations = MaxOps;
            bool roofedForest = false;
            mutable std::array<int16_t, ViewSide * ViewSide> heightCache{}, solidCache{};
            // Columns holding at least one changed block. Almost every read misses
            // `changed`; this skips the hash lookup for untouched columns.
            std::array<uint16_t, ViewSide * ViewSide> changedColumns{};
            static constexpr int16_t NoHeight = INT16_MIN;
            size_t ColumnKey(int x, int z) const {
                return static_cast<size_t>((z - src.z * 16 + MaxReach) * ViewSide +
                                           (x - src.x * 16 + MaxReach));
            }
            bool Inside(IVec3 p) const {
                return p.y >= kMinY && p.y < kMinY + kHeight && p.x >= src.x * 16 - MaxReach &&
                       p.x < src.x * 16 + 16 + MaxReach && p.z >= src.z * 16 - MaxReach &&
                       p.z < src.z * 16 + 16 + MaxReach;
            }
            uint32_t Key(IVec3 p) const {
                return static_cast<uint32_t>(((p.y - kMinY) * ViewSide + (p.z - src.z * 16 + MaxReach)) *
                                                 ViewSide +
                                             (p.x - src.x * 16 + MaxReach));
            }
            const ChunkColumn* Raw(IVec3 p) const {
                const int dx = (p.x >> 4) - dst.x, dz = (p.z >> 4) - dst.z;
                if (std::abs(dx) > kDecorationReach || std::abs(dz) > kDecorationReach)
                    return nullptr;
                return region[DecorationSlot(dx, dz)];
            }
            BlockId Get(const IVec3& p) const override {
                if (p.y >= kMinY + kHeight)
                    return 0;
                if (!Inside(p))
                    return GenBarrier();
                if (changedColumns[ColumnKey(p.x, p.z)])
                    if (auto it = changed.find(Key(p)); it != changed.end())
                        return it->second;
                const auto* col = Raw(p);
                if (!col || p.y < kMinY)
                    return GenBarrier();
                const auto b = col->Get(p.x & 15, p.y, p.z & 15);
                return col->GetLiquid(p.x & 15, p.y, p.z & 15) ? Blocks::Get().Flooded(b) : b;
            }
            static BlockId GenBarrier() {
                return BlockCatalog::Instance().DefaultBlock("bedrock");
            }
            bool Set(IVec3 p, BlockId b) {
                if (!Inside(p) || !Raw(p) || operations <= 0)
                    return false;
                --operations;
                const size_t key = ColumnKey(p.x, p.z);
                if (changed.insert_or_assign(Key(p), b).second && changedColumns[key] < UINT16_MAX)
                    ++changedColumns[key];
                if (p.y + 1 >= heightCache[key])
                    heightCache[key] = NoHeight;
                if (p.y + 1 >= solidCache[key])
                    solidCache[key] = NoHeight;
                if ((p.x >> 4) == dst.x && (p.z >> 4) == dst.z) {
                    out.Set(p.x & 15, p.y, p.z & 15, Blocks::Runtime(b));
                    const auto liquid = (b & kFloodedBit) ? Blocks::Get().Id("minecraft:water") : 0;
                    if (out.GetLiquid(p.x & 15, p.y, p.z & 15) != liquid)
                        out.SetLiquid(p.x & 15, p.y, p.z & 15, liquid);
                }
                return true;
            }
            int Surface(int x, int z, bool solid = true) const {
                if (!Inside({x, kMinY, z}) || !Raw({x, kMinY, z}))
                    return kMinY;
                auto& cached = (solid ? solidCache : heightCache)[ColumnKey(x, z)];
                if (cached != NoHeight)
                    return cached;
                for (int y = kMinY + kHeight - 1; y >= kMinY; --y) {
                    const BlockId b = Get({x, y, z});
                    if (!Blocks::Get().IsAir(b) &&
                        (solid ? Blocks::Get().Entry(b).solid && !Blocks::Get().Entry(b).liquid : true))
                        return cached = static_cast<int16_t>(y + 1);
                }
                return cached = kMinY;
            }
            int Biome(IVec3 p, bool surface) const {
                const auto* c = Raw(p);
                if (!c)
                    return -1;
                if (surface)
                    return c->NetBiome(p.x & 15, p.z & 15);
                if (p.y < kMinY || p.y >= kMinY + kHeight)
                    return -1;
                return c->BlockNetBiome(p.x & 15, p.y, p.z & 15);
            }
        };
        IVec3 Sample(const Distribution& d, IVec3 base, RegionView& view, MersenneTwister& r) {
            IVec3 p = base;
            for (char c : d.order) {
                if (c == 'x')
                    p.x = base.x + d.x.Sample(r);
                if (c == 'z')
                    p.z = base.z + d.z.Sample(r);
                if (c == 'y') {
                    int h = 0, solid = 0;
                    if (d.y.UsesSurface() || d.project) {
                        h = view.Surface(p.x, p.z, false);
                        solid = view.Surface(p.x, p.z, true);
                    }
                    const int y = d.y.type == Coord::Surface && !d.y.a.Valid() ? h : d.y.Sample(r, h, solid);
                    p.y = d.y.type == Coord::Surface ? y : (d.project ? solid : base.y) + y;
                }
            }
            return p;
        }
        struct Replace {
            BlockId block = 0;
            std::vector<BlockSpec> allowed;
        };
        using WeightedBlocks = std::vector<std::pair<BlockId, int>>;
        WeightedBlocks BlockWeights(const V& v) {
            WeightedBlocks out;
            if (!v.isArray()) {
                if (auto id = Block(v))
                    out.emplace_back(*id, 1);
                return out;
            }
            for (const auto& item : v.items()) {
                const bool pair = item.isArray() && item.size() == 2;
                auto id = Block(pair ? item[0] : item["block"]);
                const auto weight = (pair ? item[1] : item["weight"]).int64();
                if (!id || weight < 1 || weight > 10000)
                    return {};
                out.emplace_back(*id, static_cast<int>(weight));
            }
            return out;
        }
        template <class T> T Pick(const std::vector<std::pair<T, int>>& choices, MersenneTwister& r) {
            int sum = 0;
            for (const auto& c : choices)
                sum += c.second;
            int n = r.NextInt(sum);
            for (const auto& c : choices) {
                n -= c.second;
                if (n < 0)
                    return c.first;
            }
            return choices.back().first;
        }
        struct Range {
            int lo = 0, hi = 0;
            int Sample(MersenneTwister& r) const {
                return lo + r.NextInt(hi - lo + 1);
            }
        };
        Range ReadRange(const V& v, int minimum, int maximum, int fallback) {
            const int lo = static_cast<int>(
                std::clamp<int64_t>(v.int64(v["range_min"].int64(fallback)), minimum, maximum));
            const int hi =
                static_cast<int>(std::clamp<int64_t>(v.int64(v["range_max"].int64(lo)), lo, maximum));
            return {lo, hi};
        }
        struct TemplateCell {
            IVec3 pos;
            BlockId block;
        };
        struct NativeTemplate {
            IVec3 size;
            std::vector<TemplateCell> cells;
        };
        std::optional<NativeTemplate> ReadTemplate(const Pack& pack, std::string name) {
            const auto split = name.find(':');
            if (split == std::string::npos)
                return {};
            name[split] = '/';
            if (name.empty() || name.starts_with('/') || name.find("..") != std::string::npos ||
                name.find('\\') != std::string::npos || name.find(':') != std::string::npos)
                return {};
            const auto path = std::filesystem::path(pack.Folder()) / "structures" / (name + ".mcstructure");
            std::error_code ec;
            auto size = std::filesystem::file_size(path, ec);
            if (ec || size > 8 * 1024 * 1024)
                return {};
            std::ifstream in(path, std::ios::binary);
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
            nbt::Value root;
            if (!nbt::Read(bytes, nbt::Encoding::LittleEndian, root) || root.Int("format_version") != 1)
                return {};
            const auto* dims = root.Find("size");
            const auto* st = root.Find("structure");
            if (!dims || dims->list.size() != 3 || !st)
                return {};
            for (const auto& d : dims->list)
                if (d.integer < 1 || d.integer > 32)
                    return {};
            NativeTemplate out;
            out.size = {static_cast<int>(dims->list[0].integer), static_cast<int>(dims->list[1].integer),
                        static_cast<int>(dims->list[2].integer)};
            const int volume = out.size.x * out.size.y * out.size.z;
            const auto* indices = st->Find("block_indices");
            const auto* palette = st->Find("palette");
            if (!indices || indices->list.size() != 2 || !palette)
                return {};
            const auto* def = palette->Find("default");
            if (!def)
                return {};
            const auto* entries = def->Find("block_palette");
            if (!entries || entries->list.empty())
                return {};
            if (const auto* entities = st->Find("entities"); entities && !entities->list.empty())
                return {};
            std::vector<std::optional<BlockId>> ids;
            ids.reserve(entries->list.size());
            for (const auto& e : entries->list) {
                BlockSpec spec;
                spec.name = e.String("name");
                if (spec.name == "minecraft:structure_void") {
                    ids.emplace_back();
                    continue;
                }
                if (const auto* states = e.Find("states"))
                    for (const auto& [k, v] : states->compound) {
                        if (v.type == nbt::Byte)
                            spec.states.emplace_back(k, v.integer != 0);
                        else if (v.type == nbt::Int)
                            spec.states.emplace_back(k, static_cast<int32_t>(v.integer));
                        else if (v.type == nbt::String)
                            spec.states.emplace_back(k, v.text);
                        else
                            return {};
                    }
                auto id = spec.Resolve();
                if (!id)
                    return {};
                ids.push_back(id);
            }
            const auto& primary = indices->list[0].list;
            const auto& liquid = indices->list[1].list;
            if (primary.size() != static_cast<size_t>(volume) || liquid.size() != primary.size())
                return {};
            for (int i = 0; i < volume; ++i) {
                auto a = primary[i].integer, b = liquid[i].integer;
                if (a < -1 || b < -1 || a >= static_cast<int64_t>(ids.size()) ||
                    b >= static_cast<int64_t>(ids.size()))
                    return {};
                if (a < 0 || !ids[a]) {
                    if (b >= 0)
                        return {};
                    continue;
                }
                BlockId id = *ids[a];
                if (b >= 0 && ids[b] && !Blocks::Get().IsAir(*ids[b])) {
                    if (FluidAt(*ids[b]) != Fluid::Water)
                        return {};
                    if (Blocks::Get().IsAir(id))
                        id = *ids[b];
                    else
                        id = Blocks::Get().Flooded(id);
                }
                out.cells.push_back(
                    {{i / (out.size.y * out.size.z), (i / out.size.z) % out.size.y, i % out.size.z}, id});
            }
            // Block entity metadata is not reconstructed by this block-template path.
            // The structure's actual block palette (including potent sulfur) is retained.
            return out;
        }
        struct Feature {
            enum Kind {
                Ore,
                Single,
                Scatter,
                Weighted,
                Aggregate,
                Tree,
                LegacyTrees,
                Snap,
                Threshold,
                Grow,
                Search,
                Patch,
                Blob,
                Template,
                Multiface,
                NativePlant,
                Geode,
                Sediment
            } kind;
            explicit Feature(Kind k) : kind(k) {}
            std::vector<Replace> replace;
            std::vector<std::pair<std::string, int>> children;
            Distribution distribution;
            int count = 0;
            double discard = 0;
            BlockId block = 0, leaf = 0;
            int minHeight = 4, maxHeight = 7, radius = 2;
            bool conifer = false, survive = false, roofed = false, fallen = false, fancy = false,
                 vines = false;
            int trunkWidth = 1;
            struct AcaciaSettings {
                Range leanHeight, leanSteps, branchLength, branchPosition;
                bool diagonal = false;
                double branchChance = 0;
                int radius = 3, branchRadius = 2;
                BlockId branchLeaf = 0;
            };
            std::optional<AcaciaSettings> acacia;
            std::vector<int> heightIntervals;
            std::vector<BlockSpec> ground, allowed;
            WeightedBlocks body, head;
            std::vector<std::pair<Range, int>> heights;
            Range age{}, patchRadius{}, patchDepth{};
            std::array<std::vector<BlockSpec>, 6> attach, deny;
            int minAttach = 0, searchRange = 0, direction = -1, earlyOut = 0;
            bool allowAir = true, allowWater = false, embed = false, ageSet = false, rotate = false,
                 leveled = false, unburied = false, solidOnly = false;
            std::array<bool, 6> faces{};
            enum Plant {
                DeadBush,
                Reeds,
                Cactus,
                Berry,
                Melon,
                Pumpkin,
                Seagrass,
                Kelp,
                Pickle,
                Bamboo,
                Mushroom,
                Firefly,
                MossVegetation,
                Dripleaf,
                LeafLitter,
                HugeMushroom,
                PointedDripstone,
                DripstoneCluster,
                LargeDripstone
            } plant = DeadBush;
            double chance = 1, edgeChance = 0;
            IVec3 min{}, max{};
            std::optional<NativeTemplate> native;
            struct GeodeSettings {
                std::array<BlockId, 5> layers{}; // filler, inner, alternate, middle, outer
                std::vector<BlockId> buds;
                Range wall, points, offset;
                int maxRadius = 16, invalid = 1;
                double crackChance = 0, crackSize = 0, crackOffset = 0, noise = 0, budChance = 0,
                       alternateChance = 0;
                bool requireAlternate = true;
            };
            std::optional<GeodeSettings> geode;
        };
        bool OpenFor(const RegionView& w, IVec3 p, bool air, bool water) {
            auto b = w.Get(p);
            return (air && Blocks::Get().IsAir(b)) ||
                   (water && FluidAt(b) == Fluid::Water && Blocks::Get().Entry(b).liquid);
        }
        std::optional<IVec3> SnapTo(RegionView& w, IVec3 p, int direction, int range, bool air, bool water,
                                    const std::vector<BlockSpec>& allowed, bool requireOpen = false) {
            if (requireOpen && !OpenFor(w, p, air, water))
                return {};
            if (requireOpen) {
                const int biome = w.Biome(p, false);
                for (int d = 0; d <= range; ++d) {
                    const auto q = p.Up(d * direction), support = q.Up(direction);
                    if (!w.Inside(q) || !w.Raw(q) || !OpenFor(w, q, air, water) || w.Biome(q, false) != biome)
                        return {};
                    const auto b = w.Get(support);
                    if (Blocks::Get().Entry(b).solid)
                        return allowed.empty() || Matches(allowed, b) ? std::optional<IVec3>(q)
                                                                      : std::nullopt;
                }
                return {};
            }
            const int biome = w.Biome(p, false);
            for (int d = 0; d <= range; ++d)
                for (int sign : {direction, -direction}) {
                    if (d == 0 && sign != direction)
                        continue;
                    IVec3 q = p.Up(d * sign), support = q.Up(direction);
                    if (!w.Inside(q) || !w.Inside(support) || w.Biome(q, false) != biome ||
                        !OpenFor(w, q, air, water))
                        continue;
                    auto b = w.Get(support);
                    if (!Blocks::Get().Entry(b).solid || (!allowed.empty() && !Matches(allowed, b)))
                        continue;
                    return q;
                }
            return {};
        }
        bool ReadAttachments(const V& v, std::array<std::vector<BlockSpec>, 6>& out) {
            if (v.isNull())
                return true;
            if (!v.isObject())
                return false;
            for (const auto& [key, val] : v.members()) {
                if (key == "auto_rotate" || key == "min_sides_must_attach")
                    continue;
                auto list = Specs(val);
                if (list.empty())
                    return false;
                bool found = false;
                for (Direction dir : kAllDirections)
                    if (key == DirectionName(dir) || (dir == Direction::Down && key == "bottom") ||
                        (dir == Direction::Up && key == "top") ||
                        (key == "sides" && dir != Direction::Down && dir != Direction::Up)) {
                        auto& dst = out[static_cast<int>(dir)];
                        dst.insert(dst.end(), list.begin(), list.end());
                        found = true;
                    }
                if (!found)
                    return false;
            }
            return true;
        }
        enum Pass {
            First,
            BeforeUnderground,
            Underground,
            AfterUnderground,
            BeforeSurface,
            Surface,
            AfterSurface
        };
        // Relative order of the vanilla ore rules observed in BDS 1.26.66.1.
        // Rules for a biome are run in this order, not alphabetical order.
        // Unlisted/add-on rules retain deterministic lexical ordering.
        int OreRuleOrder(std::string_view id) {
            constexpr std::string_view prefix = "minecraft:overworld_underground_";
            constexpr std::string_view ordered[] = {"redstone_ore_lower_feature",
                                                    "lapis_ore_feature",
                                                    "iron_ore_small_feature",
                                                    "iron_ore_middle_feature",
                                                    "gravel_ore_feature",
                                                    "redstone_ore_feature",
                                                    "dirt_feature",
                                                    "tuff_feature",
                                                    "granite_lower_feature",
                                                    "diorite_lower_feature",
                                                    "diorite_upper_feature",
                                                    "copper_ore_feature",
                                                    "diamond_ore_buried_feature",
                                                    "lapis_ore_buried_feature",
                                                    "gold_ore_feature",
                                                    "coal_ore_upper_feature",
                                                    "andesite_upper_feature",
                                                    "andesite_lower_feature",
                                                    "coal_ore_lower_feature",
                                                    "diamond_ore_feature",
                                                    "gold_ore_lower_feature",
                                                    "lush_clay",
                                                    "iron_ore_upper_feature",
                                                    "diamond_ore_feature_square"};
            if (id == "minecraft:lush_caves_underground_clay_ore_feature")
                id = "lush_clay";
            else if (id.starts_with(prefix))
                id.remove_prefix(prefix.size());
            else
                return static_cast<int>(std::size(ordered));
            auto it = std::ranges::find(ordered, id);
            return static_cast<int>(it - std::begin(ordered));
        }
        struct Rule {
            std::string id, feature;
            int pass = 0;
            Distribution distribution;
            std::array<bool, 256> biomes{};
            uint32_t salt = 0;
            bool volumeBiome = false;
        };
    }

    struct FeatureDecorator::Impl {
        std::array<Tags, 256> tags;
        uint32_t seed;
        std::pair<uint32_t, uint32_t> multipliers;
        std::map<std::string, Feature, std::less<>> features;
        std::vector<Rule> rules;
        size_t unsupported = 0;
        int Iterations(const Distribution& d, IVec3 origin, MersenneTwister& r) const {
            if (d.plainsGrassCount)
                return FeatureMolangNoise((origin.x + 8) / 200.0f, (origin.z + 8) / 200.0f) < -0.8f ? 5 : 10;
            if (!d.noiseIterations)
                return d.Iterations(r);
            const float n = FeatureMolangNoise(origin.x * (1.0f / 80.0f), origin.z * (1.0f / 80.0f));
            return std::clamp(static_cast<int>(std::ceil(n * d.noiseIterations)), 0, MaxIterations);
        }
        explicit Impl(int64_t s, const Pack& pack)
            : seed(static_cast<uint32_t>(s)), multipliers(LargeFeatureMultipliers(seed)) {
            for (const auto& [id, document] : pack.Features()) {
                const V doc = document.root();
                if (const V& v = doc["minecraft:ore_feature"]; v.isObject()) {
                    Feature f{Feature::Ore};
                    f.count = static_cast<int>(std::clamp<int64_t>(v["count"].int64(), 0, 64));
                    f.discard = std::clamp(v["discard_chance_on_air_exposure"].number(), 0.0, 1.0);
                    for (const auto& rr : v["replace_rules"].items())
                        if (auto b = Block(rr["places_block"])) {
                            auto may = Specs(rr["may_replace"]);
                            if (!may.empty())
                                f.replace.push_back({*b, std::move(may)});
                        }
                    if (f.count && !f.replace.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:single_block_feature"]; v.isObject()) {
                    Feature f{Feature::Single};
                    f.body = BlockWeights(v["places_block"]);
                    if (f.body.empty() || v["randomize_rotation"].boolean())
                        continue;
                    f.allowed = Specs(v["may_replace"]);
                    if (v["may_replace"].isNull())
                        f.allowed.push_back(BlockSpec{"minecraft:air"});
                    f.survive =
                        v["enforce_survivability_rules"].boolean() || v["enforce_placement_rules"].boolean();
                    const auto& attach = v["may_attach_to"];
                    if (!ReadAttachments(attach, f.attach) ||
                        !ReadAttachments(v["may_not_attach_to"], f.deny))
                        continue;
                    f.minAttach = static_cast<int>(std::clamp<int64_t>(
                        attach["min_sides_must_attach"].int64(attach.isObject() ? 1 : 0), 0, 6));
                    f.rotate = attach["auto_rotate"].boolean(false);
                    if (!f.allowed.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:scatter_feature"]; v.isObject()) {
                    Feature f{Feature::Scatter};
                    f.distribution =
                        Distribution::Parse(v["distribution"].isObject() ? v["distribution"] : v, false);
                    f.children.emplace_back(v["places_feature"].str(), 1);
                    if (f.distribution.Valid() && !f.children[0].first.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:weighted_random_feature"]; v.isObject()) {
                    Feature f{Feature::Weighted};
                    for (const auto& child : v["features"].items())
                        if (child.isArray() && child.size() == 2 && child[0].isString() &&
                            child[1].int64() > 0 && child[1].int64() <= 100000)
                            f.children.emplace_back(child[0].str(), static_cast<int>(child[1].int64()));
                    if (!f.children.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:aggregate_feature"]; v.isObject()) {
                    Feature f{Feature::Aggregate};
                    for (const auto& child : v["features"].items())
                        if (child.isString())
                            f.children.emplace_back(child.str(), 1);
                    const auto early = v["early_out"].str("none");
                    if (early != "none" && early != "first_success" && early != "first_failure")
                        continue;
                    f.earlyOut = early == "first_success" ? 1 : early == "first_failure" ? 2 : 0;
                    if (!f.children.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:snap_to_surface_feature"]; v.isObject()) {
                    Feature f{Feature::Snap};
                    f.children.emplace_back(v["feature_to_snap"].str(), 1);
                    f.searchRange =
                        static_cast<int>(std::clamp<int64_t>(v["vertical_search_range"].int64(), 1, 64));
                    const auto surface = v["surface"].str();
                    if (surface != "floor" && surface != "ceiling" && surface != "random_horizontal")
                        continue;
                    f.direction = surface == "floor" ? -1 : surface == "ceiling" ? 1 : 0;
                    f.allowAir = v["allow_air_placement"].boolean(true);
                    f.allowWater = v["allow_underwater_placement"].boolean();
                    f.embed = v["embed_in_surface"].boolean();
                    f.allowed = Specs(v["allowed_surface_blocks"]);
                    if (!f.children[0].first.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:surface_relative_threshold_feature"]; v.isObject()) {
                    Feature f{Feature::Threshold};
                    f.children.emplace_back(v["feature_to_place"].str(), 1);
                    f.searchRange = static_cast<int>(
                        std::clamp<int64_t>(v["minimum_distance_below_surface"].int64(), 0, 384));
                    if (!f.children[0].first.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:growing_plant_feature"]; v.isObject()) {
                    Feature f{Feature::Grow};
                    const auto dir = v["growth_direction"].str();
                    if (dir != "UP" && dir != "DOWN")
                        continue;
                    f.direction = dir == "UP" ? 1 : -1;
                    f.body = BlockWeights(v["body_blocks"]);
                    f.head = BlockWeights(v["head_blocks"]);
                    f.allowWater = v["allow_water"].boolean();
                    f.ageSet = !v["age"].isNull();
                    f.age = ReadRange(v["age"], 0, 31, 0);
                    for (const auto& item : v["height_distribution"].items())
                        if (item.isArray() && item.size() == 2 && item[1].int64() > 0 &&
                            item[1].int64() < 10000)
                            f.heights.emplace_back(ReadRange(item[0], 1, 64, 1),
                                                   static_cast<int>(item[1].int64()));
                    if (!f.body.empty() && !f.head.empty() && !f.heights.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:search_feature"]; v.isObject()) {
                    Feature f{Feature::Search};
                    f.children.emplace_back(v["places_feature"].str(), 1);
                    const auto& lo = v["search_volume"]["min"];
                    const auto& hi = v["search_volume"]["max"];
                    if (!lo.isArray() || lo.size() != 3 || !hi.isArray() || hi.size() != 3)
                        continue;
                    auto vec = [](const V& a) {
                        return IVec3{static_cast<int>(std::clamp<int64_t>(a[0].int64(), -16, 16)),
                                     static_cast<int>(std::clamp<int64_t>(a[1].int64(), -64, 64)),
                                     static_cast<int>(std::clamp<int64_t>(a[2].int64(), -16, 16))};
                    };
                    f.min = vec(lo);
                    f.max = vec(hi);
                    if (f.min.x > f.max.x || f.min.y > f.max.y || f.min.z > f.max.z)
                        continue;
                    const auto axis = v["search_axis"].str();
                    if (axis != "+y" && axis != "-y")
                        continue;
                    f.direction = axis == "+y" ? 1 : -1;
                    f.count = static_cast<int>(std::clamp<int64_t>(v["required_successes"].int64(1), 1, 64));
                    if (!f.children[0].first.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:vegetation_patch_feature"]; v.isObject()) {
                    Feature f{Feature::Patch};
                    auto b = Block(v["ground_block"]);
                    if (!b)
                        continue;
                    f.block = *b;
                    f.allowed = Specs(v["replaceable_blocks"]);
                    f.children.emplace_back(v["vegetation_feature"].str(), 1);
                    const auto surface = v["surface"].str();
                    if (surface != "floor" && surface != "ceiling")
                        continue;
                    f.direction = surface == "floor" ? -1 : 1;
                    f.patchRadius = ReadRange(v["horizontal_radius"], 1, 12, 1);
                    f.patchDepth = ReadRange(v["depth"], 1, 8, 1);
                    f.searchRange =
                        static_cast<int>(std::clamp<int64_t>(v["vertical_range"].int64(5), 1, 32));
                    f.chance = std::clamp(v["vegetation_chance"].number(), 0.0, 1.0);
                    f.edgeChance = std::clamp(v["extra_edge_column_chance"].number(), 0.0, 1.0);
                    f.allowWater = v["waterlogged"].boolean();
                    if (!f.allowed.empty() && !f.children[0].first.empty())
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:multiface_feature"]; v.isObject()) {
                    Feature f{Feature::Multiface};
                    auto block = Block(v["places_block"]);
                    if (!block)
                        continue;
                    f.block = *block;
                    if (!Blocks::Get().State(f.block, "multi_face_direction_bits"))
                        continue;
                    f.allowed = Specs(v["can_place_on"]);
                    if (f.allowed.empty())
                        continue;
                    f.searchRange = static_cast<int>(std::clamp<int64_t>(v["search_range"].int64(1), 1, 32));
                    f.chance = std::clamp(v["chance_of_spreading"].number(), 0.0, 1.0);
                    for (auto d : kAllDirections)
                        f.faces[static_cast<int>(d)] = v[d == Direction::Down ? "can_place_on_floor"
                                                         : d == Direction::Up ? "can_place_on_ceiling"
                                                                              : "can_place_on_wall"]
                                                           .boolean();
                    if (std::ranges::any_of(f.faces, [](bool b) {
                            return b;
                        }))
                        features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:partially_exposed_blob_feature"];
                           v.isObject() && v["exposed_face"].str() == "up") {
                    Feature f{Feature::Blob};
                    auto b = Block(v["places_block"]);
                    if (!b)
                        continue;
                    f.block = *b;
                    f.radius = static_cast<int>(
                        std::clamp<int64_t>(v["placement_radius_around_floor"].int64(), 0, 8));
                    f.chance = std::clamp(v["placement_probability_per_valid_position"].number(), 0.0, 1.0);
                    features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:geode_feature"]; v.isObject()) {
                    Feature f{Feature::Geode};
                    Feature::GeodeSettings g;
                    bool valid = true;
                    size_t i = 0;
                    for (const char* key :
                         {"filler", "inner_layer", "alternate_inner_layer", "middle_layer", "outer_layer"}) {
                        auto b = Block(v[key]);
                        if (!b) {
                            valid = false;
                            break;
                        }
                        g.layers[i++] = *b;
                    }
                    for (const auto& entry : v["inner_placements"].items()) {
                        auto b = Block(entry);
                        if (!b) {
                            valid = false;
                            break;
                        }
                        g.buds.push_back(*b);
                    }
                    if (!valid || g.buds.empty())
                        continue;
                    auto range = [&](const char* lo, const char* hi, int min, int max, int fallback) {
                        int a = static_cast<int>(std::clamp<int64_t>(v[lo].int64(fallback), min, max));
                        return Range{a, static_cast<int>(std::clamp<int64_t>(v[hi].int64(a), a, max))};
                    };
                    g.wall = range("min_outer_wall_distance", "max_outer_wall_distance", 4, 9, 4);
                    g.points = range("min_distribution_points", "max_distribution_points", 1, 8, 3);
                    g.offset = range("min_point_offset", "max_point_offset", 0, 5, 1);
                    g.maxRadius = static_cast<int>(std::clamp<int64_t>(v["max_radius"].int64(16), 4, 16));
                    g.invalid =
                        static_cast<int>(std::clamp<int64_t>(v["invalid_blocks_threshold"].int64(1), 0, 32));
                    g.crackChance = std::clamp(v["generate_crack_chance"].number(), 0.0, 1.0);
                    g.crackSize = std::clamp(v["base_crack_size"].number(), 0.0, 3.0);
                    g.crackOffset = std::clamp(v["crack_point_offset"].number(), 0.0, 4.0);
                    g.noise = std::clamp(v["noise_multiplier"].number(), 0.0, 0.1);
                    g.budChance = std::clamp(v["use_potential_placements_chance"].number(), 0.0, 1.0);
                    g.alternateChance = std::clamp(v["use_alternate_layer0_chance"].number(), 0.0, 1.0);
                    g.requireAlternate = v["placements_require_layer0_alternate"].boolean(true);
                    f.geode = std::move(g);
                    features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:structure_template_feature"]; v.isObject()) {
                    Feature f{Feature::Template};
                    if (v["adjustment_radius"].int64() != 0)
                        continue;
                    f.native = ReadTemplate(pack, v["structure_name"].str());
                    if (!f.native || f.native->cells.empty())
                        continue;
                    f.rotate = v["rotate_around_center"].boolean();
                    f.minHeight = static_cast<int>(std::clamp<int64_t>(v["ground_level"].int64(), -32, 32));
                    const auto& c = v["constraints"];
                    f.leveled = c["leveled"].isObject();
                    f.unburied = c["unburied"].isObject();
                    f.count =
                        static_cast<int>(std::clamp<int64_t>(c["leveled"]["max_steepness"].int64(2), 0, 32));
                    f.allowed = Specs(c["block_intersection"]["block_allowlist"]);
                    f.solidOnly =
                        c["block_intersection"]["only_check_intersection_for_motion_blocking_blocks"]
                            .boolean();
                    if (c["block_intersection"].isObject() && f.allowed.empty())
                        continue;
                    features.emplace(id, std::move(f));
                } else if (const V& v = doc["minecraft:tree_feature"]; v.isObject()) {
                    const V& trunk = v["trunk"].isObject()          ? v["trunk"]
                                     : v["acacia_trunk"].isObject() ? v["acacia_trunk"]
                                     : v["fancy_trunk"].isObject()  ? v["fancy_trunk"]
                                                                    : v["fallen_trunk"];
                    const V& canopy = v["canopy"].isObject()          ? v["canopy"]
                                      : v["spruce_canopy"].isObject() ? v["spruce_canopy"]
                                      : v["pine_canopy"].isObject()   ? v["pine_canopy"]
                                      : v["roofed_canopy"].isObject() ? v["roofed_canopy"]
                                      : v["acacia_canopy"].isObject() ? v["acacia_canopy"]
                                                                      : v["fancy_canopy"];
                    const bool fallen = v["fallen_trunk"].isObject();
                    if (!trunk.isObject() || (!canopy.isObject() && !fallen))
                        continue;
                    auto b = Block(trunk["trunk_block"]), l = fallen ? b : Block(canopy["leaf_block"]);
                    if (!b || !l)
                        continue;
                    Feature f{Feature::Tree};
                    f.block = *b;
                    f.leaf = *l;
                    f.ground = Specs(v["may_grow_on"]);
                    f.allowed = Specs(v["may_replace"]);
                    f.roofed = v["roofed_canopy"].isObject();
                    f.fallen = fallen;
                    f.fancy = v["fancy_trunk"].isObject();
                    f.vines = trunk["trunk_decoration"].isObject();
                    f.trunkWidth = static_cast<int>(std::clamp<int64_t>(trunk["trunk_width"].int64(1), 1, 2));
                    const auto& ht = fallen ? trunk["log_length"] : trunk["trunk_height"];
                    f.minHeight = static_cast<int>(
                        std::clamp<int64_t>(ht["range_min"].int64(ht["base"].int64(4)), 3, 20));
                    f.maxHeight = static_cast<int>(
                        std::clamp<int64_t>(ht["range_max"].int64(f.minHeight), f.minHeight, 24));
                    for (const auto& val : ht["intervals"].items())
                        f.heightIntervals.push_back(
                            static_cast<int>(std::clamp<int64_t>(val.int64(), 1, 12)));
                    if (f.fancy)
                        f.maxHeight = std::min(16, f.minHeight + static_cast<int>(ht["variance"].int64(5)));
                    f.conifer = v["spruce_canopy"].isObject() || v["pine_canopy"].isObject();
                    f.radius = f.conifer || f.fancy ? 3 : 2;
                    if (v["acacia_trunk"].isObject() && v["acacia_canopy"].isObject()) {
                        Feature::AcaciaSettings a;
                        const auto &lean = trunk["trunk_lean"], &branches = trunk["branches"],
                                   &branch = branches["branch_canopy"]["acacia_canopy"];
                        a.leanHeight = ReadRange(lean["lean_height"], 1, 24, 3);
                        a.leanSteps = ReadRange(lean["lean_steps"], 0, 8, 1);
                        a.diagonal = lean["allow_diagonal_growth"].boolean();
                        a.branchLength = ReadRange(branches["branch_length"], 0, 8, 0);
                        a.branchPosition = ReadRange(branches["branch_position"], 1, 24, 2);
                        a.branchChance = std::clamp(branches["branch_chance"].number() / 100.0, 0.0, 1.0);
                        a.radius =
                            static_cast<int>(std::clamp<int64_t>(canopy["canopy_size"].int64(3), 1, 5));
                        a.branchRadius =
                            static_cast<int>(std::clamp<int64_t>(branch["canopy_size"].int64(2), 1, 5));
                        a.branchLeaf = Block(branch["leaf_block"]).value_or(f.leaf);
                        f.acacia = a;
                    }
                    // The vanilla dirt feature tag omits grass in the registry's tag table,
                    // but tree placement treats grass-covered soil as a suitable substrate.
                    if (std::ranges::any_of(f.ground, [](const BlockSpec& s) {
                            return std::ranges::find(s.tags, Tag::Dirt) != s.tags.end();
                        })) {
                        for (auto n : {"minecraft:grass_block", "minecraft:podzol", "minecraft:mycelium",
                                       "minecraft:moss_block"}) {
                            BlockSpec ground;
                            ground.name = n;
                            f.ground.push_back(std::move(ground));
                        }
                    }
                    if (!f.ground.empty() && !f.allowed.empty())
                        features.emplace(id, std::move(f));
                }
            }
            // Some rules target engine-native features rather than JSON files. Register
            // bounded implementations of the common plant features. Their exact internal
            // random draws/patch densities are not established by the pack.
            const auto nativePlant = [&](std::string_view name, std::string_view block, Feature::Plant kind,
                                         double chance = 1.0) {
                if (features.contains(name) || !BlockCatalog::Instance().Knows(std::string(block)))
                    return;
                Feature f{Feature::NativePlant};
                f.block = Blocks::Get().Id(block);
                f.plant = kind;
                f.chance = chance;
                features.emplace(std::string(name), std::move(f));
            };
            nativePlant("minecraft:dead_bush_feature", "minecraft:deadbush", Feature::DeadBush);
            nativePlant("minecraft:reeds_feature", "minecraft:reeds", Feature::Reeds);
            nativePlant("minecraft:cactus_feature", "minecraft:cactus", Feature::Cactus);
            nativePlant("minecraft:sweet_berry_bush_feature", "minecraft:sweet_berry_bush", Feature::Berry);
            nativePlant("minecraft:melon_feature", "minecraft:melon_block", Feature::Melon);
            nativePlant("minecraft:pumpkin_feature", "minecraft:pumpkin", Feature::Pumpkin);
            nativePlant("minecraft:seagrass_feature", "minecraft:seagrass", Feature::Seagrass, .3);
            nativePlant("minecraft:shortest_seagrass_feature", "minecraft:seagrass", Feature::Seagrass, .1);
            nativePlant("minecraft:shorter_seagrass_feature", "minecraft:seagrass", Feature::Seagrass, .3);
            nativePlant("minecraft:taller_seagrass_feature", "minecraft:seagrass", Feature::Seagrass, .8);
            nativePlant("minecraft:kelp_feature", "minecraft:kelp", Feature::Kelp);
            nativePlant("minecraft:pickle_feature", "minecraft:sea_pickle", Feature::Pickle);
            nativePlant("minecraft:bamboo_feature", "minecraft:bamboo", Feature::Bamboo);
            nativePlant("minecraft:brown_mushroom_feature", "minecraft:brown_mushroom", Feature::Mushroom);
            nativePlant("minecraft:red_mushroom_feature", "minecraft:red_mushroom", Feature::Mushroom);
            nativePlant("minecraft:firefly_bush_cluster_feature", "minecraft:firefly_bush", Feature::Firefly);
            nativePlant("minecraft:firefly_bush_water_cluster_feature", "minecraft:firefly_bush",
                        Feature::Firefly);
            nativePlant("minecraft:moss_vegetation_feature", "minecraft:moss_block", Feature::MossVegetation);
            nativePlant("minecraft:dripleaf_feature", "minecraft:big_dripleaf", Feature::Dripleaf);
            nativePlant("minecraft:leaf_litter_feature", "minecraft:leaf_litter", Feature::LeafLitter);
            nativePlant("minecraft:huge_mushroom_feature", "minecraft:brown_mushroom_block",
                        Feature::HugeMushroom);
            nativePlant("minecraft:pointed_dripstone_feature", "minecraft:pointed_dripstone",
                        Feature::PointedDripstone);
            nativePlant("minecraft:dripstone_cluster_feature", "minecraft:dripstone_block",
                        Feature::DripstoneCluster);
            nativePlant("minecraft:large_dripstone_feature", "minecraft:dripstone_block",
                        Feature::LargeDripstone);
            // Engine-native underwater disks used by the vanilla surface rules.
            // BDS 1.26.66.1 uses maximum radii 7/6/4 and a single radius draw
            // in [2,maxRadius). Sand and gravel replace a five-block vertical
            // band; clay replaces a three-block band. No radius draw on land.
            const auto sediment = [&](std::string_view name, std::string_view block, int radius, int depth) {
                if (features.contains(name) || !BlockCatalog::Instance().Knows(std::string(block)))
                    return;
                Feature f{Feature::Sediment};
                f.block = Blocks::Get().Id(block);
                f.radius = radius;
                f.count = depth;
                features.emplace(std::string(name), std::move(f));
            };
            sediment("minecraft:sand_feature", "minecraft:sand", 7, 2);
            sediment("minecraft:gravel_feature", "minecraft:gravel", 6, 2);
            sediment("minecraft:clay_feature", "minecraft:clay", 4, 1);
            for (int i = 0; i < kBiomeTableSize; ++i) {
                const auto& biome = kBiomeTable[i];
                if (biome.id < 0 || biome.id > 255)
                    continue;
                if (const V c = pack.BiomeComponents(biome.pack))
                    for (const auto& tag : c["minecraft:tags"]["tags"].items())
                        if (tag.isString())
                            tags[biome.id].insert(tag.str());
            }
            for (const auto& [id, document] : pack.FeatureRules()) {
                const V doc = document.root();
                const auto& v = doc["minecraft:feature_rules"];
                Rule r;
                r.id = id;
                r.feature = v["description"]["places_feature"].str();
                r.salt = FeatureRuleHash(id);
                const std::string pass = v["conditions"]["placement_pass"].str();
                r.pass = pass == "first_pass"                ? First
                         : pass == "before_underground_pass" ? BeforeUnderground
                         : pass == "underground_pass"        ? Underground
                         : pass == "after_underground_pass"  ? AfterUnderground
                         : pass == "before_surface_pass"     ? BeforeSurface
                         : pass == "surface_pass"            ? Surface
                         : pass == "after_surface_pass"      ? AfterSurface
                                                             : -1;
                r.distribution = Distribution::Parse(v["distribution"], true);
                // Legacy forest scatter selects a tree before sampling its inset
                // z/x coordinates. Keep the pack's single chunk-origin invocation.
                if (r.feature.starts_with("minecraft:legacy:") && r.pass == Surface) {
                    const auto name = r.feature.substr(17);
                    Feature f{Feature::LegacyTrees};
                    if (name == "plains_tree_feature") {
                        f.count = 0;
                        f.children = {{"minecraft:select_oak_tree_feature", 1}};
                    } else if (name == "forest_tree_feature") {
                        f.count = 10;
                        f.children = {{"minecraft:select_oak_tree_feature", 4},
                                      {"minecraft:select_birch_tree_feature", 1}};
                    } else if (name == "birch_forest_tree_feature") {
                        f.count = 10;
                        f.children = {{"minecraft:select_birch_tree_feature", 1}};
                    } else if (name == "taiga_tree_feature" || name == "cold_taiga_tree_feature") {
                        f.count = 10;
                        f.children = {{"minecraft:spruce_tree_feature", 1}};
                    }
                    if (!f.children.empty())
                        features.try_emplace(r.feature, std::move(f));
                }
                std::set<std::string, std::less<>> visiting;
                if (r.pass < 0 || !r.distribution.Valid() || !Supported(r.feature, visiting, 0)) {
                    ++unsupported;
                    continue;
                }
                bool known = true;
                for (size_t i = 0; i < tags.size(); ++i) {
                    auto match = MatchBiome(v["conditions"]["minecraft:biome_filter"], tags[i]);
                    if (!match) {
                        known = false;
                        break;
                    }
                    r.biomes[i] = !tags[i].empty() && *match;
                }
                if (!known) {
                    ++unsupported;
                    continue;
                }
                // Cave-only rules sample world Y, even in the surface passes.
                bool cave = false, other = false;
                for (size_t i = 0; i < tags.size(); ++i)
                    if (r.biomes[i]) {
                        if (tags[i].contains("lush_caves") || tags[i].contains("dripstone_caves") ||
                            tags[i].contains("deep_dark"))
                            cave = true;
                        else
                            other = true;
                    }
                r.volumeBiome = cave && !other && !r.distribution.y.UsesSurface();
                rules.push_back(std::move(r));
            }
            std::ranges::stable_sort(rules, [](const Rule& a, const Rule& b) {
                if (a.pass != b.pass)
                    return a.pass < b.pass;
                if (a.pass == Underground)
                    return OreRuleOrder(a.id) < OreRuleOrder(b.id);
                if (a.pass == Surface) {
                    const auto rank = [](const Rule& r) {
                        return r.feature == "minecraft:gravel_feature" ? 0
                               : r.feature == "minecraft:clay_feature" ? 1
                               : r.feature == "minecraft:sand_feature" ? 2
                                                                       : 3;
                    };
                    return rank(a) < rank(b);
                }
                if (a.pass == AfterSurface) {
                    const auto rank = [](const Rule& r) {
                        static constexpr std::string_view order[] = {
                            "spore_blossom_feature", "moss_ceiling_feature", "leaf_clay_feature",
                            "cave_vines_feature",    "vegetation_feature",   "azalea_root_system_feature",
                            "vines_feature"};
                        constexpr std::string_view prefix = "minecraft:lush_caves_after_surface_";
                        if (r.id == "minecraft:overworld_after_surface_tall_grass_feature_rules")
                            return 0;
                        if (r.id.find("ocean_after_surface_seagrass") != std::string::npos &&
                            r.id.find("deep_") == std::string::npos)
                            return 1;
                        if (r.id.find("kelp") != std::string::npos)
                            return 2;
                        if (r.id.find("deep_") != std::string::npos &&
                            r.id.find("ocean_after_surface_seagrass") != std::string::npos)
                            return 3;
                        if (!r.id.starts_with(prefix))
                            return 4;
                        const auto key = std::string_view(r.id).substr(prefix.size());
                        return 5 + static_cast<int>(std::ranges::find(order, key) - std::begin(order));
                    };
                    return rank(a) < rank(b);
                }
                return false;
            });
        }
        bool Supported(const std::string& name, std::set<std::string, std::less<>>& visiting,
                       int depth) const {
            auto it = features.find(name);
            if (it == features.end() || depth > MaxDepth || !visiting.insert(name).second)
                return false;
            bool result = true;
            for (const auto& [c, w] : it->second.children) {
                (void)w;
                result &= Supported(c, visiting, depth + 1);
            }
            visiting.erase(name);
            return result;
        }
        bool Place(const std::string& name, IVec3 p, RegionView& w, MersenneTwister& r, int depth) const {
            if (depth > MaxDepth || w.operations <= 0 || !w.Inside(p))
                return false;
            --w.operations;
            const auto it = features.find(name);
            if (it == features.end())
                return false;
            const Feature& f = it->second;
            switch (f.kind) {
            case Feature::Geode: {
                // Pack-driven, bounded approximation of the native geode field.
                // BDS distribution point / noise math and random ordering are not known.
                const auto& g = *f.geode;
                const auto& blocks = Blocks::Get();
                if (!blocks.Entry(w.Get(p)).solid || blocks.Is(w.Get(p), Tag::FeaturesCannotReplace))
                    return false;
                const int wall = g.wall.Sample(r), extent = std::min(g.maxRadius, wall + g.offset.hi + 1);
                std::vector<IVec3> centers{{0, 0, 0}};
                for (int i = 1, n = g.points.Sample(r); i < n; ++i) {
                    auto offset = [&]() {
                        int v = g.offset.Sample(r);
                        return r.NextBoolean() ? v : -v;
                    };
                    centers.push_back({offset(), offset(), offset()});
                }
                const bool crack = r.NextFloat() < g.crackChance;
                const auto dir = Offset(kHorizontal[r.NextInt(4)]);
                const uint32_t salt = r.NextInt();
                std::vector<TemplateCell> changes;
                std::vector<IVec3> attachments;
                int invalid = 0;
                for (int x = -extent; x <= extent; ++x)
                    for (int z = -extent; z <= extent; ++z)
                        for (int y = -extent; y <= extent; ++y) {
                            const IVec3 rel{x, y, z}, q = p + rel;
                            double d = 100;
                            for (const auto& c : centers) {
                                auto v = rel - c;
                                d = std::min(d, std::sqrt(double(v.x * v.x + v.y * v.y + v.z * v.z)));
                            }
                            const uint32_t h = (static_cast<uint32_t>(q.x) * 73856093u ^
                                                static_cast<uint32_t>(q.y) * 19349663u ^
                                                static_cast<uint32_t>(q.z) * 83492791u ^ salt) *
                                               2654435761u;
                            d += (double(h >> 16) / 65535.0 - .5) * g.noise * wall * 2;
                            if (d >= wall)
                                continue;
                            if (!w.Inside(q) || !w.Raw(q))
                                return false;
                            const auto old = w.Get(q);
                            if (blocks.Is(old, Tag::FeaturesCannotReplace) || FluidAt(old) != Fluid::None ||
                                blocks.NameIs(old, "minecraft:bedrock")) {
                                if (++invalid > g.invalid)
                                    return false;
                                continue;
                            }
                            int layer = d < wall - 3 ? 0 : d < wall - 2 ? 1 : d < wall - 1 ? 3 : 4;
                            const int along = rel.x * dir.x + rel.z * dir.z;
                            const int across = rel.x * dir.z - rel.z * dir.x;
                            if (crack && along >= g.crackOffset &&
                                double(across * across + y * y) < g.crackSize * g.crackSize)
                                layer = 0;
                            if (layer == 1 && r.NextFloat() < g.alternateChance)
                                layer = 2;
                            if (layer == 2 || (layer == 1 && !g.requireAlternate))
                                attachments.push_back(q);
                            changes.push_back({q, g.layers[layer]});
                            if (changes.size() > static_cast<size_t>(w.operations))
                                return false;
                        }
                if (changes.empty())
                    return false;
                for (const auto& change : changes)
                    w.Set(change.pos, change.block);
                for (const auto& q : attachments) {
                    if (w.operations <= 0 || r.NextFloat() >= g.budChance)
                        continue;
                    const auto start = r.NextInt(6);
                    for (int i = 0; i < 6; ++i) {
                        const auto face = kAllDirections[(start + i) % 6];
                        const auto at = q + Offset(face);
                        if (!w.Inside(at) || !w.Raw(at) || !blocks.IsAir(w.Get(at)))
                            continue;
                        auto bud = g.buds[r.NextInt(static_cast<int>(g.buds.size()))];
                        if (!blocks.State(bud, "minecraft:block_face"))
                            continue;
                        bud = blocks.With(bud, "minecraft:block_face", std::string(DirectionName(face)));
                        w.Set(at, bud);
                        break;
                    }
                }
                return true;
            }
            case Feature::Ore: {
                bool any = false;
                // Bedrock veins are centered eight blocks beyond the sampled X/Z.
                // Generate every sphere before replacement, then visit each cell only once.
                constexpr float pi = 3.1415927410125732f, angleScale = 10430.3779296875f;
                static const auto sine = [] {
                    std::array<float, 65536> t{};
                    for (size_t i = 0; i < t.size(); ++i)
                        t[i] = static_cast<float>(std::sin(i * (6.28318530717958647692 / 65536.0)));
                    return t;
                }();
                const float angle = r.NextFloat() * pi * angleScale, spread = f.count * 0.125f;
                const float dx = sine[static_cast<uint16_t>(static_cast<int>(angle))] * spread;
                const float dz = sine[static_cast<uint16_t>(static_cast<int>(angle + 16384.0f))] * spread;
                const float x0 = (dx + 8.0f) + p.x, z0 = (dz + 8.0f) + p.z;
                const float x1 = (8.0f - dx) + p.x, z1 = (8.0f - dz) + p.z;
                const float y0 = (r.NextInt(3) - 2) + p.y, y1 = (r.NextInt(3) - 2) + p.y;
                struct Sphere {
                    float x, y, z, r;
                };
                std::array<Sphere, 64> spheres{};
                const float step = 1.0f / f.count;
                for (int i = 0; i < f.count; ++i) {
                    const float sx = x0 + ((x1 - x0) * i) * step, sy = y0 + ((y1 - y0) * i) * step,
                                sz = z0 + ((z1 - z0) * i) * step;
                    const float sinAngle = (i * (step * pi)) * angleScale;
                    const float radius = ((sine[static_cast<uint16_t>(static_cast<int>(sinAngle))] + 1.0f) *
                                              (r.NextFloat() * f.count * 0.0625f) +
                                          1.0f) *
                                         0.5f;
                    spheres[i] = {sx, sy, sz, radius};
                }
                std::set<uint32_t> visited;
                for (int i = 0; i < f.count; ++i) {
                    const auto [cx, cy, cz, rad] = spheres[i];
                    const float rr2 = rad * rad;
                    for (int x = static_cast<int>(std::floor(cx - rad)); x <= cx + rad; ++x)
                        for (int y = static_cast<int>(std::floor(cy - rad)); y <= cy + rad; ++y)
                            for (int z = static_cast<int>(std::floor(cz - rad)); z <= cz + rad; ++z) {
                                IVec3 q{x, y, z};
                                if (!w.Inside(q))
                                    continue;
                                const float a = x + 0.5f - cx, b = y + 0.5f - cy, c = z + 0.5f - cz;
                                if (a * a + b * b + c * c >= rr2 || !visited.insert(w.Key(q)).second)
                                    continue;
                                const auto old = w.Get(q);
                                for (const auto& rr : f.replace)
                                    if (old != rr.block && Matches(rr.allowed, old)) {
                                        bool reject = false;
                                        // The fractional chance draw precedes the neighbor
                                        // lookup, even if this eligible cell is fully buried.
                                        if (OreRequiresExposureCheck(r, f.discard))
                                            for (auto dir : kAllDirections)
                                                reject |= Blocks::Get().IsAir(w.Get(q + Offset(dir)));
                                        if (!reject)
                                            any |= w.Set(q, rr.block);
                                        break;
                                    }
                            }
                }
                return any;
            }
            case Feature::Single: {
                // Vanilla's grass placement selects its block even when the
                // destination is occupied. Preserve that draw for the next scatter.
                const bool grass = name == "minecraft:tall_grass_feature";
                BlockId id = grass ? Pick(f.body, r) : 0;
                if (!Matches(f.allowed, w.Get(p)))
                    return false;
                if (!grass)
                    id = Pick(f.body, r);
                int matches = 0;
                std::optional<Direction> side;
                for (Direction d : kAllDirections) {
                    const auto k = static_cast<int>(d);
                    const auto b = w.Get(p + Offset(d));
                    if (Matches(f.deny[k], b))
                        return false;
                    if (Matches(f.attach[k], b)) {
                        ++matches;
                        if (d != Direction::Up && d != Direction::Down)
                            side = d;
                    }
                }
                if (matches < f.minAttach)
                    return false;
                if (f.rotate && side) {
                    int dir = *side == Direction::North   ? 0
                              : *side == Direction::South ? 2
                              : *side == Direction::West  ? 3
                                                          : 1;
                    id = Blocks::Get().With(id, "direction", static_cast<int32_t>(dir));
                }
                return (!f.survive || CanSurvive(w, id, p)) && w.Set(p, id);
            }
            case Feature::Scatter: {
                bool any = false;
                if (f.distribution.biomeBeeChance) {
                    const int b = w.Biome(p, true);
                    double chance = 0;
                    if (b >= 0 && b < 256 && tags[b].contains("bee_habitat")) {
                        if (tags[b].contains("plains") || tags[b].contains("sunflower_plains"))
                            chance = .05;
                        else if (tags[b].contains("flower_forest"))
                            chance = .03;
                        else if (tags[b].contains("birch_forest") || tags[b].contains("birch_forest_hills") ||
                                 tags[b].contains("birch_forest_mutated") || tags[b].contains("forest") ||
                                 tags[b].contains("forest_mutated"))
                            chance = .00035;
                    }
                    if (r.NextFloat() >= chance)
                        return false;
                } else if (!f.distribution.Passes(r))
                    return false;
                for (int i = 0, n = Iterations(f.distribution, p, r); i < n && w.operations > 0; ++i) {
                    if (name == "minecraft:scatter_leaf_litter_feature") {
                        // BDS consumes two words per axis, even on a failed attempt.
                        auto gaussian = [&](int radius) {
                            auto a = r.NextInt(radius), b = r.NextInt(radius);
                            return a - b;
                        };
                        int z = gaussian(4), x = gaussian(4), y = gaussian(2);
                        any |= Place(f.children[0].first, p + IVec3{x, y, z}, w, r, depth + 1);
                    } else
                        any |= Place(f.children[0].first, Sample(f.distribution, p, w, r), w, r, depth + 1);
                }
                return any;
            }
            case Feature::Weighted: {
                int total = 0;
                for (const auto& c : f.children)
                    total += c.second;
                int n = r.NextInt(total);
                for (const auto& c : f.children) {
                    n -= c.second;
                    if (n < 0)
                        return Place(c.first, p, w, r, depth + 1);
                }
                return false;
            }
            case Feature::Aggregate: {
                bool any = false;
                for (const auto& c : f.children) {
                    const bool ok = Place(c.first, p, w, r, depth + 1);
                    any |= ok;
                    if (f.earlyOut == 1 && ok)
                        return true;
                    if (f.earlyOut == 2 && !ok)
                        return any;
                }
                return any;
            }
            case Feature::Snap: {
                const int direction = f.direction ? f.direction : (r.NextBoolean() ? 1 : -1);
                auto q = SnapTo(w, p, direction, f.searchRange, f.allowAir, f.allowWater, f.allowed, true);
                return q && Place(f.children[0].first, q->Up(f.embed ? direction : 0), w, r, depth + 1);
            }
            case Feature::Threshold:
                return w.Surface(p.x, p.z, true) - p.y >= f.searchRange &&
                       Place(f.children[0].first, p, w, r, depth + 1);
            case Feature::Grow: {
                const auto& blocks = Blocks::Get();
                const auto support = w.Get(p.Up(-f.direction));
                if (!blocks.Entry(support).solid && !blocks.Is(support, Tag::Leaves))
                    return false;
                int len = Pick(f.heights, r).Sample(r), actual = 0;
                for (; actual < len; ++actual) {
                    auto q = p.Up(actual * f.direction);
                    if (!w.Inside(q) || !OpenFor(w, q, true, f.allowWater))
                        break;
                }
                actual = std::min(actual, w.operations);
                if (actual == 0)
                    return false;
                for (int i = 0; i < actual; ++i) {
                    const auto q = p.Up(i * f.direction);
                    auto id = Pick(i == actual - 1 ? f.head : f.body, r);
                    if (f.ageSet && i == actual - 1)
                        id = blocks.With(id, "growing_plant_age", static_cast<int32_t>(f.age.Sample(r)));
                    if (FluidAt(w.Get(q)) == Fluid::Water && blocks.Entry(id).waterloggable)
                        id = blocks.Flooded(id);
                    if (!w.Set(q, id))
                        return false;
                }
                return true;
            }
            case Feature::Search: {
                int success = 0;
                for (int y = f.direction > 0 ? f.min.y : f.max.y; y >= f.min.y && y <= f.max.y;
                     y += f.direction)
                    for (int x = f.min.x; x <= f.max.x && w.operations > 0; ++x)
                        for (int z = f.min.z; z <= f.max.z && w.operations > 0; ++z)
                            if (Place(f.children[0].first, p + IVec3{x, y, z}, w, r, depth + 1) &&
                                ++success >= f.count)
                                return true;
                return false;
            }
            case Feature::Patch: {
                const int rx = f.patchRadius.Sample(r), rz = f.patchRadius.Sample(r);
                bool any = false;
                for (int x = -rx; x <= rx && w.operations > 0; ++x)
                    for (int z = -rz; z <= rz && w.operations > 0; ++z) {
                        if (std::abs(x) == rx && std::abs(z) == rz)
                            continue;
                        if ((std::abs(x) == rx || std::abs(z) == rz) && r.NextFloat() > f.edgeChance)
                            continue;
                        auto q = SnapTo(w, p + IVec3{x, 0, z}, f.direction, f.searchRange, true, f.allowWater,
                                        f.allowed);
                        if (!q)
                            continue;
                        int n = f.patchDepth.Sample(r);
                        bool placed = false;
                        for (int i = 1; i <= n; ++i) {
                            auto ground = q->Up(i * f.direction);
                            if (!Matches(f.allowed, w.Get(ground)))
                                break;
                            placed |= w.Set(ground, f.block);
                        }
                        if (placed) {
                            any = true;
                            if (r.NextFloat() < f.chance)
                                Place(f.children[0].first, *q, w, r, depth + 1);
                        }
                    }
                return any;
            }
            case Feature::Blob: {
                bool any = false;
                for (int x = -f.radius; x <= f.radius; ++x)
                    for (int z = -f.radius; z <= f.radius; ++z) {
                        auto q = SnapTo(w, p + IVec3{x, 0, z}, -1, 2, false, true, {});
                        if (q && r.NextFloat() < f.chance)
                            any |= w.Set(q->Down(), f.block);
                    }
                return any;
            }
            case Feature::Template: {
                const auto& t = *f.native;
                const int rot = f.rotate ? r.NextInt(4) : 0;
                const auto& blocks = Blocks::Get();
                const int sx = rot % 2 ? t.size.z : t.size.x, sz = rot % 2 ? t.size.x : t.size.z;
                auto pos = [&](IVec3 q) {
                    int x = q.x, z = q.z;
                    if (rot == 1) {
                        x = t.size.z - 1 - q.z;
                        z = q.x;
                    } else if (rot == 2) {
                        x = t.size.x - 1 - q.x;
                        z = t.size.z - 1 - q.z;
                    } else if (rot == 3) {
                        x = q.z;
                        z = t.size.x - 1 - q.x;
                    }
                    return p +
                           IVec3{x - (f.rotate ? sx / 2 : 0), q.y - f.minHeight, z - (f.rotate ? sz / 2 : 0)};
                };
                if (t.cells.size() > static_cast<size_t>(w.operations))
                    return false;
                if (f.leveled) {
                    for (int x = 0; x < sx; ++x)
                        for (int z = 0; z < sz; ++z) {
                            int h = w.Surface(p.x + x - (f.rotate ? sx / 2 : 0),
                                              p.z + z - (f.rotate ? sz / 2 : 0), true);
                            if (std::abs(h - p.y) > f.count)
                                return false;
                        }
                }
                std::map<std::pair<int, int>, int> tops;
                for (const auto& cell : t.cells) {
                    auto q = pos(cell.pos);
                    if (!w.Inside(q) || !w.Raw(q))
                        return false;
                    if (!f.allowed.empty() && (!f.solidOnly || blocks.Entry(cell.block).solid) &&
                        !Matches(f.allowed, w.Get(q)))
                        return false;
                    if (f.unburied && !blocks.IsAir(cell.block)) {
                        auto [it, ok] = tops.emplace(std::pair{q.x, q.z}, q.y);
                        if (!ok)
                            it->second = std::max(it->second, q.y);
                    }
                }
                for (const auto& [xz, y] : tops)
                    if (blocks.Entry(w.Get({xz.first, y + 1, xz.second})).solid)
                        return false;
                for (const auto& cell : t.cells)
                    w.Set(pos(cell.pos), RotateBlock(cell.block, rot));
                return true;
            }
            case Feature::Multiface: {
                const auto& blocks = Blocks::Get();
                const auto place = [&](IVec3 q) -> bool {
                    if (!w.Inside(q) || !w.Raw(q))
                        return false;
                    const auto old = w.Get(q);
                    const bool same = blocks.SameKind(old, f.block);
                    const bool wet = FluidAt(old) == Fluid::Water;
                    if (!same && !blocks.IsAir(old) && !(wet && blocks.Entry(old).liquid))
                        return false;
                    int mask = same ? blocks.Int(old, "multi_face_direction_bits").value_or(0) : 0;
                    std::array<Direction, 6> candidates{};
                    int n = 0;
                    for (auto d : kAllDirections)
                        if (f.faces[static_cast<int>(d)] && !(mask & MultifaceBit(d)) &&
                            Matches(f.allowed, w.Get(q + Offset(d))))
                            candidates[n++] = d;
                    if (!n)
                        return false;
                    auto id =
                        blocks.With(f.block, "multi_face_direction_bits",
                                    static_cast<int32_t>(mask | MultifaceBit(candidates[r.NextInt(n)])));
                    if (wet) {
                        if (!blocks.Entry(id).waterloggable)
                            return false;
                        id = blocks.Flooded(id);
                    }
                    return w.Set(q, id);
                };
                // Try the sampled cell, then search through open cells along the six
                // axes. The origin itself must be open or an existing multiface
                // block; never search out of solid rock.
                if (!OpenFor(w, p, true, true) && !blocks.SameKind(w.Get(p), f.block))
                    return false;
                IVec3 placed = p;
                bool ok = place(p);
                if (!ok) {
                    const int start = r.NextInt(6);
                    for (int k = 0; k < 6 && !ok; ++k) {
                        const auto d = kAllDirections[(start + k) % 6];
                        for (int i = 1; i <= f.searchRange; ++i) {
                            auto q = p + Offset(d) * i;
                            if (!w.Inside(q) || !OpenFor(w, q, true, true))
                                break;
                            if (place(q)) {
                                placed = q;
                                ok = true;
                                break;
                            }
                        }
                    }
                }
                if (ok && r.NextFloat() < f.chance) {
                    const int start = r.NextInt(6);
                    for (int i = 0; i < 6; ++i)
                        if (place(placed + Offset(kAllDirections[(start + i) % 6])))
                            break;
                }
                return ok;
            }
            case Feature::Sediment: {
                const auto& blocks = Blocks::Get();
                if (!OpenFor(w, p, false, true))
                    return false;
                const int radius = 2 + r.NextInt(f.radius - 2);
                const bool clay = blocks.NameIs(f.block, "minecraft:clay");
                bool any = false;
                for (int x = -radius; x <= radius; ++x)
                    for (int z = -radius; z <= radius; ++z) {
                        if (x * x + z * z > radius * radius)
                            continue;
                        for (int y = -f.count; y <= f.count; ++y) {
                            const auto at = p + IVec3{x, y, z};
                            const auto old = w.Get(at);
                            if (blocks.Is(old, Tag::Dirt) ||
                                (!clay && blocks.NameIs(old, "minecraft:grass_block")) ||
                                (clay && blocks.NameIs(old, "minecraft:clay")))
                                any |= w.Set(at, f.block);
                        }
                    }
                return any;
            }
            case Feature::NativePlant: {
                const auto& blocks = Blocks::Get();
                const auto kind = f.plant;
                if (kind == Feature::MossVegetation) {
                    if (!OpenFor(w, p, true, false) ||
                        !blocks.NameIs(w.Get(p.Down()), "minecraft:moss_block"))
                        return false;
                    // The pack does not specify the native vegetation weights.
                    const int n = r.NextInt(20);
                    const char* name = n < 8    ? "minecraft:moss_carpet"
                                       : n < 15 ? "minecraft:short_grass"
                                       : n < 17 ? "minecraft:tall_grass"
                                       : n < 19 ? "minecraft:azalea"
                                                : "minecraft:flowering_azalea";
                    auto id = blocks.Id(name);
                    if (blocks.NameIs(id, "minecraft:tall_grass")) {
                        if (!w.Inside(p.Up()) || !w.Raw(p.Up()) || !OpenFor(w, p.Up(), true, false) ||
                            w.operations < 2)
                            return false;
                        if (!w.Set(p, blocks.With(id, "upper_block_bit", false)))
                            return false;
                        return w.Set(p.Up(), blocks.With(id, "upper_block_bit", true));
                    }
                    return w.Set(p, id);
                }
                if (kind == Feature::LeafLitter) {
                    auto id = blocks.With(f.block, "growth", static_cast<int32_t>(r.NextInt(4)));
                    static constexpr const char* directions[] = {"south", "west", "north", "east"};
                    id = blocks.With(id, "minecraft:cardinal_direction",
                                     std::string(directions[r.NextInt(4)]));
                    if (!OpenFor(w, p, true, false) && !blocks.NameIs(w.Get(p), "minecraft:leaf_litter"))
                        return false;
                    if (!blocks.Is(w.Get(p.Down()), Tag::Dirt) &&
                        !blocks.NameIs(w.Get(p.Down()), "minecraft:grass_block") &&
                        !blocks.NameIs(w.Get(p.Down()), "minecraft:podzol"))
                        return false;
                    return w.Set(p, id);
                }
                if (kind == Feature::HugeMushroom) {
                    const int h = 4 + r.NextInt(3);
                    bool red = r.NextBoolean();
                    const auto cap =
                        blocks.Id(red ? "minecraft:red_mushroom_block" : "minecraft:brown_mushroom_block");
                    const auto stem = blocks.Id("minecraft:mushroom_stem");
                    if (!blocks.Entry(w.Get(p.Down())).solid)
                        return false;
                    for (int y = 0; y < h; ++y)
                        if (!OpenFor(w, p.Up(y), true, false))
                            return false;
                    for (int y = 0; y < h; ++y)
                        w.Set(p.Up(y), stem);
                    const int rad = red ? 2 : 3;
                    for (int x = -rad; x <= rad; ++x)
                        for (int z = -rad; z <= rad; ++z) {
                            if (std::abs(x) == rad && std::abs(z) == rad)
                                continue;
                            auto q = p + IVec3{x, h, z};
                            if (OpenFor(w, q, true, false))
                                w.Set(q, cap);
                        }
                    return true;
                }
                if (kind == Feature::Dripleaf) {
                    if (!OpenFor(w, p, true, true) || !blocks.Entry(w.Get(p.Down())).solid)
                        return false;
                    static constexpr const char* names[] = {
                        "minecraft:big_dripleaf_south_feature", "minecraft:big_dripleaf_west_feature",
                        "minecraft:big_dripleaf_north_feature", "minecraft:big_dripleaf_east_feature"};
                    return Place(names[r.NextInt(4)], p, w, r, depth + 1);
                }
                if (kind == Feature::PointedDripstone || kind == Feature::DripstoneCluster ||
                    kind == Feature::LargeDripstone) {
                    const auto rock = blocks.Id("minecraft:dripstone_block"),
                               tip = blocks.Id("minecraft:pointed_dripstone");
                    auto spike = [&](IVec3 q, int dir, int length, bool base) -> bool {
                        if (!w.Inside(q) || !w.Raw(q) || !OpenFor(w, q, true, true) ||
                            !blocks.Entry(w.Get(q.Up(-dir))).solid)
                            return false;
                        int actual = 0;
                        for (; actual < length && w.Inside(q.Up(dir * actual)) && w.Raw(q.Up(dir * actual)) &&
                               OpenFor(w, q.Up(dir * actual), true, true);
                             ++actual) {}
                        if (!actual || w.operations < actual + (base ? 1 : 0))
                            return false;
                        auto support = q.Up(-dir);
                        if (base && (blocks.NameIs(w.Get(support), "minecraft:stone") ||
                                     blocks.NameIs(w.Get(support), "minecraft:deepslate") ||
                                     blocks.NameIs(w.Get(support), "minecraft:tuff")))
                            w.Set(support, rock);
                        for (int i = 0; i < actual; ++i) {
                            auto at = q.Up(dir * i);
                            auto id = blocks.With(tip, "hanging", dir < 0);
                            id = blocks.With(id, "dripstone_thickness",
                                             std::string(i == actual - 1   ? "tip"
                                                         : i == actual - 2 ? "frustum"
                                                         : i == 0          ? "base"
                                                                           : "middle"));
                            if (FluidAt(w.Get(at)) == Fluid::Water && blocks.Entry(id).waterloggable)
                                id = blocks.Flooded(id);
                            w.Set(at, id);
                        }
                        return true;
                    };
                    if (kind == Feature::PointedDripstone) {
                        const bool floor = blocks.Entry(w.Get(p.Down())).solid,
                                   ceiling = blocks.Entry(w.Get(p.Up())).solid;
                        if (!floor && !ceiling)
                            return false;
                        return spike(p, floor && (!ceiling || r.NextBoolean()) ? 1 : -1, 1 + r.NextInt(3),
                                     true);
                    }
                    if (!OpenFor(w, p, true, false))
                        return false;
                    if (kind == Feature::LargeDripstone) {
                        // Treat the large formation separately from pointed-dripstone clusters.
                        // Find opposing cave surfaces, then grow solid, tapered formations
                        // from the two supports. Never replace existing non-host solid blocks.
                        // Radius/shape sampling is an approximation, not the native BDS
                        // implementation; the reference marker benchmark tracks its error.
                        const auto boundary = [&](IVec3 pos, int dir, int reach) -> std::optional<IVec3> {
                            for (int i = 0; i <= reach; ++i) {
                                const auto q = pos.Up(i * dir);
                                if (!w.Inside(q) || !w.Raw(q) || !OpenFor(w, q, true, false))
                                    return {};
                                const auto support = w.Get(q.Up(dir));
                                if (blocks.NameIs(support, "minecraft:stone") ||
                                    blocks.NameIs(support, "minecraft:deepslate") ||
                                    blocks.NameIs(support, "minecraft:dripstone_block") ||
                                    blocks.NameIs(support, "minecraft:tuff"))
                                    return q;
                                if (blocks.Entry(support).solid)
                                    return {};
                            }
                            return {};
                        };
                        const auto floor = boundary(p, -1, 30), ceiling = boundary(p, 1, 30);
                        if (!floor || !ceiling)
                            return false;
                        const int cavity = ceiling->y - floor->y + 1;
                        const int radius = std::min(3 + r.NextInt(17), cavity / 3);
                        if (radius < 2)
                            return false;
                        const float scale = .4f + 1.6f * r.NextFloat();
                        bool placed = false;
                        for (int dir : {1, -1}) {
                            const auto base = dir > 0 ? *floor : *ceiling;
                            const float blunt = .3f + .7f * r.NextFloat();
                            for (int dx = -radius; dx <= radius; ++dx)
                                for (int dz = -radius; dz <= radius; ++dz) {
                                    const float dist =
                                        std::sqrt(static_cast<float>(dx * dx + dz * dz)) / radius;
                                    if (dist >= 1)
                                        continue;
                                    const int height = std::min(
                                        cavity / 2,
                                        static_cast<int>(radius * scale * std::pow(1 - dist, 1.0f + blunt)));
                                    auto q = boundary(base + IVec3{dx, 0, dz}, -dir, 4);
                                    if (!q || height < 1)
                                        continue;
                                    const auto support = q->Up(-dir);
                                    w.Set(support, rock);
                                    for (int i = 0; i < height; ++i) {
                                        const auto at = q->Up(i * dir);
                                        if (!w.Inside(at) || !OpenFor(w, at, true, false))
                                            break;
                                        placed |= w.Set(at, rock);
                                    }
                                }
                        }
                        return placed;
                    }
                    const int radius = 2 + r.NextInt(3);
                    bool any = false;
                    for (int dx = -radius; dx <= radius; ++dx)
                        for (int dz = -radius; dz <= radius; ++dz) {
                            if (dx * dx + dz * dz > radius * radius || r.NextFloat() > .65f)
                                continue;
                            for (int dir : {1, -1}) {
                                auto q = SnapTo(w, p + IVec3{dx, 0, dz}, -dir, 6, true, false, {});
                                if (!q)
                                    continue;
                                any |= spike(*q, dir, 1 + r.NextInt(4), true);
                            }
                        }
                    return any;
                }
                if (kind == Feature::Seagrass || kind == Feature::Kelp) {
                    // Nested scatters may start well above the water surface.
                    IVec3 q{p.x, w.Surface(p.x, p.z, true), p.z};
                    if (!w.Inside(q) || !w.Raw(q))
                        return false;
                    if (!OpenFor(w, q, false, true) || !CanSurvive(w, f.block, q)) {
                        if (kind == Feature::Seagrass && (blocks.NameIs(w.Get(q), "minecraft:kelp") ||
                                                          blocks.NameIs(w.Get(q), "minecraft:seagrass")))
                            r.Skip(4);
                        return false;
                    }
                    int waterDepth = 0;
                    while (w.Inside(q.Up(waterDepth)) && OpenFor(w, q.Up(waterDepth), false, true))
                        ++waterDepth;
                    if (kind == Feature::Kelp) {
                        if (waterDepth < 4)
                            return false;
                        const int length = std::min(waterDepth - 1, 3 + r.NextInt(waterDepth - 3));
                        // A successful BDS kelp placement consumes five MT words,
                        // including four draws after the length selection. A failed
                        // placement (including duplicate columns) consumes none.
                        r.Skip(4);
                        if (w.operations < length)
                            return false;
                        for (int i = 0; i < length; ++i) {
                            const auto id =
                                blocks.With(f.block, "kelp_age",
                                            static_cast<int32_t>(std::clamp(25 - length + i, 0, 25)));
                            if (!w.Set(q.Up(i), blocks.Flooded(id)))
                                return false;
                        }
                        return true;
                    }
                    const bool tall = r.NextFloat() < f.chance && waterDepth >= 2;
                    // Successful native grass calls consume five words; an
                    // already occupied aquatic column consumes four.
                    r.Skip(4);
                    if (w.operations < (tall ? 2 : 1))
                        return false;
                    auto grass = [&](const char* type) {
                        return blocks.Flooded(blocks.With(f.block, "sea_grass_type", std::string(type)));
                    };
                    if (!w.Set(q, grass(tall ? "double_bot" : "default")))
                        return false;
                    return !tall || w.Set(q.Up(), grass("double_top"));
                }
                const bool aquatic = kind == Feature::Pickle;
                const int attempts = kind == Feature::Reeds                               ? 12
                                     : kind == Feature::Cactus                            ? 8
                                     : kind == Feature::Melon || kind == Feature::Pumpkin ? 32
                                     : kind == Feature::Firefly                           ? 12
                                                                                          : 1;
                bool any = false;
                for (int n = 0; n < attempts && w.operations > 0; ++n) {
                    IVec3 q = p;
                    if (n) {
                        q.x += r.NextInt(8) - r.NextInt(8);
                        q.z += r.NextInt(8) - r.NextInt(8);
                        q.y += r.NextInt(4) - r.NextInt(4);
                    }
                    if (aquatic)
                        q.y = w.Surface(q.x, q.z, true);
                    if (!w.Inside(q) || !w.Raw(q) || !OpenFor(w, q, !aquatic, aquatic))
                        continue;
                    const auto ground = w.Get(q.Down());
                    if (kind == Feature::DeadBush && !blocks.Is(ground, Tag::Sand) &&
                        !blocks.Is(ground, Tag::Dirt) &&
                        blocks.NameOf(ground).find("terracotta") == std::string::npos)
                        continue;
                    if ((kind == Feature::Berry || kind == Feature::Melon || kind == Feature::Pumpkin ||
                         kind == Feature::Firefly || kind == Feature::Bamboo) &&
                        !blocks.Is(ground, Tag::Dirt) && !blocks.Is(ground, Tag::Mud) &&
                        !blocks.NameIs(ground, "minecraft:grass_block"))
                        continue;
                    if (kind == Feature::Reeds || kind == Feature::Cactus || kind == Feature::Bamboo) {
                        int len = kind == Feature::Bamboo ? 3 + r.NextInt(9) : 1 + r.NextInt(3);
                        for (int y = 0; y < len && w.operations > 0; ++y) {
                            auto at = q.Up(y);
                            if (!w.Inside(at) || !OpenFor(w, at, !aquatic, aquatic) ||
                                !CanSurvive(w, f.block, at))
                                break;
                            auto id = f.block;
                            if (!w.Set(at, id))
                                break;
                            any = true;
                        }
                    } else if (CanSurvive(w, f.block, q)) {
                        auto id = f.block;
                        if (kind == Feature::Berry && blocks.State(id, "growth"))
                            id = blocks.With(id, "growth", int32_t(3));
                        if (kind == Feature::Pickle && blocks.State(id, "cluster_count"))
                            id = blocks.With(id, "cluster_count", static_cast<int32_t>(r.NextInt(4)));
                        if (aquatic && blocks.Entry(id).waterloggable)
                            id = blocks.Flooded(id);
                        any |= w.Set(q, id);
                    }
                }
                return any;
            }
            case Feature::LegacyTrees: {
                // The legacy count logic uses two random draws and inset [1,15) positions.
                // Tree-choice weights and detailed decoration streams are approximations.
                const int initial = r.NextInt(10);
                const int n = initial == 0   ? static_cast<int>(r.NextFloat() * f.count)
                              : f.count >= 1 ? f.count + std::max(7, r.NextInt(10)) - 7
                                             : (r.NextFloat() < .1f ? 1 : 0);
                bool any = false;
                for (int i = 0; i < n && w.operations > 0; ++i) {
                    std::string selected = f.children.front().first;
                    if (f.children.size() == 2) {
                        if (r.NextInt(5) == 0)
                            selected = f.children.back().first;
                        else if (r.NextInt(10) == 0)
                            selected = "minecraft:fancy_oak_tree_feature";
                    }
                    const int z = p.z + 1 + r.NextInt(14), x = p.x + 1 + r.NextInt(14);
                    int y = w.Surface(x, z, false);
                    while (y > kMinY && (Blocks::Get().Is(w.Get({x, y - 1, z}), Tag::Leaves) ||
                                         Blocks::Get().Is(w.Get({x, y - 1, z}), Tag::Logs) ||
                                         Blocks::Get().Is(w.Get({x, y - 1, z}), Tag::Replaceable)))
                        --y;
                    IVec3 q{x, y, z};
                    if (Place(selected, q, w, r, depth + 1)) {
                        any = true;
                        Place("minecraft:scatter_leaf_litter_feature", q, w, r, depth + 1);
                    }
                }
                return any;
            }
            case Feature::Tree: {
                const auto& blocks = Blocks::Get();
                int h = f.minHeight;
                if (f.heightIntervals.empty())
                    h += r.NextInt(f.maxHeight - f.minHeight);
                else
                    for (int n : f.heightIntervals)
                        h += r.NextInt(n);
                auto soil = [&](IVec3 q) {
                    return Matches(f.ground, w.Get(q.Down()));
                };
                auto replace = [&](IVec3 q) {
                    return w.Inside(q) && w.Raw(q) && Matches(f.allowed, w.Get(q));
                };
                auto dirt = blocks.Id("minecraft:dirt");
                if (!soil(p) || p.y + h + 1 >= kMinY + kHeight)
                    return false;
                if (f.fallen) {
                    const int d = r.NextInt(4);
                    const IVec3 dir = Offset(static_cast<Direction>(d + 2));
                    if (!replace(p))
                        return false;
                    for (int i = 2; i <= h; ++i)
                        if (!soil(p + dir * i) || !replace(p + dir * i))
                            return false;
                    w.Set(p, f.block);
                    auto log = blocks.With(f.block, "pillar_axis", std::string(dir.x ? "x" : "z"));
                    for (int i = 2; i <= h; ++i)
                        w.Set(p + dir * i, log);
                    return true;
                }
                if (f.acacia) {
                    // The pack supplies lean/branch ranges and canopy radii, but
                    // not the native selection stream. Keep this path separate
                    // from generic and roofed trees.
                    const auto& a = *f.acacia;
                    const std::array<IVec3, 8> dirs{{{1, 0, 0},
                                                     {0, 0, 1},
                                                     {-1, 0, 0},
                                                     {0, 0, -1},
                                                     {1, 0, 1},
                                                     {-1, 0, 1},
                                                     {-1, 0, -1},
                                                     {1, 0, -1}}};
                    const int dir = r.NextInt(a.diagonal ? 8 : 4),
                              leanStart = std::min(h - 1, a.leanHeight.Sample(r)),
                              steps = a.leanSteps.Sample(r);
                    std::vector<IVec3> trunk;
                    trunk.reserve(h);
                    auto pos = p;
                    for (int y = 0; y < h; ++y) {
                        if (y >= leanStart && y - leanStart < steps)
                            pos = pos + dirs[dir];
                        auto q = IVec3{pos.x, p.y + y, pos.z};
                        if (!replace(q))
                            return false;
                        trunk.push_back(q);
                    }
                    std::vector<IVec3> branch;
                    if (r.NextFloat() < a.branchChance) {
                        const int bdir = (dir + 1 + r.NextInt(3)) % 4,
                                  from = std::max(0, h - 1 - a.branchPosition.Sample(r)),
                                  len = a.branchLength.Sample(r);
                        auto q = trunk[from];
                        for (int i = 0; i < len; ++i) {
                            q = q + dirs[bdir] + IVec3{0, 1, 0};
                            if (!replace(q)) {
                                branch.clear();
                                break;
                            }
                            branch.push_back(q);
                        }
                    }
                    if (blocks.NameIs(w.Get(p.Down()), "minecraft:grass_block"))
                        w.Set(p.Down(), dirt);
                    for (auto q : trunk)
                        w.Set(q, f.block);
                    for (auto q : branch)
                        w.Set(q, f.block);
                    auto canopy = [&](IVec3 q, int radius, BlockId leaf) {
                        for (int y = 0; y <= 1; ++y) {
                            const int rad = y ? std::max(1, radius - 2) : radius;
                            for (int x = -rad; x <= rad; ++x)
                                for (int z = -rad; z <= rad; ++z) {
                                    if (std::abs(x) == rad && std::abs(z) == rad && !y)
                                        continue;
                                    const auto at = q + IVec3{x, y, z};
                                    if (replace(at))
                                        w.Set(at, leaf);
                                }
                        }
                    };
                    canopy(trunk.back(), a.radius, f.leaf);
                    if (!branch.empty())
                        canopy(branch.back(), a.branchRadius, a.branchLeaf);
                    return true;
                }
                // A 2x2 roofed trunk needs four supported columns. Validate before writes.
                for (int x = 0; x < f.trunkWidth; ++x)
                    for (int z = 0; z < f.trunkWidth; ++z) {
                        auto base = p + IVec3{x, 0, z};
                        if (!soil(base))
                            return false;
                        for (int y = 0; y < h; ++y) {
                            const auto q = base.Up(y);
                            if (!replace(q))
                                return false;
                            if (w.roofedForest && Blocks::Get().Is(w.Get(q), Tag::Leaves))
                                return false;
                        }
                    }
                if (f.roofed && !f.vines && f.trunkWidth == 2) {
                    // Roofed trees use a two-column core with short vertical
                    // branch logs along its perimeter. The branch RNG begins
                    // four words after the trunk-height draws; keep the
                    // observed stream even while lean/top shape is approximate.
                    r.Skip(4);
                    for (int x = 0; x < 2; ++x)
                        for (int z = 0; z < 2; ++z) {
                            auto base = p + IVec3{x, 0, z};
                            if (blocks.NameIs(w.Get(base.Down()), "minecraft:grass_block"))
                                w.Set(base.Down(), dirt);
                            for (int y = 0; y < h; ++y)
                                w.Set(base.Up(y), f.block);
                        }
                    auto leaf = [&](IVec3 q) {
                        if (replace(q))
                            w.Set(q, f.leaf);
                    };
                    auto layer = [&](IVec3 base, int radius, int width, bool corners) {
                        for (int x = -radius; x < radius + width; ++x)
                            for (int z = -radius; z < radius + width; ++z) {
                                if (!corners && (x == -radius || x == radius + width - 1) &&
                                    (z == -radius || z == radius + width - 1))
                                    continue;
                                leaf(base + IVec3{x, 0, z});
                            }
                    };
                    layer(p.Up(h - 2), 3, 2, false);
                    layer(p.Up(h - 1), 3, 2, false);
                    layer(p.Up(h), 2, 2, false);
                    layer(p.Up(h + 1), 0, 2, true);
                    for (int x = -1; x <= 2; ++x)
                        for (int z = -1; z <= 2; ++z) {
                            if (x >= 0 && x < 2 && z >= 0 && z < 2)
                                continue;
                            if (r.NextInt(3) != 0)
                                continue;
                            const int len = 2 + r.NextInt(3);
                            auto branch = p + IVec3{x, h - 2, z};
                            for (int i = 0; i < len; ++i)
                                if (replace(branch.Down(i)))
                                    w.Set(branch.Down(i), f.block);
                            layer(branch, 2, 1, false);
                            layer(branch.Up(), 1, 1, true);
                        }
                    return true;
                }
                const int start = f.roofed ? h - 3 : f.conifer ? std::max(2, h / 3) : h - 3;
                for (int x = 0; x < f.trunkWidth; ++x)
                    for (int z = 0; z < f.trunkWidth; ++z) {
                        auto base = p + IVec3{x, 0, z};
                        if (blocks.NameIs(w.Get(base.Down()), "minecraft:grass_block"))
                            w.Set(base.Down(), dirt);
                        for (int y = 0; y < h; ++y)
                            w.Set(base.Up(y), f.block);
                    }
                for (int y = start; y <= h; ++y) {
                    int radius = f.roofed     ? (y == h       ? 1
                                                 : y == h - 1 ? 2
                                                              : 3)
                                 : f.conifer  ? std::min(f.radius, (h - y + 1) / 2)
                                 : f.fancy    ? (y == h ? 2 : 3)
                                 : y >= h - 1 ? 1
                                              : 2;
                    for (int dx = -radius; dx < radius + f.trunkWidth; ++dx)
                        for (int dz = -radius; dz < radius + f.trunkWidth; ++dz) {
                            bool corner = (dx == -radius || dx == radius + f.trunkWidth - 1) &&
                                          (dz == -radius || dz == radius + f.trunkWidth - 1);
                            if (corner && (y == h || r.NextBoolean()))
                                continue;
                            auto q = p + IVec3{dx, y, dz};
                            if (replace(q))
                                w.Set(q, f.leaf);
                        }
                }
                if (f.vines) {
                    const auto vine = blocks.Id("minecraft:vine");
                    for (int y = 1; y < h; ++y)
                        for (auto dir :
                             {Direction::North, Direction::South, Direction::West, Direction::East}) {
                            auto offset = Offset(dir);
                            int mask = dir == Direction::North   ? 1
                                       : dir == Direction::South ? 4
                                       : dir == Direction::West  ? 8
                                                                 : 2;
                            for (int i = 0; i < f.trunkWidth; ++i) {
                                auto q = p + IVec3{offset.x < 0   ? -1
                                                   : offset.x > 0 ? f.trunkWidth
                                                                  : i,
                                                   y,
                                                   offset.z < 0   ? -1
                                                   : offset.z > 0 ? f.trunkWidth
                                                                  : i};
                                if (replace(q) && r.NextInt(7) < 6)
                                    w.Set(q, blocks.With(vine, "vine_direction_bits", int32_t(mask)));
                            }
                        }
                }
                return true;
            }
            }
            return false;
        }
        void Decorate(ChunkPos dst, const ChunkColumn* const* region, ChunkColumn& out) const {
            // The large vanilla veins can reach two chunks west/north of the
            // destination because their center has a positive eight-block offset.
            for (int dz = -2; dz <= 1; ++dz)
                for (int dx = -2; dx <= 1; ++dx) {
                    const auto* source = region[DecorationSlot(dx, dz)];
                    if (!source)
                        continue;
                    const bool outer = dx == -2 || dz == -2;
                    const ChunkPos src{dst.x + dx, dst.z + dz};
                    RegionView view(dst, src, region, out);
                    const uint32_t base = DecorationSeed(seed, multipliers, src.x, src.z);
                    const auto biomes = source->DecorationBiomes();
                    auto run = [&](const Rule& rule, int biome, IVec3* lastOrigin = nullptr) {
                        if (view.operations <= 0)
                            return;
                        if (outer) {
                            const auto feature = features.find(rule.feature);
                            if (feature == features.end() || feature->second.kind != Feature::Ore)
                                return;
                        }
                        if (biome >= 0 && !rule.biomes[biome])
                            return;
                        const uint32_t ruleSeed = FeatureRuleSeed(base, rule.salt);
                        MersenneTwister r(ruleSeed), featureRandom(ruleSeed);
                        if (!rule.distribution.Passes(r))
                            return;
                        for (int i = 0, n = Iterations(
                                            rule.distribution,
                                            lastOrigin ? *lastOrigin : IVec3{src.x * 16, 0, src.z * 16}, r);
                             i < n && view.operations > 0; ++i) {
                            IVec3 p = Sample(rule.distribution, {src.x * 16, 0, src.z * 16}, view, r);
                            view.roofedForest =
                                rule.id == "minecraft:roofed_forest_surface_roofed_tree_feature_rules";
                            if (view.roofedForest) {
                                // The forest rule uses the original terrain height, not
                                // the top of leaves and logs placed by earlier attempts.
                                if (const auto* raw = view.Raw(p))
                                    for (int y = kMinY + kHeight - 1; y >= kMinY; --y)
                                        if (!Blocks::Get().IsAir(raw->Get(p.x & 15, y, p.z & 15))) {
                                            p.y = y + 1;
                                            break;
                                        }
                            }
                            int b = view.Biome(p, !rule.volumeBiome && (rule.pass < BeforeUnderground ||
                                                                        rule.pass > AfterUnderground));
                            if (b >= 0 && b < 256 && rule.biomes[b] && (biome < 0 || b == biome)) {
                                if (lastOrigin)
                                    *lastOrigin = p;
                                Place(rule.feature, p, view, featureRandom, 0);
                            }
                        }
                    };
                    for (int pass = First; pass <= AfterSurface; ++pass) {
                        if (pass == Underground) {
                            // BDS starts a fresh feature stream for each biome/rule pair.
                            for (int biome : biomes)
                                for (const auto& rule : rules)
                                    if (rule.pass == pass)
                                        run(rule, biome);
                        } else if (!outer && pass == AfterSurface) {
                            // Molang rule iteration counts inherit the previous
                            // eligible origin in this biome/pass. Scatter coordinates
                            // still start at the chunk origin; reset both streams for
                            // each rule, as for underground placement.
                            for (int biome : biomes) {
                                IVec3 lastOrigin{src.x * 16, 0, src.z * 16};
                                for (const auto& rule : rules)
                                    if (rule.pass == pass)
                                        run(rule, biome, &lastOrigin);
                            }
                        } else if (!outer) {
                            // Restart the rule stream per eligible biome in the
                            // remaining passes as well, rather than sharing shape
                            // draws across unrelated biome regions.
                            for (int biome : biomes)
                                for (const auto& rule : rules)
                                    if (rule.pass == pass)
                                        run(rule, biome);
                        }
                    }
                }
        }
    };
    FeatureDecorator::FeatureDecorator(int64_t seed, const Pack& pack)
        : impl(std::make_unique<Impl>(seed, pack)) {}
    FeatureDecorator::~FeatureDecorator() = default;
    size_t FeatureDecorator::RuleCount() const {
        return impl->rules.size();
    }
    size_t FeatureDecorator::UnsupportedRuleCount() const {
        return impl->unsupported;
    }
    size_t FeatureDecorator::NativeTemplateCount() const {
        return std::ranges::count_if(impl->features, [](const auto& f) {
            return f.second.kind == Feature::Template;
        });
    }
    void FeatureDecorator::Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const {
        impl->Decorate(pos, region, out);
    }
}
