#include "world/level/block/Blocks.hpp"

#include "util/Json.hpp"

#include <algorithm>
#include <bitset>
#include <tuple>

namespace perlin {
    namespace {
        // A block as the network names it: a hash of its NBT, name first, then the sorted states.
        class BlockHash {
        public:
            explicit BlockHash(std::string_view name) {
                Tag(10, "");
                Tag(8, "name");
                Text(name);
                Tag(10, "states");
            }

            void Add(std::string_view key, const StateValue& value) {
                if (const bool* b = std::get_if<bool>(&value)) {
                    Tag(1, key);
                    Byte(*b ? 1 : 0);
                } else if (const int32_t* i = std::get_if<int32_t>(&value)) {
                    Tag(3, key);
                    for (int s = 0; s < 4; s++) {
                        Byte(static_cast<uint8_t>(static_cast<uint32_t>(*i) >> (8 * s)));
                    }
                } else {
                    Tag(8, key);
                    Text(std::get<std::string>(value));
                }
            }

            int32_t End() {
                Byte(0);
                Byte(0);
                return static_cast<int32_t>(hash);
            }

        private:
            void Byte(uint8_t byte) {
                hash = (hash ^ byte) * 0x01000193u;
            }
            void Text(std::string_view text) {
                Byte(static_cast<uint8_t>(text.size()));
                Byte(static_cast<uint8_t>(text.size() >> 8));
                for (const char c : text) {
                    Byte(static_cast<uint8_t>(c));
                }
            }
            void Tag(uint8_t type, std::string_view name) {
                Byte(type);
                Text(name);
            }

            uint32_t hash = 0x811c9dc5u;
        };

        void SortByKey(StateList& states) {
            std::ranges::sort(states, {}, &StateList::value_type::first);
        }

        // Its hash, name and states, and whether a server may define it: [-4,"a:b",{"c":["i",1]},false].
        using StateRecord = std::tuple<std::string_view, std::variant<int32_t, std::string>>;
        using BlockRecord = std::tuple<int32_t, std::string_view,
                                       std::vector<std::pair<std::string_view, StateRecord>>, bool>;

        StateValue ReadValue(StateRecord& record) {
            auto& [kind, value] = record;
            if (std::string* text = std::get_if<std::string>(&value)) {
                return std::move(*text);
            }
            const int32_t number = std::get<int32_t>(value);
            return kind == "b" ? StateValue(number != 0) : StateValue(number);
        }
    }

    int32_t BlockNetworkHash(const std::string& name, const StateList& states) {
        BlockHash hash(name);
        for (const auto& [key, value] : states) {
            hash.Add(key, value);
        }
        return hash.End();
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
        Put(Describe(BlockNetworkHash("minecraft:air", {}), "minecraft:air", {}));
    }

    size_t BlockRegistry::StateListHash::operator()(const StateList& states) const {
        uint64_t hash = states.size();
        const auto mix = [&](uint64_t part) {
            hash = (hash ^ part) * 0x100000001b3u;
        };
        // The length and the ends of a text tell the ones of the game apart.
        const auto mixText = [&](std::string_view text) {
            mix(text.empty() ? 0 : text.size() << 16 | uint8_t(text.front()) << 8 | uint8_t(text.back()));
        };
        for (const auto& [key, value] : states) {
            mixText(key);
            if (const std::string* text = std::get_if<std::string>(&value)) {
                mixText(*text);
            } else {
                mix(static_cast<uint64_t>(StateNumber(value).value_or(0)));
            }
        }
        return static_cast<size_t>(hash ^ (hash >> 32));
    }

    BlockRegistry::Entry BlockRegistry::Describe(int32_t hash, const std::string& name, StateList states) {
        return {hash, false, &*names.insert(name).first, &*stateLists.insert(std::move(states)).first};
    }

    BlockRegistry& BlockRegistry::Instance() {
        static BlockRegistry registry;
        return registry;
    }

    uint16_t BlockRegistry::Append(Entry entry) {
        const size_t id = size.load(std::memory_order_relaxed);
        if (id >= kCapacity) {
            return kAir;
        }
        byHash.emplace(entry.hash, static_cast<uint16_t>(id));
        entries[id].store(&owned.emplace_back(std::move(entry)), std::memory_order_release);
        size.store(id + 1, std::memory_order_release);
        return static_cast<uint16_t>(id);
    }

    uint16_t BlockRegistry::Reserve(int32_t hash) {
        const auto it = byHash.find(hash);
        return it == byHash.end() ? Append({hash, false, &noName, &noStates}) : it->second;
    }

