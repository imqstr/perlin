#include "world/actor/mob/VanillaEntities.hpp"
#include "world/actor/mob/NativeMobRules.hpp"

#include "util/FileIo.hpp"
#include "common/Json.hpp"
#include "common/Log.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <cmath>
#include <optional>

namespace perlin::server {
    namespace fs = std::filesystem;

    namespace {
        // The pack's files carry // and /* */ comments, which strict JSON does not allow.
        std::string StripComments(const std::string& in) {
            std::string out;
            out.reserve(in.size());
            bool inString = false;
            for (size_t i = 0; i < in.size(); i++) {
                const char c = in[i];
                if (inString) {
                    out += c;
                    if (c == '\\' && i + 1 < in.size())
                        out += in[++i];
                    else if (c == '"')
                        inString = false;
                    continue;
                }
                if (c == '"') {
                    inString = true;
                    out += c;
                } else if (c == '/' && i + 1 < in.size() && in[i + 1] == '/') {
                    while (i < in.size() && in[i] != '\n')
                        i++;
                    out += '\n';
                } else if (c == '/' && i + 1 < in.size() && in[i + 1] == '*') {
                    i += 2;
                    while (i + 1 < in.size() && !(in[i] == '*' && in[i + 1] == '/'))
                        i++;
                    i++;
                } else {
                    out += c;
                }
            }
            return out;
        }

        // A number, a [min, max] pair or a {range_min, range_max} object; ranges give their middle.
        bool Amount(const json::Value& v, float& out) {
            if (v.kind == json::Value::Kind::Number) {
                out = static_cast<float>(v.Number());
                return true;
            }
            if (v.IsArray() && v.Size() >= 2) {
                out = static_cast<float>((v[0].Number() + v[1].Number()) / 2);
                return true;
            }
            if (v.IsObject()) {
                if (v["range_min"].kind == json::Value::Kind::Number &&
                    v["range_max"].kind == json::Value::Kind::Number) {
                    out = static_cast<float>((v["range_min"].Number() + v["range_max"].Number()) / 2);
                    return true;
                }
                if (v["min"].kind == json::Value::Kind::Number &&
                    v["max"].kind == json::Value::Kind::Number) {
                    out = static_cast<float>((v["min"].Number() + v["max"].Number()) / 2);
                    return true;
                }
            }
            return false;
        }

        struct Parts {
            bool hasBox = false, hasScale = false, hasHealth = false, hasSpeed = false, hasDamage = false,
                 hasVariant = false;
            float width = 0, height = 0, scale = 1, health = 0, speed = 0, damage = 0;
            int variant = 0;
        };

        Parts Read(const json::Value& components) {
            Parts p;
            if (!components.IsObject())
                return p;
            if (const json::Value& box = components["minecraft:collision_box"]; box.IsObject()) {
                p.hasBox = true;
                p.width = static_cast<float>(box["width"].Number(0.6));
                p.height = static_cast<float>(box["height"].Number(1.8));
            }
            if (const json::Value& scale = components["minecraft:scale"]; scale.IsObject())
                p.hasScale = Amount(scale["value"], p.scale);
            if (const json::Value& health = components["minecraft:health"]; health.IsObject()) {
                if (health["max"].kind == json::Value::Kind::Number)
                    p.hasHealth = Amount(health["max"], p.health);
                else
                    p.hasHealth = Amount(health["value"], p.health);
            }
            if (const json::Value& move = components["minecraft:movement"]; move.IsObject())
                p.hasSpeed = Amount(move["value"], p.speed);
            if (const json::Value& attack = components["minecraft:attack"]; attack.IsObject())
                p.hasDamage = Amount(attack["damage"], p.damage);
            if (const json::Value& variant = components["minecraft:variant"]; variant.IsObject()) {
                p.hasVariant = variant["value"].kind == json::Value::Kind::Number;
                p.variant = static_cast<int>(variant["value"].Int());
            }
            return p;
        }

