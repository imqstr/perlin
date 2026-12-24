#include "world/level/block/Blocks.hpp"

#include "util/Json.hpp"

#include <algorithm>
#include <set>

namespace perlin {
    namespace {
        void PutName(std::string& o, const std::string& s) {
            o.push_back(static_cast<char>(s.size() & 0xFF));
            o.push_back(static_cast<char>((s.size() >> 8) & 0xFF));
            o += s;
        }

        void SortByKey(StateList& states) {
            std::ranges::sort(states, {}, &StateList::value_type::first);
        }

        StateValue ReadValue(const json::View& typed) {
            const std::string kind = typed[size_t{0}].str();
            const json::View value = typed[size_t{1}];
            if (kind == "b") {
                return value.integer() != 0;
            }
            if (kind == "i") {
                return static_cast<int32_t>(value.integer());
            }
            return value.str();
        }
    }

    int32_t BlockNetworkHash(const std::string& name, const StateList& states) {
        std::string nbt;
        nbt.push_back(10);
        PutName(nbt, "");
        nbt.push_back(8);
        PutName(nbt, "name");
        PutName(nbt, name);
        nbt.push_back(10);
        PutName(nbt, "states");
        for (const auto& [key, v] : states) {
            if (const bool* b = std::get_if<bool>(&v)) {
                nbt.push_back(1);
                PutName(nbt, key);
                nbt.push_back(*b ? 1 : 0);
            } else if (const int32_t* i = std::get_if<int32_t>(&v)) {
                nbt.push_back(3);
                PutName(nbt, key);
                for (int s = 0; s < 4; s++) {
                    nbt.push_back(static_cast<char>((static_cast<uint32_t>(*i) >> (8 * s)) & 0xFF));
                }
            } else {
                nbt.push_back(8);
                PutName(nbt, key);
                PutName(nbt, std::get<std::string>(v));
            }
        }
        nbt.push_back(0);
        nbt.push_back(0);
        uint32_t h = 0x811c9dc5u;
        for (const unsigned char c : nbt) {
            h ^= c;
            h *= 0x01000193u;
        }
        return static_cast<int32_t>(h);
    }

    std::string StateText(const StateValue& value) {
        if (const bool* b = std::get_if<bool>(&value)) {
            return *b ? "true" : "false";
        }
        if (const int32_t* i = std::get_if<int32_t>(&value)) {
            return std::to_string(*i);
        }
        return std::get<std::string>(value);
    }

    std::optional<int> StateNumber(const StateValue& value) {
        if (const bool* b = std::get_if<bool>(&value)) {
            return *b ? 1 : 0;
        }
        if (const int32_t* i = std::get_if<int32_t>(&value)) {
            return *i;
        }
        return std::nullopt;
    }

    StateValue NumberLike(const StateValue& like, int number) {
        return std::holds_alternative<bool>(like) ? StateValue(number != 0) : StateValue(int32_t{number});
    }

    std::string PlainStateText(const StateValue& value) {
        const auto number = StateNumber(value);
        return number ? std::to_string(*number) : std::get<std::string>(value);
    }

    BlockRegistry::BlockRegistry() : entries(new std::atomic<const Entry*>[kCapacity] {}) {
        Put({BlockNetworkHash("minecraft:air", {}), false, "minecraft:air", {}});
    }

    BlockRegistry& BlockRegistry::Instance() {
        static BlockRegistry registry;
        return registry;
    }

    uint16_t BlockRegistry::Reserve(int32_t hash) {
        if (const auto it = byHash.find(hash); it != byHash.end()) {
            return it->second;
        }
        const size_t id = size.load(std::memory_order_relaxed);
        if (id >= kCapacity) {
            return kAir;
        }
        byHash.emplace(hash, static_cast<uint16_t>(id));
        entries[id].store(&owned.emplace_back(Entry{hash, false, {}, {}}), std::memory_order_release);
        size.store(id + 1, std::memory_order_release);
        return static_cast<uint16_t>(id);
    }

