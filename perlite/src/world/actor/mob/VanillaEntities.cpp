#include "world/actor/mob/VanillaEntities.hpp"
#include "world/actor/mob/NativeMobRules.hpp"

#include "util/FileIo.hpp"
#include "util/Json.hpp"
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
        bool Amount(json::View v, float& out) {
            if (v.isNumber()) {
                out = static_cast<float>(v.number());
                return true;
            }
            if (v.isArray() && v.size() >= 2) {
                out = static_cast<float>((v[0].number() + v[1].number()) / 2);
                return true;
            }
            if (v.isObject()) {
                if (v["range_min"].isNumber() && v["range_max"].isNumber()) {
                    out = static_cast<float>((v["range_min"].number() + v["range_max"].number()) / 2);
                    return true;
                }
                if (v["min"].isNumber() && v["max"].isNumber()) {
                    out = static_cast<float>((v["min"].number() + v["max"].number()) / 2);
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

        Parts Read(json::View components) {
            Parts p;
            if (!components.isObject())
                return p;
            if (json::View box = components["minecraft:collision_box"]; box.isObject()) {
                p.hasBox = true;
                p.width = static_cast<float>(box["width"].number(0.6));
                p.height = static_cast<float>(box["height"].number(1.8));
            }
            if (json::View scale = components["minecraft:scale"]; scale.isObject())
                p.hasScale = Amount(scale["value"], p.scale);
            if (json::View health = components["minecraft:health"]; health.isObject()) {
                if (health["max"].isNumber())
                    p.hasHealth = Amount(health["max"], p.health);
                else
                    p.hasHealth = Amount(health["value"], p.health);
            }
            if (json::View move = components["minecraft:movement"]; move.isObject())
                p.hasSpeed = Amount(move["value"], p.speed);
            if (json::View attack = components["minecraft:attack"]; attack.isObject())
                p.hasDamage = Amount(attack["damage"], p.damage);
            if (json::View variant = components["minecraft:variant"]; variant.isObject()) {
                p.hasVariant = variant["value"].isNumber();
                p.variant = static_cast<int>(variant["value"].int64());
            }
            return p;
        }

        // Evaluate only player-family predicates. Unsupported predicates stay unknown,
        // so conditional goals are not accidentally promoted into unconditional targets.
        std::optional<bool> PlayerFilter(json::View f) {
            if (!f.isObject())
                return {};
            if (f["test"].str() == "is_family") {
                const auto& subject = f["subject"];
                if (subject.str() != "other" && subject.int64(-1) != 1)
                    return {};
                if (!f["value"].isString())
                    return {};
                bool player = f["value"].str() == "player";
                // Only infer the player family positively, not every other family.
                // E.g. players are also members of the mob family in some predicates.
                const auto& op = f["operator"];
                const auto text = op.str("==");
                if (op.isNumber() && op.int64() != 0)
                    return {};
                if (text != "==" && text != "equals")
                    return {};
                if (player)
                    return true;
                return {};
            }
            for (const char* key : {"any_of", "OR", "all_of", "AND"}) {
                const auto& children = f[key];
                if (!children.isArray() || children.empty())
                    continue;
                const bool any = std::string_view(key) == "any_of" || std::string_view(key) == "OR";
                bool unknown = false;
                for (const auto& child : children.items()) {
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
        VanillaRangedAttack Ranged(json::View v) {
            VanillaRangedAttack r;
            if (!v.isObject() || v.contains("burst_shots") || v.contains("charge_shoot_trigger"))
                return r;
            double radius = v["attack_radius"].number(v["attack_range"]["max"].number());
            if (radius > 0 && radius <= 128)
                r.radius = static_cast<float>(radius);
            const auto& interval = v["attack_interval"];
            const auto& min = interval.isObject() ? interval["min"]
                              : interval.isNull() ? v["attack_interval_min"]
                                                  : interval;
            const auto& max = interval.isObject() ? interval["max"]
                              : interval.isNull() ? v["attack_interval_max"]
                                                  : interval;
            if (min.isNumber() && max.isNumber()) {
                r.minTicks = Ticks(min.number());
                r.maxTicks = Ticks(max.number());
                if (r.minTicks <= 0 || r.maxTicks < r.minTicks)
                    r.minTicks = r.maxTicks = 0;
            }
            return r;
        }
        VanillaBrain ReadBrain(json::View entity) {
            VanillaBrain b;
            const auto& base = entity["components"];
            const auto& target = base["minecraft:behavior.nearest_attackable_target"];
            for (const auto& type : target["entity_types"].items()) {
                auto match = PlayerFilter(type["filters"]);
                if (!match || !*match)
                    continue;
                double radius = type["max_dist"].number(target["within_radius"].number());
                if (radius > 0 && radius <= 128)
                    b.playerRange = static_cast<float>(radius);
                b.mustSee = type["must_see"].boolean(target["must_see"].boolean(true));
                if (target["must_see_forget_duration"].isNumber())
                    b.forgetTicks = Ticks(target["must_see_forget_duration"].number());
                break;
            }
            const auto& stroll = base["minecraft:behavior.random_stroll"];
            double speed = stroll["speed_multiplier"].number(1);
            if (speed > 0 && speed <= 4)
                b.strollSpeed = static_cast<float>(speed);
            int64_t interval = stroll["interval"].int64();
            if (interval > 0 && interval <= 72000)
                b.strollInterval = static_cast<int>(interval);
            b.ranged = Ranged(base["minecraft:behavior.ranged_attack"]);
            const auto& groups = entity["component_groups"];
            // These named groups are the standard skeleton family difficulty modes.
            const std::string id = entity["description"]["identifier"].str();
            const auto& melee = base["minecraft:behavior.melee_attack"];
            auto bounded = [](double value, double lo, double hi, double fallback) {
                return std::isfinite(value) && value >= lo && value <= hi ? value : fallback;
            };
            b.meleeReach = static_cast<float>(bounded(melee["reach_multiplier"].number(1), 0, 5, 1));
            b.meleeSpeed = static_cast<float>(bounded(melee["speed_multiplier"].number(1), 0.1, 4, 1));
            const int cooldown = Ticks(melee["cooldown_time"].number(1));
            if (cooldown > 0)
                b.meleeCooldown = cooldown;
            const auto& swell = base["minecraft:behavior.swell"];
            b.swellStart = static_cast<float>(bounded(swell["start_distance"].number(2.5), 0.1, 16, 2.5));
            b.swellStop = static_cast<float>(bounded(swell["stop_distance"].number(6), b.swellStart, 32, 6));
            if (id == "minecraft:creeper") {
                const int fuse =
                    Ticks(groups["minecraft:exploding"]["minecraft:explode"]["fuse_length"].number(1.5));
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
        VanillaAnimal ReadAnimal(json::View entity) {
            VanillaAnimal a;
            const auto seconds = [](double s, int fallback) {
                return std::isfinite(s) && s > 0 ? static_cast<int>(std::clamp(s * 20, 1.0, 1728000.0))
                                                 : fallback;
            };
            auto foods = [](json::View v, auto&& fn) {
                if (v.isArray()) {
                    for (const auto& item : v.items())
                        fn(item);
                } else if (v.isString() || v.isObject())
                    fn(v);
            };
            auto read = [&](json::View group) {
                const auto& age = group["minecraft:ageable"];
                if (age.isObject()) {
                    a.growTicks = seconds(age["duration"].number(1200), 24000);
                    bool pause = false, reset = false;
                    foods(age["pause_growth_items"], [&](const auto& f) {
                        if (AnimalItem(f.isString() ? f.str() : f["item"].str()) ==
                            "minecraft:golden_dandelion")
                            pause = true;
                    });
                    foods(age["reset_growth_items"], [&](const auto& f) {
                        if (AnimalItem(f.isString() ? f.str() : f["item"].str()) ==
                            "minecraft:golden_dandelion")
                            reset = true;
                    });
                    a.goldenDandelion |= pause && reset;
                    foods(age["feed_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.isString() ? f.str() : f["item"].str());
                        if (!n.empty())
                            a.feed.push_back(
                                {n, static_cast<float>(std::clamp(f["growth"].number(.1), 0.0, 1.0))});
                    });
                }
                const auto& breed = group["minecraft:breedable"];
                if (breed.isObject() && !breed["causes_pregnancy"].boolean() &&
                    breed["breeds_with"].isObject() &&
                    breed["breeds_with"][entity["description"]["identifier"].str()].isObject()) {
                    a.requireTame = breed["require_tame"].boolean();
                    a.requireFullHealth = breed["require_full_health"].boolean();
                    a.allowSitting = breed["allow_sitting"].boolean();
                    a.breedCooldown = seconds(breed["breed_cooldown"].number(300), 6000);
                    foods(breed["breed_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.isString() ? f.str() : f["item"].str());
                        if (!n.empty())
                            a.breed.push_back(n);
                    });
                }
                const auto& tame = group["minecraft:tameable"];
                if (tame.isObject()) {
                    a.tameChance = static_cast<float>(std::clamp(tame["probability"].number(1), 0.0, 1.0));
                    foods(tame["tame_items"], [&](const auto& f) {
                        auto n = AnimalItem(f.isString() ? f.str() : f["item"].str());
                        if (!n.empty())
                            a.tame.push_back(n);
                    });
                }
                foods(group["minecraft:healable"]["items"], [&](const auto& f) {
                    auto n = AnimalItem(f["item"].str());
                    if (!n.empty())
                        a.heal.push_back(
                            {n, static_cast<float>(std::clamp(f["heal_amount"].number(), 0.0, 1000.0))});
                });
            };
            read(entity["components"]);
            for (const auto& [name, group] : entity["component_groups"].members()) {
                read(group);
                if (name.find("cat_tame") != std::string::npos ||
                    name.find("increased_max_health") != std::string::npos)
                    a.tameHealth =
                        std::max(a.tameHealth, static_cast<float>(group["minecraft:health"]["max"].number()));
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
        const auto document = json::Document::Parse(StripComments(text));
        const json::View root = json::Root(document);
        if (!document)
            return false;
        json::View entity = root["minecraft:entity"];
        if (!entity.isObject())
            return false;
        out = VanillaEntity{};
        out.identifier = entity["description"]["identifier"].str();
        if (out.identifier.empty())
            return false;

        out.brain = ReadBrain(entity);
        out.animal = ReadAnimal(entity);
        const Parts base = Read(entity["components"]);
        Parts adult = base, baby;
        bool haveBaby = false;
        json::View groups = entity["component_groups"];
        if (groups.isObject()) {
            for (const auto& [rawName, group] : groups.members()) {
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
