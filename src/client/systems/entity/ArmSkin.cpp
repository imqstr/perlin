#include "client/systems/entity/ArmSkin.hpp"

#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/entity/GeometryPolicy.hpp"

#include <algorithm>
#include <string_view>

namespace perlin::entity {
    namespace {
        // Width of a stock arm box: 3 when slim, 4 when wide, 0 when the rig draws this arm another way.
        int StockArmWidth(const attachable::Geometry& rig, std::string_view name, glm::vec2 uv) {
            const auto bone = std::ranges::find(rig.bones, name, &attachable::Bone::name);
            if (bone == rig.bones.end())
                return 0;
            for (const attachable::Cube& cube : bone->cubes)
                if (cube.boxUv && !cube.mirror && cube.uv == uv && cube.size.y == 12.0f &&
                    cube.size.z == 4.0f && (cube.size.x == 3.0f || cube.size.x == 4.0f))
                    return static_cast<int>(cube.size.x);
            return 0;
        }
    }

    std::optional<LoadedSkin> ArmSkin(const SkinData& skin) {
        LoadedSkin arms;
        arms.slimArms = skin.slim;
        attachable::GeometryLibrary library;
        if (!skin.geometryJson.empty() && !skin.legacyUpgraded)
            library.Load(skin.geometryJson);
        const attachable::Geometry* rig = library.Find(skin.geometryName);
        int textureWidth = 64, textureHeight = 64;
        if (rig) {
            const int right = StockArmWidth(*rig, "rightarm", {40.0f, 16.0f});
            if (right == 0 || right != StockArmWidth(*rig, "leftarm", {32.0f, 48.0f}))
                return std::nullopt;
            if (!(rig->textureWidth >= 64.0f && rig->textureWidth <= 2048.0f && rig->textureHeight >= 64.0f &&
                  rig->textureHeight <= 2048.0f))
                return std::nullopt;
            arms.slimArms = right == 3;
            textureWidth = static_cast<int>(rig->textureWidth);
            textureHeight = static_cast<int>(rig->textureHeight);
        } else if (!policy::ClassicName(skin.geometryName)) {
            return std::nullopt;
        }

        const int side = 64 * skin.skinWidth / textureWidth;
        if ((side != 64 && side != 128) || side * textureWidth != 64 * skin.skinWidth ||
            side * textureHeight != 64 * skin.skinHeight || side > skin.skinWidth || side > skin.skinHeight)
            return std::nullopt;
        arms.skinId = "server-" + std::to_string(skin.serial);
        arms.skinWidth = arms.skinHeight = side;
        const size_t row = static_cast<size_t>(side) * 4;
        arms.skinRgba.reserve(row * static_cast<size_t>(side));
        for (int y = 0; y < side; ++y) {
            const auto from = skin.skinRgba.begin() + static_cast<ptrdiff_t>(y) * skin.skinWidth * 4;
            arms.skinRgba.insert(arms.skinRgba.end(), from, from + static_cast<ptrdiff_t>(row));
        }
        return arms;
    }
}
