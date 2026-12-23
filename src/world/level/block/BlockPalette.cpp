#include "world/level/block/BlockPalette.hpp"

#include "util/FileIo.hpp"
#include "util/Json.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <optional>
#include <string_view>

namespace perlin {
    namespace {
        bool HasNativeWallStates(std::string_view name) {
            // These definitions add components to walls whose states are registered natively.
            constexpr std::string_view walls[] = {
                "minecraft:calcite_wall",
                "minecraft:packed_ice_brick_wall",
                "minecraft:polished_calcite_brick_wall",
                "minecraft:polished_calcite_wall",
                "minecraft:snow_brick_wall",
            };
            return std::ranges::find(walls, name) != std::ranges::end(walls);
        }

        // The game orders its blocks by this hash of the name.
        uint64_t NameSortKey(const std::string& name) {
            uint64_t h = 0xcbf29ce484222325ull;
            for (const unsigned char c : name)
                h = (h * 0x100000001b3ull) ^ c;
            return h;
        }

        StateValue PlainValue(const json::View& value) {
            if (value.isBool())
                return value.boolean();
            if (value.isNumber())
                return static_cast<int32_t>(value.integer());
            return value.str();
        }

        // A property of mojang-blocks.json writes its bits as true or as 1.
        std::vector<StateValue> PropertyValues(const json::View& property) {
            const std::string type = property["type"].str();
            std::vector<StateValue> values;
            for (const json::View v : property["values"].items()) {
                const json::View value = v["value"];
                if (type == "bool")
                    values.emplace_back(value.isBool() ? value.boolean() : value.integer() != 0);
                else if (type == "int")
                    values.emplace_back(static_cast<int32_t>(value.integer()));
                else
                    values.emplace_back(value.str());
            }
            return values;
        }
    }

    BlockPalette& BlockPalette::Instance() {
        static BlockPalette p(BlockRegistry::Instance());
        return p;
    }

    bool BlockPalette::LoadVanillaDefinitions(const std::string& path) {
        std::lock_guard loadLock(loadMutex);
        if (DefinitionsLoaded())
            return true;
        std::string text;
        if (!file::Read(path, text))
            return false;
        const auto document = json::Document::Parse(text);
        if (!document || !document->root().contains("block_properties") ||
            !document->root().contains("data_items")) {
            Log("blocks", "{} is not a mojang-blocks.json", path);
            return false;
        }
        const json::View root = document->root();
        std::unordered_map<std::string, std::vector<StateValue>> properties;
        for (const json::View property : root["block_properties"].items())
            properties[property["name"].str()] = PropertyValues(property);

        const size_t before = registry.Size();
        for (const json::View item : root["data_items"].items()) {
            const std::string name = item["name"].str();
            if (name.empty())
                continue;
            std::string sid = item["serialization_id"].str();
            if (sid.starts_with("tile."))
                sid = sid.substr(5);
            if (!sid.empty())
                rpKeyByName[name] = sid;

            std::map<std::string, const std::vector<StateValue>*> values;
            bool complete = true;
            for (const json::View property : item["properties"].items()) {
                const auto it = properties.find(property["name"].str());
                complete = complete && it != properties.end() && !it->second.empty();
                if (!complete)
                    break;
                values[it->first] = &it->second;
            }
            if (!complete)
                continue;
            std::vector<size_t> pick(values.size(), 0);
            for (bool more = true; more;) {
                StateList states;
                size_t at = 0;
                for (const auto& [key, options] : values)
                    states.emplace_back(key, (*options)[pick[at++]]);
                registry.AddGameState(name, std::move(states));
                at = 0;
                more = false;
                for (const auto& [key, options] : values) {
                    if (++pick[at] < options->size()) {
                        more = true;
                        break;
                    }
                    pick[at++] = 0;
                }
            }
        }
        definitionsLoaded.store(true, std::memory_order_release);
        Log("blocks", "{} block states are newer than the bundled ones", registry.Size() - before);
        return true;
    }

