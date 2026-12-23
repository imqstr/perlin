#include "world/actor/ActorInternal.hpp"

namespace perlin::server {
    namespace {
        constexpr std::array<std::string_view, 16> colors = {
            "white",      "orange", "magenta", "light_blue", "yellow", "lime",  "pink", "gray",
            "light_gray", "cyan",   "purple",  "blue",       "brown",  "green", "red",  "black"};
        bool Supported(std::string_view id) {
            return id == "minecraft:cow" || id == "minecraft:sheep" || id == "minecraft:pig" ||
                   id == "minecraft:chicken" || id == "minecraft:mooshroom" || id == "minecraft:goat" ||
                   id == "minecraft:rabbit" || id == "minecraft:wolf" || id == "minecraft:cat";
        }
        const VanillaAnimal* Rules(const Mob& m) {
            if (!Supported(m.def->id))
                return nullptr;
            if (const auto* v = VanillaEntities::Instance().Get(m.def->id);
                v && v->animal.growTicks > 0 && !v->animal.breed.empty())
                return &v->animal;
            static const auto fallback = [] {
                std::unordered_map<std::string, VanillaAnimal> out;
                auto add = [&](std::string n, std::initializer_list<const char*> items) {
                    auto& a = out["minecraft:" + n];
                    a.growTicks = 24000;
                    a.goldenDandelion = true;
                    for (auto* i : items) {
                        a.breed.push_back(std::string("minecraft:") + i);
                        a.feed.push_back({a.breed.back(), .1f});
                    }
                    return &a;
                };
                for (auto* n : {"cow", "sheep", "mooshroom", "goat"})
                    add(n, {"wheat"});
                add("pig", {"carrot", "beetroot", "potato"});
                add("chicken", {"wheat_seeds", "beetroot_seeds", "melon_seeds", "pumpkin_seeds",
                                "pitcher_pod", "torchflower_seeds"});
                add("rabbit", {"golden_carrot", "carrot", "dandelion"});
                auto* wolf = add("wolf", {"chicken", "cooked_chicken", "beef", "cooked_beef", "mutton",
                                          "cooked_mutton", "porkchop", "cooked_porkchop", "rabbit",
                                          "cooked_rabbit", "rotten_flesh"});
                wolf->tame = {"minecraft:bone"};
                wolf->tameChance = .33f;
                wolf->tameHealth = 40;
                wolf->requireTame = true;
                wolf->requireFullHealth = true;
                for (auto [n, h] :
                     std::initializer_list<std::pair<const char*, float>>{{"chicken", 4},
                                                                          {"cooked_chicken", 12},
                                                                          {"beef", 6},
                                                                          {"cooked_beef", 16},
                                                                          {"mutton", 4},
                                                                          {"cooked_mutton", 12},
                                                                          {"porkchop", 6},
                                                                          {"cooked_porkchop", 16},
                                                                          {"rabbit", 6},
                                                                          {"cooked_rabbit", 10},
                                                                          {"rotten_flesh", 4},
                                                                          {"cod", 4},
                                                                          {"salmon", 4},
                                                                          {"cooked_cod", 10},
                                                                          {"cooked_salmon", 12}})
                    wolf->heal.push_back({std::string("minecraft:") + n, h});
                auto* cat = add("cat", {"cod", "salmon"});
                cat->tame = cat->breed;
                cat->tameChance = .33f;
                cat->tameHealth = 20;
                cat->requireTame = true;
                cat->requireFullHealth = true;
                cat->allowSitting = true;
                cat->heal = {{"minecraft:cod", 2}, {"minecraft:salmon", 2}};
                return out;
            }();
            const auto it = fallback.find(m.def->id);
            return it == fallback.end() ? nullptr : &it->second;
        }
        bool Has(const std::vector<std::string>& v, const std::string& name) {
            return std::ranges::find(v, name) != v.end();
        }
        float Food(const std::vector<VanillaAnimal::Food>& v, const std::string& n) {
            for (const auto& f : v)
                if (f.item == n)
                    return f.amount;
            return 0;
        }
        double Distance2(const Mob& a, const Mob& b) {
            return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
        }
        int Dye(const std::string& name) {
            for (size_t i = 0; i < colors.size(); ++i)
                if (name == "minecraft:" + std::string(colors[i]) + "_dye")
                    return static_cast<int>(i);
            return -1;
        }
        std::string Wool(int c) {
            return "minecraft:" + std::string(colors[std::clamp(c, 0, 15)]) + "_wool";
        }
    }
    void ActorManager::InitAnimal(Mob& m) {
        if (std::string_view(m.def->id) == "minecraft:sheep") {
            // Approximate native temperate distribution; climate-specific palettes are not yet applied.
            const int n = static_cast<int>(rng() % 100000);
            m.color = n < 81836 ? 0 : n < 86836 ? 15 : n < 91836 ? 8 : n < 96836 ? 7 : n < 99836 ? 12 : 6;
        }
    }
    void ActorManager::NotifyAnimal(Mob& m) {
        for (Session* p : server.PlayersIn(dimension))
            p->MobData(m);
        m.lastFlags = Flags(m);
        m.lastTarget = m.target;
    }
    void ActorManager::DropAnimalItem(Mob& m, const std::string& item, int count) {
        if (const auto* c = BlockCatalog::Instance().ItemByName(item)) {
            ItemStack stack;
            stack.networkId = c->networkId;
            stack.count = static_cast<uint16_t>(count);
            server.SpawnItem(stack, m.x, m.y + .5, m.z, 0, .15, 0, 10, dimension);
        }
    }
    bool ActorManager::Interact(Session& by, uint64_t entity) {
        Mob* m = Find(entity);
        if (!m || m->deathTime || m->kind != actorkind::Mob || m->projectile || m->dragon || !by.InGame() ||
            by.Dead() || by.Visitor() || by.Spectator() || by.DimensionId() != dimension)
            return false;
        const double dx = m->x - by.X(), dy = m->y - (by.Y() - 1.62), dz = m->z - by.Z();
        if (dx * dx + dy * dy + dz * dz > 36 ||
            !World().Peek({static_cast<int>(std::floor(m->x)) >> 4, static_cast<int>(std::floor(m->z)) >> 4}))
            return false;
        auto& inv = by.Inventory();
        const ItemStack held = inv.Held();
        const auto* item = held.Empty() ? nullptr : BlockCatalog::Instance().ItemById(held.networkId);
        const std::string name = item ? item->name : std::string();
        const std::string_view id = m->def->id;
        const bool creative = by.GameMode() == 1;
        const auto use = [&]() {
            if (!creative)
                inv.TakeHeld(1);
            by.SendInventory();
        };
        const auto event = [&](int e) {
            for (auto* p : server.PlayersIn(dimension))
                p->MobEvent(m->id, e, 0);
        };
        const auto sound = [&](const char* e) {
            for (auto* p : server.PlayersIn(dimension))
                p->PlaySound(e, m->x, m->y, m->z);
        };
        const auto replaceOne = [&](const char* result) {
            const auto* c = BlockCatalog::Instance().ItemByName(result);
            if (!c)
                return false;
            if (creative) { // Creative keeps the source item and receives at most one of the result.
                if (!std::ranges::any_of(inv.main, [&](const auto& v) {
                        return !v.Empty() && v.networkId == c->networkId;
                    }))
                    inv.Give(c->networkId, 1);
            } else {
                inv.TakeHeld(1);
                if (inv.Held().Empty())
                    inv.HeldRef() = inv.MakeStack(c->networkId, 1);
                else if (inv.Give(c->networkId, 1))
                    DropAnimalItem(*m, result, 1);
            }
            by.SendInventory();
            return true;
        };
        if (name == "minecraft:name_tag" && !held.name.empty() && held.name.size() <= 256) {
            m->customName = held.name;
            m->persistent = true;
            use();
            NotifyAnimal(*m);
            return true;
        }
        if (!m->baby && name == "minecraft:bucket" && held.meta == 0 &&
            (id == "minecraft:cow" || id == "minecraft:mooshroom" || id == "minecraft:goat")) {
            if (!replaceOne("minecraft:milk_bucket"))
                return false;
            sound("Milk");
            return true;
        }
        if (!m->baby && name == "minecraft:bowl" && id == "minecraft:mooshroom") {
            if (!replaceOne("minecraft:mushroom_stew"))
                return false;
            sound("Milk");
            return true;
        }
        if (id == "minecraft:mooshroom" && !m->baby && name == "minecraft:shears") {
            // The red/brown BDS shear tables each yield five of the corresponding
            // mushroom and the transformation component replaces the animal with a cow.
            const bool brown = m->variant == 1;
            const auto oldId = m->id;
            auto* cow = Spawn("minecraft:cow", m->x, m->y, m->z, true);
            if (!cow)
                return false;
            cow->yaw = m->yaw;
            cow->headYaw = m->headYaw;
            cow->health = std::min(m->health, cow->maxHealth);
            cow->customName = m->customName;
            cow->breedCooldown = m->breedCooldown;
            NotifyAnimal(*cow);
            by.DamageHeld(1);
            by.SendInventory();
            DropAnimalItem(*m, brown ? "minecraft:brown_mushroom" : "minecraft:red_mushroom", 5);
            sound("Shear");
            Remove(oldId);
            return true;
        }
        if (id == "minecraft:sheep" && !m->baby && !m->sheared && name == "minecraft:shears") {
            m->sheared = true;
            m->persistent = true;
            by.DamageHeld(1);
            by.SendInventory();
            DropAnimalItem(*m, Wool(m->color), 1 + static_cast<int>(rng() % 3));
            sound("Shear");
            NotifyAnimal(*m);
            return true;
        }
        const int dye = Dye(name);
        const bool own = !m->tameOwner.empty() && m->tameOwner == by.StorageId();
        if (dye >= 0 && ((id == "minecraft:sheep" && !m->sheared) ||
                         (own && (id == "minecraft:wolf" || id == "minecraft:cat")))) {
            if (m->color == dye)
                return false;
            m->color = dye;
            m->persistent = true;
            use();
            NotifyAnimal(*m);
            return true;
        }
        const auto* rules = Rules(*m);
        if (m->baby && name == "minecraft:golden_dandelion") {
            const auto* age = rules;
            if (!age)
                if (const auto* v = VanillaEntities::Instance().Get(m->def->id))
                    age = &v->animal;
            if (!age || !age->goldenDandelion || age->growTicks <= 0 || m->growthItemCooldown > 0)
                return false;
            m->growthPaused = !m->growthPaused;
            m->growTicks = age->growTicks;
            m->growthItemCooldown = 40;
            m->persistent = true;
            use();
            for (auto* p : server.PlayersIn(dimension))
                p->PlaySoundTo(m->growthPaused ? "mob.pause_growth" : "mob.reset_growth", m->x, m->y, m->z, 1,
                               1);
            return true;
        }
        if (!rules)
            return false;
        if (m->tameOwner.empty() && !m->angry && Has(rules->tame, name)) {
            use();
            const bool success = std::uniform_real_distribution<float>(0, 1)(rng) < rules->tameChance;
            if (success) {
                m->tameOwner = by.StorageId();
                m->owner = by.Id();
                m->color = 14;
                m->persistent = true;
                m->sitting = true;
                m->target = 0;
                m->angry = false;
                m->hasGoal = false;
                m->groundPath.clear();
                m->vx = m->vz = 0;
                if (rules->tameHealth > 0)
                    m->health = m->maxHealth = rules->tameHealth;
                NotifyAnimal(*m);
            }
            event(success ? 7 : 6);
            return true;
        }
        if (m->baby && (!rules->requireTame || !m->tameOwner.empty())) {
            const float growth = Food(rules->feed, name);
            if (growth > 0) {
                if (m->growthPaused)
                    return false;
                if (m->growTicks < 0)
                    m->growTicks = rules->growTicks;
                m->growTicks =
                    std::max(0, m->growTicks - std::max(1, static_cast<int>(m->growTicks * growth)));
                m->persistent = true;
                use();
                event(60);
                return true;
            }
        }
        if (!m->tameOwner.empty() && m->health < m->maxHealth) {
            const float heal = Food(rules->heal, name);
            if (heal > 0) {
                m->health = std::min(m->maxHealth, m->health + heal);
                use();
                event(57);
                NotifyAnimal(*m);
                return true;
            }
        }
        if (!m->baby && !m->loveTicks && !m->breedCooldown &&
            (!rules->requireTame || !m->tameOwner.empty()) &&
            (!rules->requireFullHealth || m->health >= m->maxHealth) &&
            (!m->sitting || rules->allowSitting) && Has(rules->breed, name)) {
            m->loveTicks = rules->loveTicks;
            m->persistent = true;
            m->mate = 0;
            m->mateTicks = 0;
            use();
            event(21);
            NotifyAnimal(*m);
            return true;
        }
        if (own && held.Empty()) {
            m->sitting = !m->sitting;
            m->hasGoal = false;
            m->groundPath.clear();
            m->vx = m->vz = 0;
            NotifyAnimal(*m);
            return true;
        }
        return false;
    }
    void ActorManager::TickAnimal(Mob& m) {
        if (m.growthItemCooldown > 0)
            --m.growthItemCooldown;
        const auto* rules = Rules(m);
        if (!rules) {
            // Other species with an ageable component can still mature, without enabling
            // unsupported species-specific breeding or taming interactions.
            if (m.baby)
                if (const auto* v = VanillaEntities::Instance().Get(m.def->id);
                    v && v->animal.growTicks > 0) {
                    if (m.growTicks < 0)
                        m.growTicks = v->animal.growTicks;
                    if (!m.growthPaused && (m.growTicks == 0 || --m.growTicks == 0)) {
                        m.baby = false;
                        m.growTicks = -1;
                        NotifyAnimal(m);
                    }
                }
            return;
        }
        const std::string_view id = m.def->id;
        if (m.breedCooldown > 0)
            --m.breedCooldown;
        if (m.loveTicks > 0 && --m.loveTicks == 0) {
            m.mate = 0;
            m.mateTicks = 0;
        }
        if (m.baby) {
            if (m.growTicks < 0)
                m.growTicks = rules->growTicks;
            if (!m.growthPaused && (m.growTicks == 0 || --m.growTicks == 0)) {
                m.baby = false;
                m.growTicks = -1;
                NotifyAnimal(m);
                for (auto* p : tickPlayers)
                    p->MobEvent(m.id, 76, 0);
            }
        }
        if (!m.tameOwner.empty()) {
            uint64_t owner = 0;
            for (auto* p : tickPlayers)
                if (p->StorageId() == m.tameOwner) {
                    owner = p->Id();
                    break;
                }
            if (owner != m.owner) {
                m.owner = owner;
                NotifyAnimal(m);
            }
        }
        if (id == "minecraft:chicken" && !m.baby) {
            if (m.eggTicks < 0)
                m.eggTicks = 6000 + static_cast<int>(rng() % 6001);
            if (--m.eggTicks <= 0) {
                DropAnimalItem(m, "minecraft:egg", 1);
                m.eggTicks = -1;
            }
        }
        if (m.grazeTicks > 0 && (!m.onGround || m.panicTicks))
            m.grazeTicks = 0;
        if (id == "minecraft:sheep" && m.sheared && m.onGround && !m.panicTicks) {
            const int x = static_cast<int>(std::floor(m.x)), y = static_cast<int>(std::floor(m.y)),
                      z = static_cast<int>(std::floor(m.z));
            const std::string below = BlockRegistry::Instance().Name(World().GetBlock(x, y - 1, z));
            const std::string here = BlockRegistry::Instance().Name(World().GetBlock(x, y, z));
            const bool grass = below == "minecraft:grass_block" || here == "minecraft:short_grass" ||
                               here == "minecraft:tallgrass" || here == "minecraft:short_dry_grass" ||
                               here == "minecraft:tall_dry_grass";
            if (m.grazeTicks > 0) {
                if (--m.grazeTicks == 0 && grass) {
                    if (server.RuleValue("mobgriefing")) {
                        if (here == "minecraft:short_grass" || here == "minecraft:tallgrass" ||
                            here == "minecraft:short_dry_grass" || here == "minecraft:tall_dry_grass")
                            server.SetBlockIn(dimension, x, y, z, 0);
                        else
                            server.SetBlockIn(dimension, x, y - 1, z,
                                              BlockCatalog::Instance().DefaultBlock("minecraft:dirt"));
                    }
                    m.sheared = false;
                    NotifyAnimal(m);
                }
            } else if (grass && rng() % 1000 == 0) {
                m.grazeTicks = 36;
                for (auto* p : tickPlayers)
                    p->MobEvent(m.id, 10, 0);
            }
        }
        if (!m.loveTicks || m.baby || m.panicTicks)
            return;
        Mob* partner = m.mate ? Find(m.mate) : nullptr;
        auto eligible = [&](const Mob& b) {
            return b.id != m.id && b.def == m.def && !b.deathTime && b.loveTicks > 0 && !b.baby &&
                   !b.breedCooldown && !b.panicTicks && (!b.sitting || rules->allowSitting) &&
                   (!b.mate || b.mate == m.id) && Distance2(m, b) <= 64 &&
                   World().Peek(
                       {static_cast<int>(std::floor(b.x)) >> 4, static_cast<int>(std::floor(b.z)) >> 4});
        };
        if (!partner || !eligible(*partner)) {
            if (partner && partner->mate == m.id) {
                partner->mate = 0;
                partner->mateTicks = 0;
            }
            m.mate = 0;
            m.mateTicks = 0;
            double distance = 64;
            // The grid is rebuilt once per tick; bound searches to cells within range.
            const int cx = static_cast<int>(std::floor(m.x)) >> 3,
                      cz = static_cast<int>(std::floor(m.z)) >> 3;
            for (int x = cx - 1; x <= cx + 1; ++x)
                for (int z = cz - 1; z <= cz + 1; ++z) {
                    const auto it = grid.find(static_cast<int64_t>(
                        (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z)));
                    if (it == grid.end())
                        continue;
                    for (Mob* b : it->second)
                        if (eligible(*b) && Distance2(m, *b) < distance) {
                            distance = Distance2(m, *b);
                            partner = b;
                            m.mate = b->id;
                        }
                }
            if (!m.mate)
                return;
            partner->mate = m.id;
            partner->mateTicks = 0;
        }
        if (!partner || !eligible(*partner) || partner->mate != m.id)
            return;
        if (Distance2(m, *partner) > 9) {
            m.mateTicks = 0;
            return;
        }
        if (m.id > partner->id)
            return; // exactly one birth for a paired encounter
        if (++m.mateTicks < 60)
            return;
        const double x = (m.x + partner->x) * .5, y = std::max(m.y, partner->y), z = (m.z + partner->z) * .5;
        Mob* child = Spawn(m.def->id, x, y, z, true);
        if (!child) {
            m.mateTicks = 0;
            return;
        }
        child->baby = true;
        child->growTicks = rules->growTicks;
        if (id == "minecraft:sheep")
            child->color = rng() % 2 ? m.color : partner->color;
        if (!m.tameOwner.empty()) {
            child->tameOwner = m.tameOwner;
            child->owner = m.owner;
            child->color = 14;
            if (rules->tameHealth > 0)
                child->health = child->maxHealth = rules->tameHealth;
        }
        m.loveTicks = partner->loveTicks = 0;
        m.breedCooldown = partner->breedCooldown = rules->breedCooldown;
        m.mate = partner->mate = 0;
        m.mateTicks = partner->mateTicks = 0;
        NotifyAnimal(*child);
        NotifyAnimal(m);
        NotifyAnimal(*partner);
        if (server.RuleValue("domobloot"))
            SpawnXpOrbs(x, y + .5, z, 1 + static_cast<int>(rng() % 7));
    }
    bool ActorManager::AnimalGoal(Mob& m) {
        if (m.grazeTicks > 0 || m.sitting) {
            m.hasGoal = false;
            m.groundPath.clear();
            m.vx = m.vz = 0;
            return true;
        }
        if (m.loveTicks && m.mate)
            if (const Mob* other = Find(m.mate); other && other->loveTicks && !other->deathTime) {
                m.goalX = other->x;
                m.goalY = other->y;
                m.goalZ = other->z;
                m.hasGoal = Distance2(m, *other) > 2.25;
                m.goalTicks = 20;
                return true;
            }
        if (!m.tameOwner.empty() && m.owner)
            if (auto* p = server.FindSession(m.owner);
                p && p->InGame() && p->DimensionId() == dimension && !p->Dead()) {
                m.goalX = p->X();
                m.goalY = p->Y() - 1.62;
                m.goalZ = p->Z();
                const double dx = m.goalX - m.x, dz = m.goalZ - m.z;
                const double d = dx * dx + dz * dz;
                const bool wasFollowing = m.hasGoal && m.goalTicks == 19;
                m.hasGoal = d > (wasFollowing ? 4.0 : 100.0);
                m.goalTicks = 20;
                return true;
            }
        if (m.baby && Rules(m)) {
            const int cx = static_cast<int>(std::floor(m.x)) >> 3,
                      cz = static_cast<int>(std::floor(m.z)) >> 3;
            const Mob* parent = nullptr;
            double best = 64;
            for (int x = cx - 1; x <= cx + 1; ++x)
                for (int z = cz - 1; z <= cz + 1; ++z) {
                    const auto it = grid.find(static_cast<int64_t>(
                        (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z)));
                    if (it == grid.end())
                        continue;
                    for (const Mob* b : it->second)
                        if (b != &m && b->def == m.def && !b->baby && !b->deathTime &&
                            Distance2(m, *b) < best) {
                            parent = b;
                            best = Distance2(m, *b);
                        }
                }
            if (parent) {
                m.goalX = parent->x;
                m.goalY = parent->y;
                m.goalZ = parent->z;
                m.hasGoal = best > 9;
                m.goalTicks = 20;
                return true;
            }
        }
        return false;
    }
}
