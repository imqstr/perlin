#include "world/actor/ActorInternal.hpp"
#include "world/actor/projectile/TridentPersistence.hpp"

namespace perlin::server {
    namespace {
        nbt::Value Real(double d) {
            auto v = nbt::Value::Make(nbt::Double);
            v.real = d;
            return v;
        }
        bool ValidPosition(double x, double y, double z) {
            return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::abs(x) <= 30000000 &&
                   std::abs(z) <= 30000000 && std::abs(y) <= 4096;
        }
        bool PersistentActor(const Mob& m) {
            return m.kind == actorkind::Mob && m.persistent && !m.dragon && !m.projectile && !m.deathTime &&
                   m.health > 0 && m.def && !m.def->wireId;
        }
        int Bounded(const nbt::Value& v, const char* field, int fallback, int low, int high) {
            const double n = v.Real(field, fallback);
            return std::isfinite(n)
                       ? static_cast<int>(std::clamp(n, static_cast<double>(low), static_cast<double>(high)))
                       : fallback;
        }
    }
    nbt::Value ActorManager::SavePersistent() const {
        auto root = nbt::Value::Make(nbt::Compound);
        root.SetInt("Version", 1);
        auto actors = nbt::Value::Make(nbt::List);
        actors.listType = nbt::Compound;
        for (const auto& m : mobs)
            if (PersistentActor(m) && ValidPosition(m.x, m.y, m.z)) {
                auto v = nbt::Value::Make(nbt::Compound);
                v.SetLong("UniqueId", static_cast<int64_t>(m.id));
                v.SetString("identifier", m.def->id);
                v.Set("X", Real(m.x));
                v.Set("Y", Real(m.y));
                v.Set("Z", Real(m.z));
                v.SetFloat("Yaw", m.yaw);
                v.SetFloat("Health", m.health);
                v.SetFloat("MaxHealth", m.maxHealth);
                v.SetFloat("Damage", m.damage);
                v.SetByte("Baby", m.baby);
                v.SetByte("Sheared", m.sheared);
                v.SetByte("GrowthPaused", m.growthPaused);
                v.SetByte("Sitting", m.sitting);
                v.SetInt("GrowTicks", m.growTicks);
                v.SetInt("LoveTicks", m.loveTicks);
                v.SetInt("BreedCooldown", m.breedCooldown);
                v.SetInt("EggTicks", m.eggTicks);
                v.SetInt("GrowthItemCooldown", m.growthItemCooldown);
                v.SetInt("Color", m.color);
                v.SetInt("Variant", m.variant);
                v.SetInt("Size", m.size);
                v.SetString("Owner", m.tameOwner);
                v.SetString("CustomName", m.customName);
                if (const auto* c = BlockCatalog::Instance().ItemById(m.held); c && m.held)
                    v.SetString("Held", c->name);
                actors.list.push_back(std::move(v));
            }
        root.Set("Actors", std::move(actors));
        auto tridents = nbt::Value::Make(nbt::List);
        tridents.listType = nbt::Compound;
        for (const auto& m : mobs)
            if (projectile_storage::Saveable(m) && ValidPosition(m.x, m.y, m.z))
                tridents.list.push_back(projectile_storage::Encode(m));
        if (!tridents.list.empty())
            root.Set("ThrownTridents", std::move(tridents));
        return root;
    }
    bool ActorManager::LoadPersistent(const nbt::Value& root) {
        if (root.type != nbt::Compound || root.Real("Version") != 1)
            return false;
        const auto* list = root.Find("Actors");
        if (!list || list->type != nbt::List || list->listType != nbt::Compound || !mobs.empty())
            return false;
        std::vector<Mob> restored;
        restored.reserve(list->list.size());
        std::unordered_set<uint64_t> ids;
        const uint64_t base = 5'000'000 + static_cast<uint64_t>(dimension) * 1'000'000'000'000ull;
        uint64_t next = base;
        for (const auto& v : list->list) {
            const std::string id = v.String("identifier");
            const auto* def = FindMob(id.c_str());
            const auto* savedId = v.Find("UniqueId");
            if (!def || id == "minecraft:ender_dragon" || !savedId || savedId->type != nbt::Long ||
                savedId->integer < 0)
                return false;
            const uint64_t runtime = static_cast<uint64_t>(savedId->integer);
            if (runtime < base || runtime >= base + 999'999'999'999ull || !ids.insert(runtime).second)
                return false;
            Mob m;
            m.id = runtime;
            m.def = def;
            m.persistent = true;
            m.x = v.Real("X", NAN);
            m.y = v.Real("Y", NAN);
            m.z = v.Real("Z", NAN);
            if (!ValidPosition(m.x, m.y, m.z))
                return false;
            const auto f = [&](const char* name, float fallback, float low, float high) {
                double n = v.Real(name, fallback);
                return std::isfinite(n) ? static_cast<float>(std::clamp(n, static_cast<double>(low),
                                                                        static_cast<double>(high)))
                                        : fallback;
            };
            m.yaw = m.headYaw = f("Yaw", 0, -360, 360);
            m.maxHealth = f("MaxHealth", def->health, .1f, 100000);
            m.health = f("Health", def->health, .01f, m.maxHealth);
            m.damage = f("Damage", -1, -1, 100000);
            m.baby = v.Real("Baby") != 0;
            m.sheared = v.Real("Sheared") != 0;
            m.growthPaused = v.Real("GrowthPaused") != 0;
            m.sitting = v.Real("Sitting") != 0;
            m.growTicks = Bounded(v, "GrowTicks", -1, -1, 1728000);
            m.loveTicks = Bounded(v, "LoveTicks", 0, 0, 1728000);
            m.breedCooldown = Bounded(v, "BreedCooldown", 0, 0, 1728000);
            m.eggTicks = Bounded(v, "EggTicks", -1, -1, 1728000);
            m.growthItemCooldown = Bounded(v, "GrowthItemCooldown", 0, 0, 40);
            m.color = Bounded(v, "Color", -1, -1, 15);
            m.variant = Bounded(v, "Variant", -1, -1, INT32_MAX);
            m.size = Bounded(v, "Size", -1, -1, 1024);
            m.tameOwner = v.String("Owner");
            m.customName = v.String("CustomName");
            if (m.tameOwner.size() > 256 || m.customName.size() > 256)
                return false;
            if (const auto* item = BlockCatalog::Instance().ItemByName(v.String("Held")))
                m.held = item->networkId;
            m.lastX = static_cast<float>(m.x);
            m.lastY = static_cast<float>(m.y);
            m.lastZ = static_cast<float>(m.z);
            m.lastYaw = m.lastHead = m.yaw;
            m.lastFlags = Flags(m);
            restored.push_back(std::move(m));
            next = std::max(next, runtime + 1);
        }
        if (const auto* tridents = root.Find("ThrownTridents")) {
            if (tridents->type != nbt::List || tridents->listType != nbt::Compound)
                return false;
            for (const auto& v : tridents->list) {
                auto item = projectile_storage::Decode(v);
                if (!item || item->id < base || item->id >= base + 999'999'999'999ull ||
                    !ids.insert(item->id).second)
                    return false;
                auto& m = *item;
                m.def = ProjectileDef(projectile::Trident);
                m.lastX = static_cast<float>(m.x);
                m.lastY = static_cast<float>(m.y);
                m.lastZ = static_cast<float>(m.z);
                m.lastYaw = m.lastHead = m.yaw;
                m.lastFlags = Flags(m);
                next = std::max(next, m.id + 1);
                restored.push_back(std::move(m));
            }
        }
        for (const auto& m : restored)
            Add(m);
        nextId = std::max(nextId, next);
        return true;
    }
}
