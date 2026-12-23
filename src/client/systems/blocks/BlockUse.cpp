#include "client/systems/blocks/BlockUse.hpp"

#include "util/Strings.hpp"
#include "world/level/block/BlockDefinition.hpp"

#include <algorithm>

namespace perlin::blockuse {
    bool IsReplaceable(std::string_view name) {
        return name.empty() || blocks::find(name).replaceable;
    }

    bool IsReplaceableCell(bool loaded, uint16_t id, const std::string& name) {
        return loaded && (id == 0 || (!name.empty() && IsReplaceable(name)));
    }

    bool IsUpperSlabPlacement(int face, float clickY) {
        return face == 0 || (face >= 2 && face <= 5 && clickY > 0.5f);
    }

    bool IsUpsideDownStairPlacement(int face, float clickY, bool current) {
        if (face == 0)
            return true;

        if (face == 1 || clickY <= 0.5f)
            return current;
        return true;
    }

    int StairDirection(float yaw) {

        const float turns = yaw * 4.0f / 360.0f + 0.5f;
        const int truncated = static_cast<int>(turns);
        const int quarter = (truncated - (static_cast<float>(truncated) > turns ? 1 : 0)) & 3;
        // Bedrock stores the direction of the full-height side.
        // At yaw zero the player faces south, which is state 2.
        static constexpr int kDirection[4] = {2, 1, 3, 0};
        return kDirection[quarter];
    }

    int PillarAxis(int face) {

        static constexpr int kAxis[4] = {2, 2, 1, 1};
        return face >= 2 && face <= 5 ? kAxis[face - 2] : 0;
    }

    bool IsInteractive(std::string_view name) {
        return blocks::find(name).interactive;
    }

    bool TakesUse(const std::string& blockName, int anchorCharge, const std::string& heldName) {
        if (blockName == "minecraft:respawn_anchor")
            return anchorCharge > 0 || heldName == "minecraft:glowstone";
        return IsInteractive(blockName);
    }

    Result Classify(const std::string& clickedName, bool clickedTakesUse, const std::string& neighbourName,
                    int clicked[3], int face, bool holdsItem, bool holdsBlock, bool sneaking, bool brushing) {
        static const int kOff[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
        const int f = std::clamp(face, 0, 5);
        Result r;
        const bool clickedReplaceable = IsReplaceable(clickedName);
        for (int i = 0; i < 3; i++)
            r.dest[i] = clickedReplaceable ? clicked[i] : clicked[i] + kOff[f][i];
        if (clickedTakesUse && !(sneaking && holdsItem)) {
            r.use = Use::Interact;
            return r;
        }
        if (brushing && holdsItem && !clickedName.empty() && str::StripNamespace(clickedName) != "air") {
            std::copy_n(clicked, 3, r.dest);
            r.use = Use::Brush;
            return r;
        }
        if (holdsBlock && (clickedReplaceable || IsReplaceable(neighbourName)))
            r.use = Use::Place;
        return r;
    }
}
