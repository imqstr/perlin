#include "world/level/block/PlacementState.hpp"

#include "world/level/block/Blocks.hpp"

#include <cmath>
#include <string>

namespace perlin {
    namespace {
        constexpr int kDown = 0, kUp = 1, kNorth = 2, kSouth = 3, kWest = 4, kEast = 5;
        const char* const kFaceName[6] = {"down", "up", "north", "south", "west", "east"};

        int Opposite(int face) {
            return face ^ 1;
        }

        // The nearest way the player looks, up and down included.
        int Looking3d(float yaw, float pitch) {
            if (pitch > 45.0f)
                return kDown;
            if (pitch < -45.0f)
                return kUp;
            return Looking(yaw);
        }

        int Clockwise(int face) {
            switch (face) {
            case kNorth:
                return kEast;
            case kEast:
                return kSouth;
            case kSouth:
                return kWest;
            default:
                return kNorth;
            }
        }

        // The old horizontal numbering: south 0, west 1, north 2, east 3.
        int32_t Legacy(int face) {
            switch (face) {
            case kSouth:
                return 0;
            case kWest:
                return 1;
            case kNorth:
                return 2;
            default:
                return 3;
            }
        }

        // Stairs: east 0, west 1, south 2, north 3.
        int32_t Weirdo(int face) {
            switch (face) {
            case kEast:
                return 0;
            case kWest:
                return 1;
            case kSouth:
                return 2;
            default:
                return 3;
            }
        }

        bool Has(const StateList& states, const std::string& key) {
            for (const auto& [k, v] : states)
                if (k == key)
                    return true;
            return false;
        }

        void Put(StateList& states, const std::string& key, StateValue value) {
            for (auto& [k, v] : states)
                if (k == key)
                    v = std::move(value);
        }

        // A state of the game, or the block's default when the combination does not exist.
        uint16_t Valid(const std::string& name, StateList states, uint16_t fallback) {
            auto& registry = BlockRegistry::Instance();
            const uint16_t id = registry.Intern(name, std::move(states));
            const bool olderVersion = !registry.Current(fallback);
            return olderVersion || registry.Current(id) ? id : fallback;
        }

        uint16_t WithNumber(uint16_t block, std::string_view key, int number) {
            auto& registry = BlockRegistry::Instance();
            StateList states = registry.States(block);
            for (auto& [name, value] : states)
                if (name == key)
                    value = NumberLike(value, number);
            return registry.Intern(registry.Name(block), std::move(states));
        }
    }

    int Looking(float yaw) {
        switch (static_cast<int>(std::floor(yaw / 90.0f + 0.5f)) & 3) {
        case 0:
            return kSouth;
        case 1:
            return kWest;
        case 2:
            return kNorth;
        default:
            return kEast;
        }
    }

    std::optional<OtherHalf> OtherHalfOf(uint16_t block) {
        const auto& registry = BlockRegistry::Instance();
        if (const int upper = registry.StateInt(block, "upper_block_bit", -1); upper >= 0)
            return OtherHalf{{0, upper ? -1 : 1, 0}, WithNumber(block, "upper_block_bit", !upper)};
        const int head = registry.StateInt(block, "head_piece_bit", -1);
        const int direction = registry.StateInt(block, "direction", -1);
        if (head < 0 || direction < 0)
            return std::nullopt;
        static constexpr int kToHead[4][2] = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
        const auto& [x, z] = kToHead[direction & 3];
        return OtherHalf{{head ? -x : x, 0, head ? -z : z}, WithNumber(block, "head_piece_bit", !head)};
    }

    bool IsOtherHalf(uint16_t block, const OtherHalf& half) {
        const auto& registry = BlockRegistry::Instance();
        const auto same = [&](std::string_view key) {
            return registry.StateInt(block, key, -1) == registry.StateInt(half.block, key, -1);
        };
        return registry.Name(block) == registry.Name(half.block) && same("upper_block_bit") &&
               same("head_piece_bit");
    }

