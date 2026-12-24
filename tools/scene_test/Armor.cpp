// Client-side pose, MoLang and armor matrix workload. GPU draw time belongs
// to the in-client armor32 scene and is deliberately excluded here.
#include "Samples.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include <bit>
#include <cmath>

using namespace perlin;
using namespace perlin::attachable;
using namespace scene_test;

namespace {
    Geometry Rig(std::initializer_list<const char*> names) {
        Geometry g;
        for (auto name : names) {
            auto& bone = g.bones.emplace_back();
            bone.name = name;
            const int i = int(g.bones.size()) - 1;
            bone.parent = i > 6 ? i - 6 : i > 0 ? 0 : -1;
            bone.pivot = {float(i % 3 - 1) * 5, float(24 - i), 0};
            if (bone.name != "root")
                bone.cubes.emplace_back();
        }
        return g;
    }
    void Digest(uint64_t& hash, std::span<const glm::mat4> matrices) {
        for (const auto& matrix : matrices)
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r) {
                    const float x = matrix[c][r];
                    hash = hash * 1099511628211ULL + (x == 0 ? 0 : std::bit_cast<uint32_t>(x));
                }
    }
}

int main() {
    const int count = Setting("PERLIN_SCENE_TEST_ENTITIES", 1000, 1, 100000);
    const int steps = Setting("PERLIN_SCENE_TEST_STEPS", 180, 1, 10000);
    auto body =
        Rig({"root", "body", "head", "rightarm", "leftarm", "rightleg", "leftleg", "jacket", "hat",
             "rightsleeve", "leftsleeve", "rightpants", "leftpants", "cape", "rightitem", "leftitem"});
    const Geometry armor[] = {Rig({"root", "head", "visor"}), Rig({"root", "body", "rightarm", "leftarm"}),
                              Rig({"root", "body", "rightleg", "leftleg"}),
                              Rig({"root", "rightleg", "leftleg"})};
    auto controller = molang::Expr::Parse(
        "v.attack_time + v.helmet_layer_visible + v.leg_layer_visible + v.player_x_rotation + v.item_use_normalized");
    if (!controller)
        return 2;
    entity::Entity actor;
    actor.isPlayer = true;
    actor.armor[0] = "minecraft:diamond_helmet";
    actor.mainHand = "minecraft:diamond_sword";
    entity::QueryContext c;
    c.e = &actor;
    c.groundSpeed = 4;
    c.limbAmount = .8f;
    std::vector<BoneMatrixMemo> memo(count);
    uint64_t digest = 0;
    std::vector<double> samples;
    for (int frame = -5; frame < steps; ++frame) {
        auto start = Clock::now();
        for (int i = 0; i < count; ++i) {
            float phase = float(i + frame) * .07f;
            c.limbSwing = phase;
            c.pitch = 25 * std::sin(phase);
            c.headYaw = 30 * std::cos(phase);
            c.walkDistance = phase;
            const float attack = float((i + frame + 5) % 20) * .05f;
            auto scope = entity::bedrock::PlayerRenderScope(c, attack, false);
            const float result = static_cast<float>(controller->Number(scope));
            digest = digest * 1099511628211ULL + std::bit_cast<uint32_t>(result);
            auto pose = entity::bedrock::PlayerPose(c, attack, false);
            std::vector<glm::mat4> visible;
            ComputeBoneMatrices(body, pose, nullptr, nullptr, visible, &memo[i]);
            WornPose worn;
            worn.Capture(body, visible);
            MaskSkinBones(body, {}, visible);
            Digest(digest, visible);
            for (const auto& layer : armor) {
                std::vector<glm::mat4> bones;
                if (!worn.Skin(layer, pose, WornPose::Fit::Joints, bones))
                    return 3;
                Digest(digest, bones);
            }
        }
        if (frame >= 0)
            samples.push_back(Ms(start));
    }
    std::printf("players=%d armor_layers=4 steps=%d\n", count, steps);
    Report("armor_pose", samples, digest);
}
