#include "world/level/structure/Templates.hpp"

#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "world/level/structure/JavaNbt.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace perlin::server::structure {
    namespace fs = std::filesystem;

    std::string StripNamespace(std::string_view s) {
        if (const size_t colon = s.find(':'); colon != std::string_view::npos)
            s.remove_prefix(colon + 1);
        return std::string(s);
    }

    const std::vector<uint16_t>& Template::Bedrock(int turns) const {
        const size_t t = static_cast<size_t>(turns & 3);
        std::call_once(translated[t], [&] {
            bedrock[t].reserve(palette.size());
            for (const JavaState& s : palette)
                bedrock[t].push_back(ToBedrock(Rotated(s, static_cast<int>(t))));
        });
        return bedrock[t];
    }

    std::shared_ptr<TemplateStore> TemplateStore::Find(const std::string& configured,
                                                       const std::string& dataDir) {
        std::vector<fs::path> candidates;
        if (!configured.empty()) {
            candidates.push_back(fs::path(configured) / "structures");
            candidates.push_back(fs::path(configured));
        } else {
            // Never discover a Mojang installation or a previous cached pack.
            return nullptr;
        }
        (void)dataDir;
        std::error_code ec;
        for (const fs::path& p : candidates)
            if (fs::is_directory(p / "village", ec) || fs::is_directory(p / "bastion", ec) ||
                fs::is_directory(p / "igloo", ec))
                return std::make_shared<TemplateStore>(p.string());
        if (!configured.empty())
            LogWarn("perlite", "perlite-structure-pack: no structure templates in {}", configured);
        return nullptr;
    }

    namespace {
        // The two parts of a jigsaw orientation ("north_up"), or the old single facing.
        void Orientation(const JavaState& s, std::string& front, std::string& top) {
            const std::string o = s.Get("orientation");
            if (const size_t u = o.find('_'); u != std::string::npos) {
                front = o.substr(0, u);
                top = o.substr(u + 1);
                return;
            }
            front = s.Get("facing", "north");
            top = front == "up" ? "north" : front == "down" ? "south" : "up";
        }
    }

    std::shared_ptr<const Template> TemplateStore::Get(std::string_view nameIn) const {
        const std::string name = StripNamespace(nameIn);
        {
            std::lock_guard lock(mutex);
            if (const auto it = templates.find(name); it != templates.end())
                return it->second;
        }
        std::shared_ptr<Template> t;
        std::ifstream in(fs::path(dir) / (name + ".nbt"), std::ios::binary);
        if (in) {
            const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                             std::istreambuf_iterator<char>());
            nbt::Value root;
            if (ReadTemplateNbt(bytes, root)) {
                t = std::make_shared<Template>();
                t->name = name;
                if (const nbt::Value* size = root.Find("size"); size && size->list.size() == 3) {
                    t->sx = static_cast<int>(size->list[0].integer);
                    t->sy = static_cast<int>(size->list[1].integer);
                    t->sz = static_cast<int>(size->list[2].integer);
                }
                const nbt::Value* palette = root.Find("palette");
                if (!palette)
                    if (const nbt::Value* palettes = root.Find("palettes");
                        palettes && !palettes->list.empty())
                        palette = &palettes->list[0];
                if (palette)
                    for (const nbt::Value& p : palette->list) {
                        JavaState s;
                        s.name = p.String("Name");
                        if (const nbt::Value* props = p.Find("Properties"))
                            for (const auto& e : props->compound)
                                s.props.emplace_back(e.first, e.second.text);
                        const std::string bare = StripNamespace(s.name);
                        t->isAir.push_back(bare == "air");
                        t->isJigsaw.push_back(bare == "jigsaw");
                        t->isStructureBlock.push_back(bare == "structure_block");
                        t->palette.push_back(std::move(s));
                    }
                if (const nbt::Value* blocks = root.Find("blocks"))
                    for (const nbt::Value& b : blocks->list) {
                        const nbt::Value* pos = b.Find("pos");
                        if (!pos || pos->list.size() != 3)
                            continue;
                        TemplateBlock tb;
                        tb.x = static_cast<int16_t>(pos->list[0].integer);
                        tb.y = static_cast<int16_t>(pos->list[1].integer);
                        tb.z = static_cast<int16_t>(pos->list[2].integer);
                        tb.state = static_cast<uint16_t>(b.Int("state"));
                        if (tb.state >= t->palette.size())
                            continue;
                        if (const nbt::Value* tag = b.Find("nbt")) {
                            tb.nbt = static_cast<int32_t>(t->nbts.size());
                            t->nbts.push_back(*tag);
                        }
                        t->blocks.push_back(tb);
                    }
                // The game keeps blocks in three lists (whole blocks, other blocks, blocks with data),
                // each by y, x and z; the jigsaws come out of the last in that order.
                std::ranges::stable_sort(t->blocks, [](const TemplateBlock& a, const TemplateBlock& b) {
                    const bool an = a.nbt >= 0, bn = b.nbt >= 0;
                    if (an != bn)
                        return !an;
                    if (a.y != b.y)
                        return a.y < b.y;
                    if (a.x != b.x)
                        return a.x < b.x;
                    return a.z < b.z;
                });
                for (const TemplateBlock& b : t->blocks) {
                    if (t->isJigsaw[b.state]) {
                        Jigsaw j;
                        j.x = b.x;
                        j.y = b.y;
                        j.z = b.z;
                        Orientation(t->palette[b.state], j.front, j.top);
                        if (b.nbt >= 0) {
                            const nbt::Value& n = t->nbts[static_cast<size_t>(b.nbt)];
                            const std::string old = n.String("attachement_type");
                            j.name = n.String("name", old);
                            j.target = n.String("target", old);
                            j.pool = n.String("pool", n.String("target_pool", "minecraft:empty"));
                            j.finalState = n.String("final_state", "minecraft:air");
                            const std::string joint = n.String("joint");
                            j.rollable =
                                joint.empty() ? (j.front == "up" || j.front == "down") : joint == "rollable";
                            j.selectionPriority = static_cast<int>(n.Int("selection_priority"));
                        }
                        t->jigsaws.push_back(j);
                    } else if (t->isStructureBlock[b.state] && b.nbt >= 0) {
                        const nbt::Value& n = t->nbts[static_cast<size_t>(b.nbt)];
                        if (n.String("mode", "DATA") == "DATA" || t->palette[b.state].Get("mode") == "data")
                            t->markers.push_back({b.x, b.y, b.z, n.String("metadata")});
                    }
                }
                if (const nbt::Value* entities = root.Find("entities"))
                    for (const nbt::Value& e : entities->list) {
                        const nbt::Value* pos = e.Find("pos");
                        const nbt::Value* tag = e.Find("nbt");
                        if (!pos || pos->list.size() != 3 || !tag)
                            continue;
                        t->entities.push_back(
                            {pos->list[0].real, pos->list[1].real, pos->list[2].real, tag->String("id")});
                    }
            }
        }
        std::lock_guard lock(mutex);
        return templates[name] = t;
    }

    namespace {
        // Registration order and weights observed in BDS 1.26.66.1. Crop variants share
        // the base farm template until their individual block processors are implemented.
        using Entry = std::pair<std::string_view, int>;
        const std::vector<Entry>& VillagePool(std::string_view pool) {
            static const std::map<std::string_view, std::vector<Entry>> weights = {
                {"village/plains/town_centers",
                 {
                     {"plains_fountain_01", 1},
                     {"plains_meeting_point_1", 1},
                     {"plains_meeting_point_2", 1},
                     {"plains_meeting_point_3", 1},
                 }},
                {"village/savanna/town_centers",
                 {
                     {"savanna_meeting_point_1", 2},
                     {"savanna_meeting_point_2", 1},
                     {"savanna_meeting_point_3", 3},
                     {"savanna_meeting_point_4", 3},
                 }},
                {"village/snowy/town_centers",
                 {
                     {"snowy_meeting_point_1", 2},
                     {"snowy_meeting_point_2", 1},
                     {"snowy_meeting_point_3", 3},
                 }},
                {"village/taiga/town_centers",
                 {
                     {"taiga_meeting_point_1", 2},
                     {"taiga_meeting_point_2", 2},
                 }},
                {"village/desert/town_centers",
                 {
                     {"desert_meeting_point_1", 3},
                     {"desert_meeting_point_2", 3},
                     {"desert_meeting_point_3", 1},
                 }},
                {"village/plains/streets",
                 {
                     {"corner_01", 2},
                     {"corner_02", 2},
                     {"corner_03", 2},
                     {"straight_01", 4},
                     {"straight_02", 4},
                     {"straight_03", 7},
                     {"straight_04", 7},
                     {"straight_05", 3},
                     {"straight_06", 4},
                     {"crossroad_01", 2},
                     {"crossroad_02", 1},
                     {"crossroad_03", 2},
                     {"crossroad_04", 2},
                     {"crossroad_05", 2},
                     {"crossroad_06", 2},
                     {"turn_01", 3},
                 }},
                {"village/plains/houses",
                 {
                     {"plains_small_house_1", 3},     {"plains_small_house_2", 3},
                     {"plains_small_house_3", 3},     {"plains_small_house_4", 3},
                     {"plains_small_house_5", 3},     {"plains_small_house_6", 2},
                     {"plains_small_house_7", 3},     {"plains_small_house_8", 3},
                     {"plains_medium_house_1", 4},    {"plains_medium_house_2", 4},
                     {"plains_big_house_1", 4},       {"plains_butcher_shop_1", 4},
                     {"plains_butcher_shop_2", 4},    {"plains_tool_smith_1", 4},
                     {"plains_shepherds_house_1", 4}, {"plains_armorer_house_1", 4},
                     {"plains_fisher_cottage_1", 4},  {"plains_tannery_1", 4},
                     {"plains_cartographer_1", 2},    {"plains_library_1", 6},
                     {"plains_library_2", 2},         {"plains_masons_house_1", 4},
                     {"plains_weaponsmith_1", 4},     {"plains_temple_3", 4},
                     {"plains_temple_4", 4},          {"plains_stable_1", 4},
                     {"plains_stable_2", 4},          {"plains_large_farm_1", 10},
                     {"plains_small_farm_1", 10},     {"plains_animal_pen_1", 2},
                     {"plains_animal_pen_2", 2},      {"plains_animal_pen_3", 8},
                     {"plains_accessory_1", 2},       {"plains_meeting_point_4", 6},
                     {"plains_meeting_point_5", 2},
                 }},
                {"village/savanna/streets",
                 {
                     {"corner_01", 2},    {"corner_03", 2},    {"straight_02", 4},  {"straight_04", 7},
                     {"straight_05", 3},  {"straight_06", 4},  {"straight_08", 4},  {"straight_09", 4},
                     {"straight_10", 4},  {"straight_11", 4},  {"crossroad_02", 1}, {"crossroad_03", 2},
                     {"crossroad_04", 2}, {"crossroad_05", 2}, {"crossroad_06", 2}, {"crossroad_07", 2},
                     {"split_01", 2},     {"split_02", 2},     {"turn_01", 3},
                 }},
                // 56 weighted slots; 19 distinct templates.
                {"village/snowy/streets",
                 {
                     {"corner_01", 2},
                     {"corner_02", 2},
                     {"corner_03", 2},
                     {"square_01", 2},
                     {"straight_01", 4},
                     {"straight_02", 4},
                     {"straight_03", 4},
                     {"straight_04", 7},
                     {"straight_06", 4},
                     {"straight_08", 4},
                     {"crossroad_02", 1},
                     {"crossroad_03", 2},
                     {"crossroad_04", 2},
                     {"crossroad_05", 2},
                     {"crossroad_06", 2},
                     {"turn_01", 3},
                 }},
                // 47 weighted slots; 16 distinct templates.
                {"village/taiga/streets",
                 {
                     {"corner_01", 2},
                     {"corner_02", 2},
                     {"corner_03", 2},
                     {"straight_01", 4},
                     {"straight_02", 4},
                     {"straight_03", 4},
                     {"straight_04", 7},
                     {"straight_05", 7},
                     {"straight_06", 4},
                     {"crossroad_01", 1},
                     {"crossroad_02", 1},
                     {"crossroad_04", 2},
                     {"crossroad_05", 2},
                     {"crossroad_06", 2},
                     {"turn_01", 3},
                 }},
                // 47 weighted slots; 15 distinct templates.
                {"village/desert/streets",
                 {
                     {"corner_01", 3},
                     {"corner_02", 3},
                     {"straight_01", 4},
                     {"straight_02", 4},
                     {"straight_03", 3},
                     {"crossroad_01", 3},
                     {"crossroad_02", 3},
                     {"crossroad_03", 3},
                     {"square_01", 3},
                     {"square_02", 3},
                     {"turn_01", 3},
                 }},
                // 35 weighted slots; 11 distinct templates.
                {"village/savanna/houses",
                 {
                     {"savanna_small_house_1", 4},    {"savanna_small_house_2", 4},
                     {"savanna_small_house_3", 4},    {"savanna_small_house_4", 4},
                     {"savanna_small_house_5", 4},    {"savanna_small_house_6", 4},
                     {"savanna_small_house_7", 4},    {"savanna_small_house_8", 4},
                     {"savanna_medium_house_1", 4},   {"savanna_medium_house_2", 4},
                     {"savanna_butchers_shop_1", 4},  {"savanna_butchers_shop_2", 4},
                     {"savanna_tool_smith_1", 4},     {"savanna_fletcher_house_1", 4},
                     {"savanna_shepherd_1", 4},       {"savanna_armorer_1", 4},
                     {"savanna_fisher_cottage_1", 4}, {"savanna_tannery_1", 4},
                     {"savanna_cartographer_1", 2},   {"savanna_library_1", 4},
                     {"savanna_mason_1", 4},          {"savanna_weaponsmith_1", 4},
                     {"savanna_weaponsmith_2", 4},    {"savanna_temple_1", 2},
                     {"savanna_temple_2", 6},         {"savanna_large_farm_1", 10},
                     {"savanna_large_farm_2", 8},     {"savanna_small_farm", 8},
                     {"savanna_animal_pen_1", 4},     {"savanna_animal_pen_2", 4},
                     {"savanna_animal_pen_3", 4},
                 }},
                // 136 weighted slots; 31 distinct templates.
                {"village/snowy/houses",
                 {
                     {"snowy_small_house_1", 2},
                     {"snowy_small_house_2", 2},
                     {"snowy_small_house_3", 2},
                     {"snowy_small_house_4", 2},
                     {"snowy_small_house_5", 2},
                     {"snowy_small_house_6", 2},
                     {"snowy_small_house_7", 2},
                     {"snowy_small_house_8", 2},
                     {"snowy_medium_house_1", 2},
                     {"snowy_medium_house_2", 2},
                     {"snowy_medium_house_3", 1},
                     {"snowy_butchers_shop_1", 2},
                     {"snowy_butchers_shop_2", 2},
                     {"snowy_tool_smith_1", 2},
                     {"snowy_fletcher_house_1", 2},
                     {"snowy_shepherds_house_1", 2},
                     {"snowy_armorer_house_1", 2},
                     {"snowy_armorer_house_2", 2},
                     {"snowy_fisher_cottage", 2},
                     {"snowy_tannery_1", 2},
                     {"snowy_cartographer_house_1", 2},
                     {"snowy_library_1", 2},
                     {"snowy_masons_house_1", 2},
                     {"snowy_masons_house_2", 2},
                     {"snowy_weapon_smith_1", 2},
                     {"snowy_temple_1", 2},
                     {"snowy_farm_1", 4},
                     {"snowy_farm_2", 4},
                     {"snowy_animal_pen_1", 2},
                     {"snowy_animal_pen_2", 2},
                 }},
                // 63 weighted slots; 30 distinct templates.
                {"village/taiga/houses",
                 {
                     {"taiga_small_house_1", 2},     {"taiga_small_house_2", 2},
                     {"taiga_small_house_3", 2},     {"taiga_small_house_4", 2},
                     {"taiga_small_house_5", 2},     {"taiga_medium_house_1", 2},
                     {"taiga_medium_house_2", 2},    {"taiga_medium_house_3", 2},
                     {"taiga_medium_house_4", 2},    {"taiga_butcher_shop_1", 2},
                     {"taiga_tool_smith_1", 2},      {"taiga_fletcher_house_1", 1},
                     {"taiga_shepherds_house_1", 2}, {"taiga_armorer_house_1", 1},
                     {"taiga_armorer_house_2", 1},   {"taiga_fisher_cottage_1", 2},
                     {"taiga_tannery_1", 2},         {"taiga_cartographer_house_1", 2},
                     {"taiga_library_1", 2},         {"taiga_masons_house_1", 2},
                     {"taiga_weaponsmith_1", 2},     {"taiga_weaponsmith_2", 2},
                     {"taiga_temple_1", 3},          {"taiga_large_farm_1", 8},
                     {"taiga_large_farm_2", 8},      {"taiga_small_farm_1", 1},
                     {"taiga_animal_pen_1", 2},
                 }},
                // 63 weighted slots; 27 distinct templates.
                {"village/desert/houses",
                 {
                     {"desert_small_house_1", 1},    {"desert_small_house_2", 1},
                     {"desert_small_house_3", 1},    {"desert_small_house_4", 1},
                     {"desert_small_house_5", 1},    {"desert_small_house_6", 1},
                     {"desert_small_house_7", 1},    {"desert_small_house_8", 1},
                     {"desert_medium_house_1", 2},   {"desert_medium_house_2", 2},
                     {"desert_butcher_shop_1", 2},   {"desert_tool_smith_1", 2},
                     {"desert_fletcher_house_1", 2}, {"desert_shepherd_house_1", 2},
                     {"desert_armorer_1", 1},        {"desert_fisher_1", 2},
                     {"desert_tannery_1", 2},        {"desert_cartographer_house_1", 2},
                     {"desert_library_1", 2},        {"desert_mason_1", 2},
                     {"desert_weaponsmith_1", 2},    {"desert_temple_1", 2},
                     {"desert_temple_2", 2},         {"desert_large_farm_1", 8},
                     {"desert_farm_1", 4},           {"desert_farm_2", 4},
                     {"desert_animal_pen_1", 2},     {"desert_animal_pen_2", 2},
                 }},
                // 57 weighted slots; 28 distinct templates.
            };
            static const std::vector<Entry> empty;
            const auto it = weights.find(pool);
            return it == weights.end() ? empty : it->second;
        }
    }

    const std::vector<std::string>& TemplateStore::Pool(std::string_view poolIn) const {
        const std::string pool = StripNamespace(poolIn);
        std::lock_guard lock(mutex);
        if (const auto it = pools.find(pool); it != pools.end())
            return it->second;
        std::vector<std::string>& list = pools[pool];
        std::error_code ec;
        const auto& weighted = VillagePool(pool);
        if (!weighted.empty()) {
            for (const auto& [name, weight] : weighted) {
                const auto path = pool + "/" + std::string(name);
                if (fs::is_regular_file(fs::path(dir) / (path + ".nbt"), ec))
                    for (int i = 0; i < weight; ++i)
                        list.push_back(path);
            }
            if (!list.empty())
                return list;
        }
        // Some BDS jigsaw pools are logical subdirectories, while their files are
        // stored under the parent directory with a flattened prefix. Restrict
        // this compatibility mapping to the vanilla bastion pools: arbitrary
        // custom pools must not accidentally select unrelated templates.
        if (pool.starts_with("bastion/")) {
            const auto add = [&](const std::string& name) {
                if (fs::is_regular_file(fs::path(dir) / (name + ".nbt"), ec))
                    list.push_back(name);
            };
            const auto collect = [&](const std::string& folder, std::string_view prefix,
                                     std::string_view suffix = "") {
                if (!fs::is_directory(fs::path(dir) / folder, ec))
                    return;
                for (const auto& e : fs::directory_iterator(fs::path(dir) / folder, ec)) {
                    if (!e.is_regular_file() || e.path().extension() != ".nbt")
                        continue;
                    const auto name = e.path().stem().string();
                    if (name.starts_with(prefix) && name.ends_with(suffix))
                        list.push_back(folder + "/" + name);
                }
            };
            if (pool == "bastion/hoglin_stable/starting_pieces")
                collect(pool, "starting_stairs_");
            else if (pool == "bastion/hoglin_stable/mirrored_starting_pieces")
                collect("bastion/hoglin_stable/starting_pieces", "stairs_", "_mirrored");
            else if (pool == "bastion/hoglin_stable/wall_bases")
                add("bastion/hoglin_stable/walls/wall_base");
            else if (pool == "bastion/hoglin_stable/walls")
                collect(pool, "side_wall_");
            else if (pool == "bastion/units/stages/rot/stage_1")
                collect("bastion/units/stages", "rot__stage_1_");
            else if (pool == "bastion/treasure/bases")
                add("bastion/treasure/bases/lava_basin");
            else if (pool == "bastion/treasure/walls") {
                add(pool + "/entrance_wall");
                add(pool + "/lava_wall");
            } else if (pool == "bastion/treasure/extensions/houses")
                collect("bastion/treasure/extensions", "house_");
            else if (pool == "bastion/treasure/extensions/small_pool" ||
                     pool == "bastion/treasure/extensions/large_pool") {
                collect("bastion/treasure/extensions",
                        pool.ends_with("small_pool") ? "small_bridge_" : "large_bridge_");
                add("bastion/treasure/extensions/empty");
            } else if (pool == "bastion/blocks/gold" || pool == "bastion/units/fillers/stage_0")
                add(pool);
            else if (!fs::is_directory(fs::path(dir) / pool, ec)) {
                const auto slash = pool.rfind('/');
                const std::string folder = pool.substr(0, slash), name = pool.substr(slash + 1);
                if (folder.starts_with("bastion/treasure/"))
                    collect(folder, name + "__");
                else if (folder == "bastion/units/stages" ||
                         folder == "bastion/hoglin_stable/large_stables" ||
                         folder == "bastion/hoglin_stable/small_stables")
                    collect(folder, name + "_");
            }
            if (!list.empty()) {
                std::ranges::sort(list);
                return list;
            }
        }
        if (pool != "empty" && fs::is_directory(fs::path(dir) / pool, ec))
            for (const auto& e : fs::directory_iterator(fs::path(dir) / pool, ec))
                if (e.is_regular_file() && e.path().extension() == ".nbt")
                    list.push_back(pool + "/" + e.path().stem().string());
        std::ranges::sort(list);
        return list;
    }

    std::string TemplateStore::Fallback(std::string_view poolIn) const {
        const std::string pool = StripNamespace(poolIn);
        const size_t slash = pool.rfind('/');
        if (slash == std::string::npos || pool.ends_with("/terminators"))
            return "empty";
        const std::string sibling = pool.substr(0, slash) + "/terminators";
        std::error_code ec;
        return fs::is_directory(fs::path(dir) / sibling, ec) ? sibling : "empty";
    }

    int TemplateStore::MaxHeight(std::string_view poolIn) const {
        const std::string pool = StripNamespace(poolIn);
        {
            std::lock_guard lock(mutex);
            if (const auto it = heights.find(pool); it != heights.end())
                return it->second;
        }
        int h = 0;
        for (const std::string& name : Pool(pool))
            if (const auto t = Get(name))
                h = std::max(h, t->sy);
        const std::string fallback = Fallback(pool);
        if (fallback != "empty")
            for (const std::string& name : Pool(fallback))
                if (const auto t = Get(name))
                    h = std::max(h, t->sy);
        std::lock_guard lock(mutex);
        return heights[pool] = h;
    }
}
