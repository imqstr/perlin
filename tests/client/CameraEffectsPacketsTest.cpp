#include "client/systems/multiplayer/bedrock/GameSession.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <map>

namespace {
    using namespace perlin;

    testing::AssertionResult Near(glm::vec3 a, glm::vec3 b) {
        if (glm::distance(a, b) < 0.001f) {
            return testing::AssertionSuccess();
        }
        return testing::AssertionFailure() << '(' << a.x << ", " << a.y << ", " << a.z << ") instead of ("
                                           << b.x << ", " << b.y << ", " << b.z << ')';
    }

    struct Rig {
        bedrock::GameSession session;
        CameraPose base{{100, 70, 200}, 135, 15};
        std::map<int64_t, TrackedEntity> entities;
        size_t replies = 0;
        int protocol;

        Rig(int protocol) : protocol(protocol) {
            session.BeginReplayMode("camera-effects", 7, protocol);
            session.Observers().SetSentTap([this](uint32_t, const std::vector<uint8_t>&) {
                ++replies;
            });
        }
        ~Rig() {
            session.Observers().SetSentTap({});
        }

        template <class Packet> std::vector<uint8_t> Body(const Packet& packet) {
            const net::context::ScopedSettings settings({protocol, -1});
            std::vector<uint8_t> result;
            EXPECT_TRUE(net::EncodeChecked(packet, result))
                << "camera fixture encodes completely in its profile";
            return result;
        }
        template <class Packet> void Inject(const Packet& packet) {
            session.InjectIncoming(Packet::kId, Body(packet));
        }
        void Tick() {
            session.Camera().Tick(base, [this](int64_t uid, TrackedEntity& found) {
                const auto it = entities.find(uid);
                if (it == entities.end())
                    return false;
                found = it->second;
                return true;
            });
        }
        void Set(int preset, std::optional<proto::Vec3F> position = {},
                 std::optional<proto::Vec2F> rotation = {}, bool defaults = false) {
            proto::CameraInstructionPacket packet;
            auto& set = packet.instructionSet.emplace();
            set.runtimeId = preset;
            set.position = position;
            set.rotation = rotation;
            if (defaults)
                set.default_ = true;
            Inject(packet);
            Tick();
        }
        void Clear(bool value = true) {
            proto::CameraInstructionPacket packet;
            packet.clear = value;
            Inject(packet);
            Tick();
        }
    };

    proto::CameraPresetsPacket Presets() {
        proto::CameraPresetsPacket packet;
        proto::CameraPresets free;
        free.name = "minecraft:free";
        free.playerEffects = false;
        free.audioListener = 0;
        packet.presets.push_back(free);
        proto::CameraPresets parent;
        parent.name = "test:parent";
        parent.parent = free.name;
        parent.position = {10.0f, 20.0f, 30.0f};
        parent.rotation = {10.0f, 20.0f};
        parent.playerEffects = false;
        parent.audioListener = 1;
        parent.horizontalRotationLimit = proto::Vec2F{180, 180};
        parent.verticalRotationLimit = proto::Vec2F{0, 180};
        parent.trackingRadius = 100.0f;
        packet.presets.push_back(parent);
        proto::CameraPresets child;
        child.name = "test:child";
        child.parent = parent.name;
        child.position.x = 99.0f;
        child.rotation.y = 45.0f;
        child.yawLimitMin = -90.0f;
        child.yawLimitMax = 90.0f;
        child.playerEffects = true;
        child.controlScheme = proto::CameraPresetsControlScheme::CameraRelativeStrafe;
        auto& assist = child.aimAssist.emplace();
        assist.presetId = "test:assist";
        assist.targetMode = proto::CameraPresetsAimAssistTargetMode::Angle;
        assist.angle = proto::Vec2F{20, 30};
        assist.distance = 12.0f;
        packet.presets.push_back(child);
        for (const char* name :
             {"minecraft:first_person", "minecraft:third_person", "minecraft:third_person_front"}) {
            proto::CameraPresets perspective;
            perspective.name = name;
            packet.presets.push_back(std::move(perspective));
        }
        proto::CameraPresets orbit;
        orbit.name = "minecraft:follow_orbit";
        orbit.radius = 2.0f;
        orbit.entityOffset = proto::Vec3F{0, 0, 0};
        packet.presets.push_back(std::move(orbit));
        return packet;
    }
}

namespace perlin::test {
    class CameraEffectsPackets : public testing::TestWithParam<int> {
    protected:
        void SetUp() override {
            rig.Inject(Presets());
        }