        // Evaluate only player-family predicates. Unsupported predicates stay unknown,
        // so conditional goals are not accidentally promoted into unconditional targets.
        std::optional<bool> PlayerFilter(const json::Value& f) {
            if (!f.IsObject())
                return {};
            if (f["test"].String() == "is_family") {
                const auto& subject = f["subject"];
                if (subject.String() != "other" && subject.Int(-1) != 1)
                    return {};
                if (!f["value"].IsString())
                    return {};
                bool player = f["value"].text == "player";
                // Only infer the player family positively, not every other family.
                // E.g. players are also members of the mob family in some predicates.
                const auto& op = f["operator"];
                const auto text = op.String("==");
                if (op.kind == json::Value::Kind::Number && op.Int() != 0)
                    return {};
                if (text != "==" && text != "equals")
                    return {};
                if (player)
                    return true;
                return {};
            }
            for (const char* key : {"any_of", "OR", "all_of", "AND"}) {
                const auto& children = f[key];
                if (!children.IsArray() || children.items.empty())
                    continue;
                const bool any = std::string_view(key) == "any_of" || std::string_view(key) == "OR";
                bool unknown = false;
                for (const auto& child : children.items) {
                    auto match = PlayerFilter(child);
                    if (!match)
                        unknown = true;
                    else if (*match == any)
                        return any;
                }
                if (unknown)
                    return {};
                return !any;
            }
            return {};
        }
        int Ticks(double seconds) {
            return std::isfinite(seconds) && seconds >= 0 && seconds <= 3600
                       ? static_cast<int>(std::lround(seconds * 20))
                       : 0;
        }
        VanillaRangedAttack Ranged(const json::Value& v) {
            VanillaRangedAttack r;
            if (!v.IsObject() || v.members.contains("burst_shots") ||
                v.members.contains("charge_shoot_trigger"))
                return r;
            double radius = v["attack_radius"].Number(v["attack_range"]["max"].Number());
            if (radius > 0 && radius <= 128)
                r.radius = static_cast<float>(radius);
            const auto& interval = v["attack_interval"];
            const auto& min = interval.IsObject() ? interval["min"]
                              : interval.IsNull() ? v["attack_interval_min"]
                                                  : interval;
            const auto& max = interval.IsObject() ? interval["max"]
                              : interval.IsNull() ? v["attack_interval_max"]
                                                  : interval;
            if (min.kind == json::Value::Kind::Number && max.kind == json::Value::Kind::Number) {
                r.minTicks = Ticks(min.Number());
                r.maxTicks = Ticks(max.Number());
                if (r.minTicks <= 0 || r.maxTicks < r.minTicks)
                    r.minTicks = r.maxTicks = 0;
            }
            return r;
        }
        VanillaBrain ReadBrain(const json::Value& entity) {
            VanillaBrain b;
            const auto& base = entity["components"];
            const auto& target = base["minecraft:behavior.nearest_attackable_target"];
            for (const auto& type : target["entity_types"].items) {
                auto match = PlayerFilter(type["filters"]);
                if (!match || !*match)
                    continue;
                double radius = type["max_dist"].Number(target["within_radius"].Number());
                if (radius > 0 && radius <= 128)
                    b.playerRange = static_cast<float>(radius);
                b.mustSee = type["must_see"].Bool(target["must_see"].Bool(true));
                if (target["must_see_forget_duration"].kind == json::Value::Kind::Number)
                    b.forgetTicks = Ticks(target["must_see_forget_duration"].Number());
                break;
            }
            const auto& stroll = base["minecraft:behavior.random_stroll"];
            double speed = stroll["speed_multiplier"].Number(1);
            if (speed > 0 && speed <= 4)
                b.strollSpeed = static_cast<float>(speed);
            int64_t interval = stroll["interval"].Int();
            if (interval > 0 && interval <= 72000)
                b.strollInterval = static_cast<int>(interval);
            b.ranged = Ranged(base["minecraft:behavior.ranged_attack"]);
            const auto& groups = entity["component_groups"];
            // These named groups are the standard skeleton family difficulty modes.
            const std::string id = entity["description"]["identifier"].String();
            const auto& melee = base["minecraft:behavior.melee_attack"];
            auto bounded = [](double value, double lo, double hi, double fallback) {
                return std::isfinite(value) && value >= lo && value <= hi ? value : fallback;
            };
            b.meleeReach = static_cast<float>(bounded(melee["reach_multiplier"].Number(1), 0, 5, 1));
            b.meleeSpeed = static_cast<float>(bounded(melee["speed_multiplier"].Number(1), 0.1, 4, 1));
            const int cooldown = Ticks(melee["cooldown_time"].Number(1));
            if (cooldown > 0)
                b.meleeCooldown = cooldown;
            const auto& swell = base["minecraft:behavior.swell"];
            b.swellStart = static_cast<float>(bounded(swell["start_distance"].Number(2.5), 0.1, 16, 2.5));
            b.swellStop = static_cast<float>(bounded(swell["stop_distance"].Number(6), b.swellStart, 32, 6));
            if (id == "minecraft:creeper") {
                const int fuse =
                    Ticks(groups["minecraft:exploding"]["minecraft:explode"]["fuse_length"].Number(1.5));
                if (fuse > 0)
                    b.fuseTicks = fuse;
            }
            if (id == "minecraft:skeleton" || id == "minecraft:stray" || id == "minecraft:bogged" ||
                id == "minecraft:parched") {
                auto normal = Ranged(groups["minecraft:ranged_attack"]["minecraft:behavior.ranged_attack"]);
                if (normal.radius || normal.minTicks)
                    b.ranged = normal;
                b.hardRanged =
                    Ranged(groups["minecraft:ranged_attack_hard"]["minecraft:behavior.ranged_attack"]);
            }
            return b;
        }