    std::string BlockPalette::ResourcePackKey(const std::string& fullName) const {
        if (!DefinitionsLoaded())
            return {};
        const auto it = rpKeyByName.find(fullName);
        return it == rpKeyByName.end() ? std::string() : it->second;
    }

    bool BlockPalette::LoadVersions(const std::string& versionsJson) {
        const auto document = json::Document::Parse(versionsJson);
        if (!document)
            return false;
        std::vector<VersionDelta> deltas;
        for (const json::View v : document->root()["versions"].items()) {
            VersionDelta d;
            d.before = v["before"].integer();
            for (const json::View r : v["removed"].items())
                d.removed.insert(r.str());
            for (const auto [block, props] : v["pinned"].members())
                for (const auto [key, value] : props.members())
                    d.pinned[block].emplace_back(key, PlainValue(value));
            deltas.push_back(std::move(d));
        }
        std::unordered_map<std::string, int> retired;
        for (const auto [block, since] : document->root()["retired"].members())
            retired.emplace(block, since.integer());

        std::lock_guard<std::mutex> lk(mutex);
        versionDeltas = std::move(deltas);
        retiredSince = std::move(retired);
        baseSequence.clear();
        for (const auto& state : registry.Vanilla()) {
            const std::string& name = registry.Name(state.id);
            baseSequence.push_back({state.id, NameSortKey(name)});
            if (state.dataDriven && !HasNativeWallStates(name))
                dataDriven.insert(state.id);
        }
        BuildLayoutLocked(false);
        return true;
    }

    bool BlockPalette::SequenceLoaded() const {
        std::lock_guard lock(mutex);
        return !baseSequence.empty();
    }

    size_t BlockPalette::SequenceCount() const {
        std::lock_guard lock(mutex);
        return sequence.size();
    }

    bool BlockPalette::SequenceVerified() const {
        std::lock_guard lock(mutex);
        return layoutVerified;
    }

    void BlockPalette::SetSequential(bool on) {
        // The mutex orders this with BuildLayoutLocked, which refreshes the air id of a sequential
        // palette. The air id is published before sequential turns on and cleared after it turns off,
        // so a reader that acquires sequential == true never pairs it with an air id from another mode.
        std::lock_guard<std::mutex> lk(mutex);
        int32_t air = -1;
        if (on) {
            const auto it = sequenceIndex.find(BlockRegistry::kAir);
            if (it != sequenceIndex.end())
                air = it->second;
        } else {
            sequential.store(false, std::memory_order_release);
        }
        sequentialAir.store(air, std::memory_order_release);
        if (on)
            sequential.store(true, std::memory_order_release);
    }

    void BlockPalette::TruncateSequence() {
        std::lock_guard<std::mutex> lk(mutex);
        if (baseSequence.empty())
            return;
        customRuns.clear();
        keptDataDriven.clear();
        layoutVerified = false;
        BuildLayoutLocked(false);
    }

    void BlockPalette::UseProtocol(int protocol) {
        std::lock_guard<std::mutex> lk(mutex);
        if (protocol == sequenceProtocol && !baseSequence.empty())
            return;
        sequenceProtocol = protocol;
        versionHidden.clear();
        if (!retiredSince.empty())
            for (const Slot& slot : baseSequence) {
                const auto since = retiredSince.find(registry.Name(slot.id));
                if (since != retiredSince.end() && (protocol <= 0 || protocol >= since->second))
                    versionHidden.insert(slot.id);
            }
        size_t applied = 0;
        for (const VersionDelta& d : versionDeltas) {
            if (protocol >= d.before)
                continue;
            applied++;
            for (const Slot& slot : baseSequence) {
                const std::string& name = registry.Name(slot.id);
                if (d.removed.contains(name)) {
                    versionHidden.insert(slot.id);
                    continue;
                }
                const auto pin = d.pinned.find(name);
                if (pin == d.pinned.end())
                    continue;
                for (const auto& [key, want] : pin->second) {
                    const StateValue* have = registry.State(slot.id, key);
                    if (!have)
                        continue;
                    const bool same =
                        StateNumber(want) ? StateNumber(*have) == StateNumber(want) : *have == want;
                    if (!same) {
                        versionHidden.insert(slot.id);
                        break;
                    }
                }
            }
        }
        layoutVerified = false;
        BuildLayoutLocked(layoutAppended);
        Log("blocks",
            "block ids for protocol {}: {} older-version deltas, {} states hidden, {} in the sequence",
            protocol, applied, versionHidden.size(), sequence.size());
    }