    uint16_t OrientedState(uint16_t base, const PlacementAim& aim) {
        const int face = aim.face;
        const std::string name = BlockRegistry::Instance().Name(base);
        const std::string bare = name.substr(name.find(':') + 1);
        StateList states = BlockRegistry::Instance().States(base);
        const int look = Looking(aim.yaw);
        const int look3d = Looking3d(aim.yaw, aim.pitch);
        const bool top = face == kDown || (face != kUp && aim.clickY > 0.5);

        if (Has(states, "upper_block_bit"))
            Put(states, "upper_block_bit", false);
        if (Has(states, "head_piece_bit"))
            Put(states, "head_piece_bit", false);
        if (Has(states, "pillar_axis"))
            Put(states, "pillar_axis", std::string(face <= kUp ? "y" : face <= kSouth ? "z" : "x"));
        if (Has(states, "minecraft:cardinal_direction")) {
            // Most blocks turn their front to the player; doors, gates and campfires take the way the
            // player looks, anvils lie across it.
            int facing = Opposite(look);
            if (bare.contains("anvil"))
                facing = Clockwise(look);
            else if (bare.ends_with("door") && !bare.ends_with("trapdoor"))
                facing = Clockwise(
                    look); // a door's cardinal direction is a quarter turn clockwise of the way it faces
            else if (bare.ends_with("fence_gate") || bare.ends_with("campfire"))
                facing = look;
            Put(states, "minecraft:cardinal_direction", std::string(kFaceName[facing]));
        }
        if (Has(states, "direction")) {
            int32_t value = Legacy(Opposite(look));
            if (bare.ends_with("trapdoor"))
                value = 5 - Opposite(look); // north 3, south 2, west 1, east 0
            else if (bare == "bed" || bare == "straw_bed" || bare == "decorated_pot")
                value = Legacy(look);
            else if ((bare == "cocoa" || bare == "tripwire_hook") && face >= kNorth)
                value = Legacy(bare == "cocoa" ? Opposite(face) : face);
            Put(states, "direction", value);
        }
        if (Has(states, "weirdo_direction"))
            Put(states, "weirdo_direction", Weirdo(look));
        if (Has(states, "upside_down_bit"))
            Put(states, "upside_down_bit", top);
        if (Has(states, "minecraft:vertical_half"))
            Put(states, "minecraft:vertical_half", std::string(top ? "top" : "bottom"));

        const auto facingFor = [&]() -> int {
            if (bare == "observer")
                return look3d;
            if (bare == "hopper")
                return face <= kUp ? kDown : Opposite(face);
            if (bare == "ladder" || bare.ends_with("frame") || bare.ends_with("lightning_rod") ||
                bare == "end_rod" || bare.contains("amethyst") || bare.ends_with("wall_sign") ||
                bare.ends_with("wall_banner") || bare.ends_with("button") || bare.ends_with("_head") ||
                bare.ends_with("_skull"))
                return face;
            if (bare.ends_with("glazed_terracotta") || bare.ends_with("hanging_sign"))
                return Opposite(look);
            return Opposite(look3d);
        };
        if (Has(states, "facing_direction") && !bare.ends_with("_stem")) {
            int f = facingFor();
            if (bare == "end_rod" && f >= kNorth)
                f = Opposite(f); // the end rod numbers its sideways faces the other way round
            Put(states, "facing_direction", static_cast<int32_t>(f));
        }
        if (bare == "crafter" && Has(states, "orientation")) {
            const int front = Opposite(look3d);
            const int top = front <= kUp ? look : kUp;
            Put(states, "orientation", std::string(kFaceName[front]) + "_" + kFaceName[top]);
        }
        if (Has(states, "minecraft:facing_direction"))
            Put(states, "minecraft:facing_direction", std::string(kFaceName[facingFor()]));
        if (Has(states, "minecraft:block_face"))
            Put(states, "minecraft:block_face", std::string(kFaceName[face]));
        if (Has(states, "torch_facing_direction")) {
            static const char* const kTorch[6] = {"top", "top", "south", "north", "east", "west"};
            Put(states, "torch_facing_direction", std::string(kTorch[face]));
        }
        if (Has(states, "lever_direction")) {
            // Wall levers face away from their support; floor and ceiling levers follow the player's axis.
            const bool eastWest = look == kWest || look == kEast;
            if (face == kUp || face == kDown)
                Put(states, "lever_direction",
                    std::string(face == kUp ? (eastWest ? "up_east_west" : "up_north_south")
                                            : (eastWest ? "down_east_west" : "down_north_south")));
            else
                Put(states, "lever_direction", std::string(kFaceName[face]));
        }
        if (Has(states, "vine_direction_bits")) {
            // The side the vine hangs on: the block it was placed against (1 south, 2 west, 4 north, 8 east).
            static const int32_t kVineSide[6] = {0, 0, 1, 4, 8, 2};
            Put(states, "vine_direction_bits", kVineSide[face]);
        }
        if (Has(states, "ground_sign_direction"))
            Put(states, "ground_sign_direction",
                static_cast<int32_t>(
                    static_cast<int>(std::floor((aim.yaw + 180.0f) * 16.0f / 360.0f + 0.5f)) & 15));
        if (Has(states, "hanging"))
            Put(states, "hanging", face == kDown);
        if (Has(states, "attachment") && bare == "bell")
            Put(states, "attachment",
                std::string(face == kUp     ? "standing"
                            : face == kDown ? "hanging"
                                            : "side"));
        return Valid(name, std::move(states), base);
    }
}