    uint16_t BlockRegistry::Put(Entry entry) {
        const uint16_t id = Reserve(entry.hash);
        if (id == kAir && entry.name != "minecraft:air") {
            return kAir;
        }
        entries[id].store(&owned.emplace_back(std::move(entry)), std::memory_order_release);
        return id;
    }

    bool BlockRegistry::Load(std::string_view statesJson, std::string_view versionsJson) {
        std::lock_guard lock(mutex);
        if (loaded.load(std::memory_order_relaxed)) {
            return true;
        }
        const auto states = json::Document::Parse(statesJson);
        const auto versions = json::Document::Parse(versionsJson);
        if (!states || !states->root().isArray() || !versions) {
            return false;
        }
        std::set<std::string> retired;
        for (const auto [name, since] : versions->root()["retired"].members()) {
            retired.emplace(name);
        }
        for (const json::View record : states->root().items()) {
            Entry entry;
            entry.hash = static_cast<int32_t>(record[size_t{0}].integer());
            entry.name = record[size_t{1}].str();
            for (const auto [key, value] : record[size_t{2}].members()) {
                entry.states.emplace_back(key, ReadValue(value));
            }
            SortByKey(entry.states);
            entry.current = !retired.contains(entry.name);
            const bool isDefault = entry.current && !defaults.contains(entry.name);
            const std::string name = entry.name;
            const uint16_t id = Put(std::move(entry));
            byName[name].push_back(id);
            if (isDefault) {
                defaults.emplace(name, id);
            }
            vanilla.push_back({id, record[size_t{3}].boolean(false)});
        }
        loaded.store(!vanilla.empty(), std::memory_order_release);
        return !vanilla.empty();
    }

    uint16_t BlockRegistry::Intern(const std::string& name, StateList states) {
        SortByKey(states);
        const int32_t hash = BlockNetworkHash(name, states);
        std::lock_guard lock(mutex);
        if (const auto it = byHash.find(hash); it != byHash.end() && !At(it->second).name.empty()) {
            return it->second;
        }
        return Put({hash, false, name, std::move(states)});
    }

    uint16_t BlockRegistry::Intern(int32_t hash) {
        std::lock_guard lock(mutex);
        return Reserve(hash);
    }

    std::optional<uint16_t> BlockRegistry::Lookup(int32_t hash) const {
        std::lock_guard lock(mutex);
        const auto it = byHash.find(hash);
        return it == byHash.end() ? std::nullopt : std::optional(it->second);
    }

    uint16_t BlockRegistry::Find(const std::string& name) const {
        return Lookup(BlockNetworkHash(name, {})).value_or(kAir);
    }

    std::optional<uint16_t> BlockRegistry::Default(const std::string& name) const {
        std::lock_guard lock(mutex);
        const auto it = defaults.find(name);
        return it == defaults.end() ? std::nullopt : std::optional(it->second);
    }

    std::vector<uint16_t> BlockRegistry::GameStates(const std::string& name) const {
        std::lock_guard lock(mutex);
        const auto it = byName.find(name);
        return it == byName.end() ? std::vector<uint16_t>{} : it->second;
    }

    std::vector<std::string> BlockRegistry::GameNames() const {
        std::vector<std::string> names;
        {
            std::lock_guard lock(mutex);
            names.reserve(byName.size());
            for (const auto& [name, ids] : byName) {
                names.push_back(name);
            }
        }
        std::ranges::sort(names);
        return names;
    }

    std::vector<std::string> BlockRegistry::Properties(const std::string& name) const {
        std::vector<std::string> keys;
        std::lock_guard lock(mutex);
        if (const auto it = byName.find(name); it != byName.end()) {
            for (const auto& [key, value] : At(it->second.front()).states) {
                keys.push_back(key);
            }
        }
        return keys;
    }

    bool BlockRegistry::HasProperty(const std::string& name, std::string_view key) const {
        std::lock_guard lock(mutex);
        const auto it = byName.find(name);
        return it != byName.end() && HasState(it->second.front(), key);
    }

