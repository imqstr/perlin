#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace perlin {
    using StateValue = std::variant<bool, int32_t, std::string>;
    using StateList = std::vector<std::pair<std::string, StateValue>>;

    int32_t BlockNetworkHash(const std::string& name, const StateList& sortedStates);
    // "true", "7" or "north".
    std::string StateText(const StateValue& value);
    // Bits count as 0 and 1; nothing for a text value.
    std::optional<int> StateNumber(const StateValue& value);
    // The number as a bit or an int, whichever `like` is.
    StateValue NumberLike(const StateValue& like, int number);
    // The value of block definitions and item stacks: 0, 1, 7 or north.
    std::string PlainStateText(const StateValue& value);

    // Every block state of the process by a small number, the one chunks store. The client, the
    // embedded server and the world generator share it. Entries are never removed or renumbered.
    class BlockRegistry {
    public:
        static constexpr uint16_t kAir = 0;
        static constexpr size_t kCapacity = 0x10000;

        struct VanillaState {
            uint16_t id;
            bool dataDriven;
        };

        static BlockRegistry& Instance();

        // The states of the game, in the order the game numbers them. Only the first call reads them.
        bool Load(std::string_view statesJson, std::string_view versionsJson);
        bool Loaded() const {
            return loaded.load(std::memory_order_acquire);
        }
        const std::vector<VanillaState>& Vanilla() const {
            return vanilla;
        }

        uint16_t Intern(const std::string& name, StateList states = {});
        // The id of a network hash; a hash without a known state has no name yet.
        uint16_t Intern(int32_t hash);
        std::optional<uint16_t> Lookup(int32_t hash) const;
        // The block without states, or air.
        uint16_t Find(const std::string& name) const;
        // The default state of a block of the current game version.
        std::optional<uint16_t> Default(const std::string& name) const;
        // Whether the current game version has this state.
        bool Current(uint16_t id) const;

        // The blocks of the game in any version, without those of a server or a mod.
        std::vector<std::string> GameNames() const;
        std::vector<uint16_t> GameStates(const std::string& name) const;
        std::vector<std::string> Properties(const std::string& name) const;
        bool HasProperty(const std::string& name, std::string_view key) const;
        // Every combination of the values, the first property changing fastest.
        using StateChoices = std::map<std::string, const std::vector<StateValue>*>;
        void AddGameStates(const std::string& name, const StateChoices& choices);
        // The state with this value, or any state for an empty key; air when there is none.
        uint16_t FindState(const std::string& name, const std::string& key = {},
                           const std::string& value = {}) const;
        // The state that agrees with the most properties; those the block does not have are ignored.
        uint16_t FindMatching(const std::string& name,
                              const std::vector<std::pair<std::string, std::string>>& properties) const;

        // Names a hash that a server sent. The first name wins, the last states do.
        bool LearnName(int32_t hash, const std::string& name);
        void LearnState(int32_t hash, const std::string& name, StateList states);

        int32_t Hash(uint16_t id) const;
        // The hash the current game version gives a block it renamed.
        int32_t CurrentHash(uint16_t id) const;
        const std::string& Name(uint16_t id) const;
        const StateList& States(uint16_t id) const;
        const StateValue* State(uint16_t id, std::string_view key) const;
        bool HasState(uint16_t id, std::string_view key) const {
            return State(id, key) != nullptr;
        }
        int StateInt(uint16_t id, std::string_view key, int fallback) const;
        std::string StateString(uint16_t id, std::string_view key, std::string_view fallback) const;
        size_t Size() const {
            return size.load(std::memory_order_acquire);
        }

    private:
        // Many states share their name and most their values with other blocks.
        struct Entry {
            int32_t hash;
            bool current;
            const std::string* name;
            const StateList* states;
        };
        struct StateListHash {
            size_t operator()(const StateList& states) const;
        };

        BlockRegistry();
        Entry Describe(int32_t hash, const std::string& name, StateList states);
        const Entry& At(uint16_t id) const {
            const Entry* entry = entries[id].load(std::memory_order_acquire);
            return entry ? *entry : unknown;
        }
        uint16_t Append(Entry entry);
        uint16_t Reserve(int32_t hash);
        uint16_t Put(Entry entry);

        mutable std::mutex mutex;
        // Readers take no lock: a published entry never changes, a new name publishes a new one.
        std::unique_ptr<std::atomic<const Entry*>[]> entries;
        std::deque<Entry> owned;
        std::atomic<size_t> size{0};
        std::unordered_map<int32_t, uint16_t> byHash;
        std::unordered_map<std::string, std::vector<uint16_t>> byName;
        std::unordered_map<std::string, uint16_t> defaults;
        std::vector<VanillaState> vanilla;
        std::atomic<bool> loaded{false};
        std::unordered_set<std::string> names;
        std::unordered_set<StateList, StateListHash> stateLists;
        const std::string noName;
        const StateList noStates;
        const Entry unknown{0, false, &noName, &noStates};
    };
}