    void BlockPalette::InsertCustomRuns(std::vector<CustomRun> runs) {
        std::lock_guard<std::mutex> lk(mutex);
        if (baseSequence.empty())
            return;
        std::unordered_set<std::string> native, announced;
        for (const Slot& slot : baseSequence)
            (dataDriven.contains(slot.id) ? announced : native).insert(registry.Name(slot.id));
        keptDataDriven.clear();
        for (const CustomRun& r : runs)
            if (announced.contains(r.name))
                keptDataDriven.insert(r.name);
        std::erase_if(runs, [&](const CustomRun& r) {
            return native.contains(r.name) || announced.contains(r.name);
        });
        customRuns = std::move(runs);
        layoutVerified = false;
        BuildLayoutLocked(false);
    }

    void BlockPalette::BuildLayoutLocked(bool appended) {
        std::vector<Slot> custom;
        std::vector<const CustomRun*> order;
        for (const CustomRun& run : customRuns)
            order.push_back(&run);
        if (!appended)
            std::ranges::stable_sort(order, [](const CustomRun* a, const CustomRun* b) {
                const uint64_t ka = NameSortKey(a->name), kb = NameSortKey(b->name);
                return ka != kb ? ka < kb : a->name < b->name;
            });
        for (const CustomRun* run : order)
            for (const int32_t hash : run->hashes)
                custom.push_back({registry.Intern(hash), NameSortKey(run->name)});

        std::vector<Slot> native;
        native.reserve(baseSequence.size());
        for (const Slot& slot : baseSequence)
            if (!versionHidden.contains(slot.id) &&
                (!dataDriven.contains(slot.id) || keptDataDriven.contains(registry.Name(slot.id))))
                native.push_back(slot);

        layoutAppended = appended;
        sequence.clear();
        sequence.reserve(native.size() + custom.size());
        size_t next = 0;
        for (const Slot& slot : native) {
            while (!appended && next < custom.size() && custom[next].key < slot.key)
                sequence.push_back(custom[next++]);
            sequence.push_back(slot);
        }
        sequence.insert(sequence.end(), custom.begin() + static_cast<std::ptrdiff_t>(next), custom.end());

        sequenceIndex.clear();
        for (size_t i = 0; i < sequence.size(); i++)
            sequenceIndex.emplace(sequence[i].id, static_cast<int32_t>(i));
        if (sequential.load(std::memory_order_acquire)) {
            const auto it = sequenceIndex.find(BlockRegistry::kAir);
            sequentialAir.store(it == sequenceIndex.end() ? -1 : it->second, std::memory_order_release);
        }
    }

    bool BlockPalette::CalibrateSequence(int32_t serverAirId) {
        std::lock_guard<std::mutex> lk(mutex);
        if (layoutVerified || baseSequence.empty() || serverAirId < 0)
            return layoutVerified;
        const auto airIs = [&] {
            return static_cast<size_t>(serverAirId) < sequence.size() &&
                   sequence[static_cast<size_t>(serverAirId)].id == BlockRegistry::kAir;
        };
        if (airIs()) {
            layoutVerified = true;
            return true;
        }
        if (!customRuns.empty()) {
            const bool original = layoutAppended;
            BuildLayoutLocked(!original);
            if (airIs()) {
                layoutVerified = true;
                Log("blocks",
                    "server block ids do not sort custom blocks among the vanilla ones; {} {} custom blocks "
                    "instead (air={})",
                    (layoutAppended ? "appending" : "sorting"), customRuns.size(), serverAirId);
                return true;
            }
            BuildLayoutLocked(original);
        }
        return false;
    }