    uint16_t BlockRegistry::Put(Entry entry) {
        const auto it = byHash.find(entry.hash);
        if (it == byHash.end()) {
            return Append(std::move(entry));
        }
        const uint16_t id = it->second;
        if (id == kAir && *entry.name != "minecraft:air") {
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
        auto records = json::Read<std::vector<BlockRecord>>(statesJson);
        const auto versions = json::Document::Parse(versionsJson);
        if (!records || !versions) {
            return false;
        }
        const json::View retired = versions->root()["retired"];
        byHash.reserve(records->size());
        vanilla.reserve(records->size());
        const std::string* name = nullptr;
        bool current = false;
        std::vector<uint16_t>* ids = nullptr;
        StateList states;
        for (auto& [hash, block, values, dataDriven] : *records) {
            if (!name || block != *name) {
                name = &*names.emplace(block).first;
                current = !retired.contains(*name);
                ids = &byName[*name];
            }
            states.clear();
            for (auto& [key, value] : values) {
                states.emplace_back(key, ReadValue(value));
            }
            SortByKey(states);
            const uint16_t id = Put({hash, current, name, &*stateLists.insert(states).first});
            ids->push_back(id);
            if (current) {
                defaults.try_emplace(*name, id);
            }
            vanilla.push_back({id, dataDriven});
        }
        loaded.store(!vanilla.empty(), std::memory_order_release);
        return !vanilla.empty();
    }

    uint16_t BlockRegistry::Intern(const std::string& name, StateList states) {
        SortByKey(states);
        const int32_t hash = BlockNetworkHash(name, states);
        std::lock_guard lock(mutex);
        if (const auto it = byHash.find(hash); it != byHash.end() && !At(it->second).name->empty()) {
            return it->second;
        }
        return Put(Describe(hash, name, std::move(states)));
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
            for (const auto& [key, value] : *At(it->second.front()).states) {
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

    void BlockRegistry::AddGameStates(const std::string& name, const StateChoices& choices) {
        std::vector<size_t> pick(choices.size(), 0);
        std::lock_guard lock(mutex);
        auto& ids = byName[name];
        std::bitset<kCapacity> listed;
        for (const uint16_t id : ids) {
            listed.set(id);
        }
        for (bool more = true; more;) {
            BlockHash hash(name);
            size_t at = 0;
            for (const auto& [key, values] : choices) {
                hash.Add(key, (*values)[pick[at++]]);
            }
            const int32_t network = hash.End();
            const auto it = byHash.find(network);
            uint16_t id = it == byHash.end() ? kAir : it->second;
            if (it == byHash.end() || At(id).name->empty()) {
                StateList states;
                states.reserve(choices.size());
                at = 0;
                for (const auto& [key, values] : choices) {
                    states.emplace_back(key, (*values)[pick[at++]]);
                }
                id = Put(Describe(network, name, std::move(states)));
            }
            if (!listed[id]) {
                listed.set(id);
                ids.push_back(id);
            }
            at = 0;
            more = false;
            for (const auto& [key, values] : choices) {
                if (++pick[at] < values->size()) {
                    more = true;
                    break;
                }
                pick[at++] = 0;
            }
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
        if (name.empty() || !At(Reserve(hash)).name->empty()) {
            return false;
        }
        Put(Describe(hash, name, {}));
        return true;
    }

    void BlockRegistry::LearnState(int32_t hash, const std::string& name, StateList states) {
        if (name.empty()) {
            return;
        }
        std::lock_guard lock(mutex);
        const Entry& known = At(Reserve(hash));
        if (known.current || (!known.name->empty() && *known.states == states)) {
            return;
        }
        Put(Describe(hash, known.name->empty() ? name : *known.name, std::move(states)));
    }

    int32_t BlockRegistry::Hash(uint16_t id) const {
        return At(id).hash;
    }

    int32_t BlockRegistry::CurrentHash(uint16_t id) const {
        static const std::unordered_map<std::string, std::string> renamed{
            {"minecraft:chain", "minecraft:iron_chain"},
        };
        const Entry& entry = At(id);
        const auto it = renamed.find(*entry.name);
        return it == renamed.end() ? entry.hash : BlockNetworkHash(it->second, *entry.states);
    }

    const std::string& BlockRegistry::Name(uint16_t id) const {
        return *At(id).name;
    }

    const StateList& BlockRegistry::States(uint16_t id) const {
        return *At(id).states;
    }

    const StateValue* BlockRegistry::State(uint16_t id, std::string_view key) const {
        for (const auto& [name, value] : *At(id).states) {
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