        Rig rig{GetParam()};
        CameraEffects& camera = rig.session.Camera();
    };
    INSTANTIATE_TEST_SUITE_P(Protocols, CameraEffectsPackets, testing::Values(944, 2193, kBedrockProtocol),
                             testing::PrintToStringParamName());

    TEST_P(CameraEffectsPackets, PresetsKeepPartialAxes) {
        const auto child = camera.PresetAt(2);
        ASSERT_TRUE(child) << "incoming presets retain partial per-axis inheritance data";
        EXPECT_EQ(child->positionComponents[0], 99.0f);
        EXPECT_FALSE(child->positionComponents[1]);
        EXPECT_FALSE(child->positionComponents[2]);
        EXPECT_FALSE(child->rotationComponents[0]);
        EXPECT_EQ(child->rotationComponents[1], 45.0f);
        ASSERT_TRUE(child)
            << "incoming presets retain yaw/effect settings and aim-assist metadata without claiming targeting";
        EXPECT_EQ(child->yawLimitMin, -90.0f);
        EXPECT_EQ(child->yawLimitMax, 90.0f);
        EXPECT_EQ(child->playerEffects, true);
        EXPECT_TRUE(child->aimAssist);
        EXPECT_EQ(child->aimAssist->presetId, "test:assist");
        EXPECT_EQ(child->aimAssist->distance, 12.0f);
    }

    TEST_P(CameraEffectsPackets, PoseInheritsMissingAxes) {
        rig.Set(2);
        auto pose = camera.Pose();
        EXPECT_TRUE(camera.PoseActive())
            << "partial child position and rotation inherit missing axes into the actual camera pose";
        EXPECT_TRUE(Near(pose.position, {99, 20, 30}));
        EXPECT_NEAR(pose.yaw, 135, 0.001f);
        EXPECT_NEAR(pose.pitch, -10, 0.001f);
        EXPECT_TRUE(camera.PlayerEffectsEnabled())
            << "explicit child effects and inherited listener reach camera consumers";
        EXPECT_TRUE(camera.AudioAtPlayer());
        rig.Set(1);
        EXPECT_FALSE(camera.PlayerEffectsEnabled())
            << "an explicitly false inherited effect flag disables the consumer";
        rig.Set(2, proto::Vec3F{1, 2, 3}, proto::Vec2F{4, 5});
        EXPECT_TRUE(Near(camera.Pose().position, {1, 2, 3}))
            << "set position and pitch/yaw override inherited preset axes";
        EXPECT_NEAR(camera.Pose().yaw, 95, 0.001f);
        EXPECT_NEAR(camera.Pose().pitch, -4, 0.001f);
        rig.Clear(false);
        EXPECT_TRUE(camera.PoseActive()) << "present clear=false does not clear a camera";
        rig.Clear();
        EXPECT_FALSE(camera.PoseActive()) << "clear=true returns control from an active preset";
        EXPECT_EQ(camera.PresetKind(), CameraEffects::Kind::None);
        rig.Set(2);
        EXPECT_TRUE(Near(camera.Pose().position, {1, 2, 3}))
            << "selecting a preset after clear restores its persistent command overrides";
        EXPECT_NEAR(camera.Pose().yaw, 95, 0.001f);
        rig.Set(2, {}, {}, true);
        EXPECT_TRUE(Near(camera.Pose().position, {99, 20, 30}))
            << "set default restores declared/inherited values rather than stale command overrides";
        EXPECT_NEAR(camera.Pose().yaw, 135, 0.001f);
        rig.Set(2, proto::Vec3F{7, 8, 9}, proto::Vec2F{10, 11}, true);
        EXPECT_TRUE(Near(camera.Pose().position, {99, 20, 30}))
            << "default=true wins over simultaneous position and rotation in the same incoming instruction";
        EXPECT_NEAR(camera.Pose().yaw, 135, 0.001f);
        EXPECT_NEAR(camera.Pose().pitch, -10, 0.001f);
    }

    TEST_P(CameraEffectsPackets, FreeCameraStaysInPlace) {
        rig.Set(0);
        EXPECT_TRUE(Near(camera.Pose().position, {0, 0, 0}))
            << "free-camera defaults are world-space zero, independent of the player's pose";
        EXPECT_NEAR(camera.Pose().yaw, 90, 0.001f);
        EXPECT_NEAR(camera.Pose().pitch, 0, 0.001f);
        rig.base.position += glm::vec3(40, 10, -20);
        rig.base.yaw += 50;
        rig.Tick();
        EXPECT_TRUE(Near(camera.Pose().position, {0, 0, 0}))
            << "a free camera does not follow the player between render ticks";
        EXPECT_NEAR(camera.Pose().yaw, 90, 0.001f);
    }