        std::string AnimalItem(std::string name) {
            if (name.starts_with("minecraft:"))
                name.erase(0, 10);
            if (name == "fish")
                name = "cod";
            else if (name == "cooked_fish")
                name = "cooked_cod";
            else if (name == "clownfish")
                name = "tropical_fish";
            else if (name == "muttonRaw")
                name = "mutton";
            else if (name == "muttonCooked")
                name = "cooked_mutton";
            else if (name == "appleEnchanted")
                name = "enchanted_golden_apple";
            return name.empty() ? name : "minecraft:" + name;
        }
        VanillaAnimal ReadAnimal(const json::Value& entity) {
            VanillaAnimal a;
            const auto seconds = [](double s, int fallback) {
                return std::isfinite(s) && s > 0 ? static_cast<int>(std::clamp(s * 20, 1.0, 1728000.0))
                                                 : fallback;
            };
            auto foods = [](const json::Value& v, auto&& fn) {
                if (v.IsArray()) {
                    for (const auto& item : v.items)
                        fn(item);
                } else if (v.IsString() || v.IsObject())
                    fn(v);
            };
            auto read = [&](const json::Value& group) {
                const auto& age = group["minecraft:ageable"];
                if (age.IsObject()) {
                    a.growTicks = seconds(age["duration"].Number(1200), 24000);
                    bool pause = false, reset = false;
                    foods(age["pause_growth_items"], [&](const auto& f) {
                        if (AnimalItem(f.IsString() ? f.String() : f["item"].String()) ==
                            "minecraft:golden_dandelion")
                            pause = true;
                    });
                    foods(age["reset_growth_items"], [&](const auto& f) {
                        if (AnimalItem(f.IsString() ? f.String() : f["item"].String()) ==
                            "minecraft:golden_dandelion")
                            reset = true;
                    });
                    a.goldenDandelion |= pause && reset;
                    foods(age["feed_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.IsString() ? f.String() : f["item"].String());
                        if (!n.empty())
                            a.feed.push_back(
                                {n, static_cast<float>(std::clamp(f["growth"].Number(.1), 0.0, 1.0))});
                    });
                }
                const auto& breed = group["minecraft:breedable"];
                if (breed.IsObject() && !breed["causes_pregnancy"].Bool() &&
                    breed["breeds_with"].IsObject() &&
                    breed["breeds_with"][entity["description"]["identifier"].String()].IsObject()) {
                    a.requireTame = breed["require_tame"].Bool();
                    a.requireFullHealth = breed["require_full_health"].Bool();
                    a.allowSitting = breed["allow_sitting"].Bool();
                    a.breedCooldown = seconds(breed["breed_cooldown"].Number(300), 6000);
                    foods(breed["breed_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.IsString() ? f.String() : f["item"].String());
                        if (!n.empty())
                            a.breed.push_back(n);
                    });
                }
                const auto& tame = group["minecraft:tameable"];
                if (tame.IsObject()) {
                    a.tameChance = static_cast<float>(std::clamp(tame["probability"].Number(1), 0.0, 1.0));
                    foods(tame["tame_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.IsString() ? f.String() : f["item"].String());
                        if (!n.empty())
                            a.tame.push_back(n);
                    });
                }
                foods(group["minecraft:healable"]["items"], [&](const auto& f) {
                    auto n = AnimalItem(f["item"].String());
                    if (!n.empty())
                        a.heal.push_back(
                            {n, static_cast<float>(std::clamp(f["heal_amount"].Number(), 0.0, 1000.0))});
                });
            };
            read(entity["components"]);
            for (const auto& [name, group] : entity["component_groups"].members) {
                read(group);
                if (name.find("cat_tame") != std::string::npos ||
                    name.find("increased_max_health") != std::string::npos)
                    a.tameHealth =
                        std::max(a.tameHealth, static_cast<float>(group["minecraft:health"]["max"].Number()));
            }
            return a;
        }

        bool Contains(const std::string& haystack, const char* needle) {
            return haystack.find(needle) != std::string::npos;
        }
    }

    VanillaEntities& VanillaEntities::Instance() {
        static VanillaEntities instance;
        return instance;
    }