    void BlockRegistry::AddGameState(const std::string& name, StateList states) {
        SortByKey(states);
        const int32_t hash = BlockNetworkHash(name, states);
        std::lock_guard lock(mutex);
        const auto it = byHash.find(hash);
        const uint16_t id = it != byHash.end() && !At(it->second).name.empty()
                                ? it->second
                                : Put({hash, false, name, std::move(states)});
        auto& ids = byName[name];
        if (std::ranges::find(ids, id) == ids.end()) {
            ids.push_back(id);
        }
    }

    uint16_t BlockRegistry::FindState(const std::string& name, const std::string& key,
                                      const std::string& value) const {
        std::optional<uint16_t> best;
        for (const uint16_t id : GameStates(name)) {
            const StateValue* state = key.empty() ? nullptr : State(id, key);
            if (!key.empty() && (!state || PlainStateText(*state) != value)) {
                continue;
            }
            if (!best || Hash(id) < Hash(*best)) {
                best = id;
            }
        }
        return best.value_or(kAir);
    }

    uint16_t
    BlockRegistry::FindMatching(const std::string& name,
                                const std::vector<std::pair<std::string, std::string>>& properties) const {
        std::optional<uint16_t> best;
        int bestScore = 0;
        for (const uint16_t id : GameStates(name)) {
            int score = 0;
            for (const auto& [key, wanted] : properties) {
                for (const auto& [raw, value] : States(id)) {
                    std::string_view plain = raw;
                    if (plain.starts_with("minecraft:")) {
                        plain.remove_prefix(10);
                    }
                    if (plain == key) {
                        score += PlainStateText(value) == wanted ? 1 : -16;
                        break;
                    }
                }
            }
            if (!best || score > bestScore || (score == bestScore && Hash(id) < Hash(*best))) {
                best = id;
                bestScore = score;
            }
        }
        return best.value_or(kAir);
    }

    bool BlockRegistry::Current(uint16_t id) const {
        return At(id).current;
    }

    bool BlockRegistry::LearnName(int32_t hash, const std::string& name) {
        std::lock_guard lock(mutex);
        if (name.empty() || !At(Reserve(hash)).name.empty()) {
            return false;
        }
        Put({hash, false, name, {}});
        return true;
    }

    void BlockRegistry::LearnState(int32_t hash, const std::string& name, StateList states) {
        if (name.empty()) {
            return;
        }
        std::lock_guard lock(mutex);
        const Entry& known = At(Reserve(hash));
        if (known.current || (!known.name.empty() && known.states == states)) {
            return;
        }
        Put({hash, false, known.name.empty() ? name : known.name, std::move(states)});
    }

    int32_t BlockRegistry::Hash(uint16_t id) const {
        return At(id).hash;
    }

    int32_t BlockRegistry::CurrentHash(uint16_t id) const {
        static const std::unordered_map<std::string, std::string> renamed{
            {"minecraft:chain", "minecraft:iron_chain"},
        };
        const Entry& entry = At(id);
        const auto it = renamed.find(entry.name);
        return it == renamed.end() ? entry.hash : BlockNetworkHash(it->second, entry.states);
    }

    const std::string& BlockRegistry::Name(uint16_t id) const {
        return At(id).name;
    }

    const StateList& BlockRegistry::States(uint16_t id) const {
        return At(id).states;
    }

    const StateValue* BlockRegistry::State(uint16_t id, std::string_view key) const {
        for (const auto& [name, value] : At(id).states) {
            if (name == key) {
                return &value;
            }
        }
        return nullptr;
    }

    int BlockRegistry::StateInt(uint16_t id, std::string_view key, int fallback) const {
        const StateValue* value = State(id, key);
        return value ? StateNumber(*value).value_or(fallback) : fallback;
    }

    std::string BlockRegistry::StateString(uint16_t id, std::string_view key,
                                           std::string_view fallback) const {
        const StateValue* value = State(id, key);
        const std::string* text = value ? std::get_if<std::string>(value) : nullptr;
        return text ? *text : std::string(fallback);
    }
}