    TEST_P(CameraEffectsPackets, PerspectivesSelectTheCameraKind) {
        for (int index = 3; index < 6; ++index) {
            rig.Set(index);
            const CameraEffects::Kind expected[]{CameraEffects::Kind::FirstPerson,
                                                 CameraEffects::Kind::ThirdPerson,
                                                 CameraEffects::Kind::ThirdPersonFront};
            EXPECT_EQ(camera.PresetKind(), expected[index - 3])
                << "received builtin perspective selects the corresponding renderer camera kind";
        }
    }

    TEST_P(CameraEffectsPackets, InvalidPresetKeepsThePose) {
        rig.Set(0);
        proto::CameraInstructionPacket invalidSet;
        invalidSet.instructionSet.emplace().runtimeId = 999;
        auto& fov = invalidSet.fov.emplace();
        fov.fieldOfView = 90;
        fov.easeTime = 0;
        fov.easeType = "linear";
        rig.Inject(invalidSet);
        rig.Tick();
        EXPECT_TRUE(Near(camera.Pose().position, {0, 0, 0}))
            << "an invalid preset leaves the pose intact while other instruction fields still apply";
        EXPECT_EQ(camera.Fov(70), 90);
        proto::CameraInstructionPacket clearFov;
        clearFov.fov.emplace().clear = true;
        clearFov.fov->easeType = "linear";
        rig.Inject(clearFov);
        EXPECT_EQ(camera.Fov(73), 73) << "explicit FOV clear restores the live base FOV";
    }

    TEST_P(CameraEffectsPackets, TruncatedPacketsChangeNothing) {
        rig.Set(0);
        proto::CameraInstructionPacket malformed;
        malformed.instructionSet.emplace().runtimeId = 2;
        malformed.instructionSet->position = proto::Vec3F{7, 8, 9};
        auto bytes = rig.Body(malformed);
        bytes.resize(10);
        rig.session.InjectIncoming(malformed.kId, bytes);
        rig.Tick();
        EXPECT_TRUE(Near(camera.Pose().position, {0, 0, 0}))
            << "truncated set instructions cannot partially update the current pose";
        const auto presets = Presets();
        bytes = rig.Body(presets);
        if (!bytes.empty())
            bytes.pop_back();
        rig.session.InjectIncoming(presets.kId, bytes);
        EXPECT_TRUE(camera.PresetAt(2)) << "truncated preset arrays preserve the last complete registry";
        EXPECT_EQ(camera.PresetAt(2)->name, "test:child");
    }