    bool VanillaEntities::ParseEntity(const std::string& text, VanillaEntity& out) {
        json::Value root;
        if (!json::Parse(StripComments(text), root))
            return false;
        const json::Value& entity = root["minecraft:entity"];
        if (!entity.IsObject())
            return false;
        out = VanillaEntity{};
        out.identifier = entity["description"]["identifier"].String();
        if (out.identifier.empty())
            return false;

        out.brain = ReadBrain(entity);
        out.animal = ReadAnimal(entity);
        const Parts base = Read(entity["components"]);
        Parts adult = base, baby;
        bool haveBaby = false;
        const json::Value& groups = entity["component_groups"];
        if (groups.IsObject()) {
            for (const auto& [rawName, group] : groups.members) {
                const std::string name = str::Lower(rawName);
                const Parts g = Read(group);
                // Size classes: a group that sets the variant the client sizes the model from, plus
                // its own collision box (slime, magma cube).
                if (g.hasVariant && g.hasBox &&
                    (Contains(name, "large") || Contains(name, "medium") || Contains(name, "small") ||
                     Contains(name, "size"))) {
                    VanillaSize size;
                    size.variant = g.variant;
                    size.width = g.width;
                    size.height = g.height;
                    size.health = g.hasHealth ? g.health : 0;
                    size.damage = g.hasDamage ? g.damage : -1;
                    out.sizes.push_back(size);
                    continue;
                }
                // Coats picked at spawn (rabbits). Desert and salt-and-pepper coats belong to their
                // biomes, so they are not picked at random.
                if (g.hasVariant && Contains(name, "coat") && !Contains(name, "desert") &&
                    !Contains(name, "salt"))
                    out.variants.push_back(g.variant);
                if (Contains(name, "baby") && !haveBaby) {
                    baby = g;
                    haveBaby = true;
                } else if (Contains(name, "adult")) {
                    if (g.hasBox) {
                        adult.hasBox = true;
                        adult.width = g.width;
                        adult.height = g.height;
                    }
                    if (g.hasScale) {
                        adult.hasScale = true;
                        adult.scale = g.scale;
                    }
                    if (g.hasHealth) {
                        adult.hasHealth = true;
                        adult.health = g.health;
                    }
                    if (g.hasSpeed) {
                        adult.hasSpeed = true;
                        adult.speed = g.speed;
                    }
                    if (g.hasDamage) {
                        adult.hasDamage = true;
                        adult.damage = g.damage;
                    }
                }
            }
        }
        std::ranges::sort(out.sizes, {}, &VanillaSize::variant);
        std::ranges::sort(out.variants);
        out.variants.erase(std::unique(out.variants.begin(), out.variants.end()), out.variants.end());

        if (adult.hasBox) {
            out.width = adult.width;
            out.height = adult.height;
        }
        out.scale = adult.hasScale ? adult.scale : 1.0f;
        if (adult.hasHealth)
            out.health = adult.health;
        if (adult.hasSpeed)
            out.speed = adult.speed;
        if (adult.hasDamage)
            out.damage = adult.damage;
        if (haveBaby) {
            if (baby.hasBox) {
                out.babyWidth = baby.width;
                out.babyHeight = baby.height;
            }
            if (baby.hasScale)
                out.babyScale = baby.scale;
        }
        // Size classes replace the single box: the largest is the default.
        if (!out.sizes.empty() && out.width == 0) {
            out.width = out.sizes.back().width;
            out.height = out.sizes.back().height;
        }
        return true;
    }

    size_t VanillaEntities::LoadBuiltin() {
        entities = NativeMobRules();
        return entities.size();
    }

    size_t VanillaEntities::Load(const std::string& behaviorPackDir) {
        entities.clear();
        std::error_code ec;
        const fs::path dir = fs::path(behaviorPackDir) / "entities";
        if (behaviorPackDir.empty() || !fs::is_directory(dir, ec))
            return 0;
        size_t failed = 0;
        for (const auto& e : fs::recursive_directory_iterator(dir, ec)) {
            if (!e.is_regular_file() || e.path().extension() != ".json")
                continue;
            std::string text;
            VanillaEntity entity;
            if (!file::Read(e.path(), text) || !ParseEntity(text, entity)) {
                failed++;
                continue;
            }
            entities[entity.identifier] = std::move(entity);
        }
        if (failed)
            LogWarn("Vanilla behavior pack: " + std::to_string(failed) + " entity file(s) could not be read");
        return entities.size();
    }

    const VanillaEntity* VanillaEntities::Get(const std::string& identifier) const {
        const auto it = entities.find(identifier);
        return it == entities.end() ? nullptr : &it->second;
    }
}