    uint16_t BlockPalette::InternRuntime(int32_t runtimeId) {
        if (!sequential.load(std::memory_order_acquire))
            return registry.Intern(runtimeId);
        if (runtimeId >= 0 && runtimeId == sequentialAir.load(std::memory_order_acquire))
            return BlockRegistry::kAir;
        size_t count = 0;
        {
            std::lock_guard<std::mutex> lk(mutex);
            count = sequence.size();
            if (runtimeId >= 0 && static_cast<size_t>(runtimeId) < count)
                return sequence[static_cast<size_t>(runtimeId)].id;
        }
        static std::atomic<bool> warned{false};
        if (!warned.exchange(true)) {
            if (count == 0)
                Log("blocks", "server uses sequential block ids but no sequence table is loaded; blocks it "
                              "sends will read as air");
            else
                Log("blocks",
                    "sequential block id {} is outside the loaded table ({} entries); this id will read as "
                    "air",
                    runtimeId, count);
        }
        return BlockRegistry::kAir;
    }

    std::string BlockPalette::RuntimeName(int32_t runtimeId) const {
        if (!sequential.load(std::memory_order_acquire)) {
            const auto id = registry.Lookup(runtimeId);
            return id ? registry.Name(*id) : std::string();
        }
        if (runtimeId == sequentialAir.load(std::memory_order_acquire))
            return registry.Name(BlockRegistry::kAir);
        std::lock_guard lock(mutex);
        if (runtimeId < 0 || static_cast<size_t>(runtimeId) >= sequence.size())
            return {};
        return registry.Name(sequence[static_cast<size_t>(runtimeId)].id);
    }

    int32_t BlockPalette::PlacementRuntimeId(const std::string& itemName, int32_t heldRuntimeId) {
        const std::string& heldName = registry.Name(InternRuntime(heldRuntimeId));
        if (itemName.empty() || heldName.empty() || heldName == itemName)
            return heldRuntimeId;
        // Some servers send an item stack whose block ID names a different
        // block than the item itself, while the world gets the right one.
        // When the item names a block of its own, place that block instead.
        const uint16_t own = registry.FindState(itemName);
        if (own == BlockRegistry::kAir)
            return heldRuntimeId;
        if (!registry.States(own).empty())
            return 0;
        const int32_t runtime = RuntimeId(own);
        return InternRuntime(runtime) == own ? runtime : 0;
    }

    uint16_t BlockPalette::LadderFacing(int face) const {
        if (face < 2 || face > 5)
            return BlockRegistry::kAir;
        return registry.FindState("minecraft:ladder", "facing_direction", std::to_string(face));
    }

    uint16_t BlockPalette::ShulkerBox(const std::string& name, int face) {
        return registry.Intern(name, {{"facing_direction", static_cast<int32_t>(face)}});
    }

    int BlockPalette::ShulkerBoxFace(uint16_t local, int told) const {
        constexpr int up = 1;
        return std::clamp(registry.StateInt(local, "facing_direction", told < 0 ? up : told), 0, 5);
    }

    int32_t BlockPalette::RuntimeId(uint16_t local) const {
        const int32_t hash = registry.Hash(local);
        if (!sequential.load(std::memory_order_acquire))
            return hash;
        if (local == BlockRegistry::kAir) {
            if (const int32_t air = sequentialAir.load(std::memory_order_acquire); air >= 0)
                return air;
        }
        std::lock_guard<std::mutex> lk(mutex);
        const auto it = sequenceIndex.find(local);
        return it == sequenceIndex.end() ? hash : it->second;
    }

}