    TEST_P(CameraEffectsPackets, TargetAndAttachment) {
        rig.Set(1, proto::Vec3F{0, 0, 0}, proto::Vec2F{0, -90});
        rig.entities[-99] = TrackedEntity{{10, 0, 0}, {10, 2, 0}, 15, 5};
        proto::CameraInstructionPacket target;
        target.target.emplace().entityUniqueId = -99;
        target.target->offset = proto::Vec3F{0, 0, 0};
        rig.Inject(target);
        rig.Tick();
        EXPECT_EQ(camera.TargetUid(), -99)
            << "target instructions retain signed unique IDs and affect actual camera orientation";
        EXPECT_NEAR(camera.Pose().yaw, 0, 0.001f);
        EXPECT_NEAR(camera.Pose().pitch, 0, 0.001f);
        proto::CameraInstructionPacket remove;
        remove.removeTarget = false;
        rig.Inject(remove);
        EXPECT_EQ(camera.TargetUid(), int64_t{-99}) << "removeTarget=false does not clear a target";
        remove.removeTarget = true;
        rig.Inject(remove);
        EXPECT_EQ(camera.TargetUid(), int64_t{0}) << "removeTarget=true clears the selected target";
        rig.Set(0, proto::Vec3F{1, 2, 3}, proto::Vec2F{0, -90});
        proto::CameraInstructionPacket attach;
        attach.attachToEntity = -99;
        rig.Inject(attach);
        rig.Tick();
        EXPECT_EQ(camera.AttachedUid(), -99)
            << "entity attachment does not translate an ordinary free camera";
        EXPECT_TRUE(camera.PoseActive());
        EXPECT_TRUE(Near(camera.Pose().position, {1, 2, 3}));
        rig.Set(6, {}, proto::Vec2F{0, -90});
        EXPECT_TRUE(camera.PoseActive())
            << "a subsequent boom camera consumes the retained attachment and tracked entity center";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 0, 0}));
        proto::CameraInstructionPacket detach;
        detach.detachFromEntity = false;
        rig.Inject(detach);
        EXPECT_EQ(camera.AttachedUid(), int64_t{-99}) << "detach=false preserves entity attachment";
        detach.detachFromEntity = true;
        rig.Inject(detach);
        rig.Tick();
        EXPECT_EQ(camera.AttachedUid(), 0)
            << "detach=true returns the active boom camera to the local-player reference";
        EXPECT_TRUE(camera.PoseActive());
        EXPECT_TRUE(Near(camera.Pose().position, rig.base.position - glm::vec3(2, 0, 0)));
    }

    TEST_P(CameraEffectsPackets, SplinePlayback) {
        proto::CameraSplinePacket definitions;
        auto& definition = definitions.splines.emplace_back();
        definition.name = "test:path";
        definition.totalTime = 10;
        definition.splineType = "LINEAR";
        definition.controlPoints = {{5, 6, 7}, {5, 6, 7}};
        rig.Inject(definitions);
        EXPECT_TRUE(camera.FindSpline("test:path").has_value())
            << "incoming spline definitions reach the real registry";
        proto::CameraInstructionPacket spline;
        spline.spline.emplace().totalTime = 0;
        spline.spline->splineIdentifier = "test:path";
        spline.spline->loadFromJson = true;
        spline.spline->curve = {{8, 9, 10}, {8, 9, 10}};
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "named playback recognizes case-folded types and uses registered points and duration";
        EXPECT_TRUE(Near(camera.Pose().position, {5, 6, 7}));
        spline.spline->loadFromJson = false;
        spline.spline->totalTime = 10;
        spline.spline->hasSplineType = true;
        spline.spline->splineType = "linear";
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "loadFromJson=false uses inline points even when the identifier matches a registered path";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        spline.spline->curve.clear();
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "an empty inline path does not silently start the matching named definition";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        spline.spline->loadFromJson.reset();
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "absent loadFromJson does not select named playback by identifier alone";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        spline.spline->loadFromJson = true;
        spline.spline->splineIdentifier = "test:missing";
        spline.spline->curve = {{1, 2, 3}, {1, 2, 3}};
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "a missing named definition leaves the previous path active instead of falling back to inline";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        spline.spline->splineIdentifier = "TEST:PATH";
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "named path identifiers remain case-sensitive when curve types are normalized";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        definition.splineType = "unknown";
        definition.controlPoints = {{1, 2, 3}, {1, 2, 3}};
        rig.Inject(definitions);
        spline.spline->splineIdentifier = "test:path";
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "an unknown registered spline type does not alias CatmullRom or replace the active path";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
        spline.spline->loadFromJson = false;
        spline.spline->splineType = "unknown";
        rig.Inject(spline);
        rig.Tick();
        EXPECT_TRUE(camera.PoseActive())
            << "an explicit unknown inline spline type does not replace the active path";
        EXPECT_TRUE(Near(camera.Pose().position, {8, 9, 10}));
    }

    TEST_P(CameraEffectsPackets, ControlSchemes) {
        rig.Set(0);
        proto::ClientboundControlsSchemePacket control;
        control.scheme = proto::ClientboundControlsSchemePacketScheme::CameraRelative;
        rig.Inject(control);
        EXPECT_EQ(camera.ControlScheme(), 1) << "received control scheme reaches the input consumer";
        EXPECT_FALSE(camera.TakeControlPitchReset())
            << "camera-relative scheme alone requests no pitch reset";
        control.scheme = proto::ClientboundControlsSchemePacketScheme::CameraRelativeStrafe;
        for (int repeat = 0; repeat < 2; ++repeat) {
            rig.Inject(control);
            EXPECT_TRUE(camera.TakeControlPitchReset())
                << "each received strafe scheme requests a pitch reset, including duplicate values";
            EXPECT_FALSE(camera.TakeControlPitchReset()) << "a control pitch-reset event is consumed once";
        }
    }

    TEST_P(CameraEffectsPackets, Shake) {
        proto::CameraShakePacket shake;
        shake.action = proto::CameraShakePacketAction::Add;
        shake.type = 1;
        shake.intensity = 0.5f;
        shake.duration = 10;
        rig.Inject(shake);
        EXPECT_TRUE(camera.Shaking()) << "camera-shake Add starts the presentation effect";
        shake.action = static_cast<proto::CameraShakePacketAction>(255);
        shake.intensity = 0;
        shake.duration = 0;
        rig.Inject(shake);
        EXPECT_TRUE(camera.Shaking()) << "an unknown camera-shake action leaves the active effect unchanged";
        shake.action = proto::CameraShakePacketAction::Stop;
        rig.Inject(shake);
        EXPECT_FALSE(camera.Shaking()) << "camera-shake Stop stops the presentation effect";
    }

    TEST_P(CameraEffectsPackets, Fade) {
        proto::CameraInstructionPacket emptyFade;
        emptyFade.fade.emplace();
        rig.Inject(emptyFade);
        EXPECT_TRUE(camera.Fading()) << "present-empty fade starts the default fade instead of being ignored";
        camera.Reset();
        proto::CameraInstructionPacket fade;
        fade.fade.emplace().timeData = proto::CameraInstructionPacketFadeTimeData{0, 10, 0};
        fade.fade->colorRgb = proto::Vec3F{0.25f, 0.5f, 0.75f};
        rig.Inject(fade);
        rig.Tick();
        const auto tint = camera.Tint();
        EXPECT_NEAR(tint.r, 0.25f, 0.001f)
            << "timed fade fields reach the rendered color and opacity without a sleep in every profile";
        EXPECT_NEAR(tint.g, 0.5f, 0.001f);
        EXPECT_NEAR(tint.b, 0.75f, 0.001f);
        EXPECT_EQ(tint.a, 1.0f);
    }

    TEST_P(CameraEffectsPackets, NewSessionClearsTheCamera) {
        proto::CameraSplinePacket path;
        auto& definition = path.splines.emplace_back();
        definition.name = "test:path";
        definition.totalTime = 10;
        definition.splineType = "LINEAR";
        definition.controlPoints = {{5, 6, 7}, {5, 6, 7}};
        rig.Inject(path);
        rig.Set(0);
        proto::CameraInstructionPacket instruction;
        instruction.target.emplace().entityUniqueId = -99;
        instruction.target->offset = proto::Vec3F{0, 0, 0};
        instruction.attachToEntity = -99;
        auto& fov = instruction.fov.emplace();
        fov.fieldOfView = 90;
        fov.easeTime = 0;
        fov.easeType = "linear";
        instruction.fade.emplace().timeData = proto::CameraInstructionPacketFadeTimeData{0, 10, 0};
        rig.Inject(instruction);
        proto::ClientboundControlsSchemePacket control;
        control.scheme = proto::ClientboundControlsSchemePacketScheme::CameraRelativeStrafe;
        rig.Inject(control);
        proto::CameraShakePacket shake;
        shake.action = proto::CameraShakePacketAction::Add;
        shake.type = 1;
        shake.intensity = 0.5f;
        shake.duration = 10;
        rig.Inject(shake);
        EXPECT_TRUE(camera.PoseActive())
            << "lifecycle fixture contains active effects, registries, target, attachment and controls";
        EXPECT_TRUE(camera.Fading());
        EXPECT_TRUE(camera.Shaking());
        EXPECT_EQ(camera.Fov(70), 90);
        EXPECT_EQ(camera.TargetUid(), -99);
        EXPECT_EQ(camera.AttachedUid(), -99);
        EXPECT_TRUE(camera.PresetAt(0));
        EXPECT_TRUE(camera.FindSpline("test:path"));
        EXPECT_EQ(camera.ControlScheme(), 2);
        EXPECT_EQ(rig.replies, size_t{0}) << "clientbound camera effects do not invent network replies";
        rig.session.BeginReplayMode("camera-restart", 7, GetParam());
        EXPECT_FALSE(camera.PoseActive())
            << "starting a new replay session clears prior-server camera state and registries";
        EXPECT_FALSE(camera.Fading());
        EXPECT_FALSE(camera.Shaking());
        EXPECT_EQ(camera.Fov(70), 70);
        EXPECT_EQ(camera.TargetUid(), 0);
        EXPECT_EQ(camera.AttachedUid(), 0);
        EXPECT_FALSE(camera.PresetAt(0));
        EXPECT_FALSE(camera.FindSpline("test:path"));
        EXPECT_EQ(camera.ControlScheme(), -1);
        EXPECT_FALSE(camera.TakeControlPitchReset());
    }

    TEST(CameraControlScheme, NeedsAPlayer) {
        bedrock::GameSession beforePlayer;
        proto::ClientboundControlsSchemePacket control;
        control.scheme = proto::ClientboundControlsSchemePacketScheme::CameraRelative;
        const net::context::ScopedSettings settings({beforePlayer.Connection().Protocol(), -1});
        beforePlayer.InjectIncoming(control.kId, net::Encode(control));
        EXPECT_EQ(beforePlayer.Camera().ControlScheme(), -1)
            << "control-scheme packets require a local player before changing input behavior";
    }
}
