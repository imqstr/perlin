#pragma once
#include <limits>
#include "client/systems/camera/Camera.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/systems/model/Equipment.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/VehiclePhysics.hpp"
#include "world/movement/java/1.12.2/Boat.hpp"
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/GlideBoostRequest.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/JumpGait.hpp"
#include "client/systems/player/component/MovingPlayer.hpp"
#include "client/systems/player/component/RiptideRequest.hpp"
#include "client/systems/player/component/SetFlag.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "client/systems/player/system/MovementStateTick.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/PlayerFov.hpp"
#include "client/systems/player/PlayerCorrectionOffset.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"

#include <chrono>
#include <deque>
#include <vector>
#include <mutex>
#include <optional>

namespace perlin {
    class LocalPlayer {
        friend struct MovementProtocolTestAccess;

    public:
        using BeforeTick = std::function<void()>;
        void Update(GameSession& session, InputManager& input, Camera& camera, const BlockLibrary& blocks,
                    float dt, const BeforeTick& beforeTick = {});

        const physics::State& State() const {
            return state;
        }
        glm::dvec3 AimEye() const {
            const double t = PartialTick();
            return {previous.x + (state.x - previous.x) * t,
                    previous.y + (state.y - previous.y) * t + eyeOffset,
                    previous.z + (state.z - previous.z) * t};
        }
        float FovModifier() const {
            return fov.Sample(PartialTick());
        }
        void SetFovEffects(bool enabled) {
            fovEffectsEnabled = enabled;
        }
        void SetFovItemUse(bool bow, bool scope) {
            fovBow = bow;
            fovScope = scope;
        }
        const WalkBob& Bob() const {
            return walkBob;
        }
        float PartialTick() const {
            return static_cast<float>(std::clamp(accumulator / physics::kTickSeconds, 0.0, 1.0));
        }
        uint64_t TickCount() const {
            return tickCounter;
        }
        double TravelDistance() const {
            return travelDistance - tickTravelDistance * (1.0 - PartialTick());
        }
        bool TraveledLastTick() const {
            return tickTravelDistance > 1e-6;
        }
        uint64_t TeleportSerial() const {
            return teleportSerial;
        }
        bool JumpGait() const {
            return actors.all_of<movement::JumpGait>(self) && !state.onGround && !Flying();
        }
        uint32_t JumpSerial() const {
            return jumpSerial;
        }

        glm::vec3 TickDisplacement() const {
            return {static_cast<float>(state.x - previous.x), static_cast<float>(state.y - previous.y),
                    static_cast<float>(state.z - previous.z)};
        }
        size_t PredictionHistorySize() const {
            return history.size();
        }
        using TickObserver = std::function<void(uint64_t, const physics::State&, const physics::Input&)>;
        void ObserveTicks(TickObserver observer) {
            tickObserver = std::move(observer);
        }
        const Equipment& Equipped() const {
            return equipment;
        }
        Equipment& Equipped() {
            return equipment;
        }
        void ReadEquipment(const GameSession& session);
        float EyeHeight(const GameSession& session) const;
        bool Sneaking() const {
            return actors.all_of<movement::Sneaking>(self);
        }
        bool Sprinting() const {
            return actors.all_of<movement::Sprinting>(self);
        }
        bool InWater() const {
            return state.inWater;
        }
        bool Swimming() const {
            return actors.all_of<movement::Swimming>(self);
        }
        bool Riding() const {
            return rideLock;
        }

        void SetCameraControl(int scheme, float cameraYaw) {
            using Scheme = movement::CameraSteering::Scheme;
            const auto next = static_cast<Scheme>(scheme);
            auto& steering = actors.get<movement::CameraSteering>(self);
            if (next != steering.scheme)
                resetControlPitch =
                    next == Scheme::CameraRelativeStrafe || next == Scheme::PlayerRelativeStrafe;
            steering = {next, cameraYaw};
        }
        void RequestCameraControlPitchReset() {
            resetControlPitch = true;
        }
        void SetCameraView(std::optional<std::array<float, 3>> direction) {
            cameraView = direction;
        }
        void SetToggleModes(bool sprint, bool sneak) {
            sprintToggle = sprint;
            sneakToggle = sneak;
        }
        bool SprintLatched() const {
            return sprintToggle && sprintLatch;
        }
        bool SneakLatched() const {
            return sneakToggle && sneakLatch;
        }
        bool Flying() const {
            return actors.all_of<movement::Flying>(self);
        }
        bool Gliding() const {
            return actors.all_of<movement::Gliding>(self);
        }
        bool Crawling() const {
            return actors.all_of<movement::Crawling>(self);
        }

        void SetItemSlow(bool slow, uint32_t duration = 0, bool restart = false, float modifier = 0.35f) {
            if (slow && (!itemSlow || restart))
                itemSlowUntil = duration ? tickCounter + duration : 0;
            if (!slow || !duration)
                itemSlowUntil = 0;
            itemSlow = slow;
            itemSlowModifier = slow ? modifier : 0.35f;
        }
        void SetRidePosition(bool riding, double x, double y, double z) {
            rideLock = riding;
            rideX = x;
            rideY = y;
            rideZ = z;
        }
        void BeginItemUse() {
            itemUseStart = tickCounter;
        }

        void ReleaseTrident(int riptideLevel, bool raining) {
            if (riptideLevel > 0 && tickCounter - itemUseStart >= 10 && (state.inWater || raining) &&
                !rideLock)
                actors.emplace_or_replace<movement::RiptideRequest>(self, riptideLevel);
        }

        void UseFirework() {
            if (Gliding())
                actors.emplace_or_replace<movement::GlideBoostRequest>(self);
        }
        bool SpinAttack() const {
            return state.spinAttack;
        }
        bool NeedsMobBoxes() const {
            return actors.all_of<movement::RiptideRequest>(self) || state.spinAttack;
        }
        void SwapMobBoxes(std::vector<physics::Box>& boxes) {
            actors.get<movement::NearbyMobs>(self).boxes.swap(boxes);
        }

        void ModMotion(bool add, double x, double y, double z, bool ax, bool ay, bool az);
        void ModTeleport(double x, double y, double z, bool keepVelocity);
        void ReplayPlace(double px, double py, double pz) {
            state.x = px;
            state.y = py;
            state.z = pz;
            state.vx = state.vy = state.vz = 0;
            state.onGround = false;
        }

        float EyeOffset() const {
            return eyeOffset;
        }
        // Java 1.8.9 mouse look: EntityRenderer.updateCameraAndRender turns integer mouse
        // counts into rotation with Entity.setAngles, so every yaw and pitch step is a
        // multiple of f1 * 0.15 for the sensitivity slider. degreesPerCount is Perlin's
        // mouse sensitivity, which equals f1 * 0.15 at the vanilla default.
        void JavaLook(Camera& camera, float yawDegrees, float pitchDegrees, float degreesPerCount);
        // EntityPlayer.attackTargetEntityWithCurrentItem on a target whose client-side
        // attackEntityFrom succeeds: knockback slows the attacker and ends sprinting.
        void JavaAttackKnockback(GameSession& session);
        float JavaYaw() const {
            return javaYaw;
        }
        float JavaPitch() const {
            return javaPitch;
        }
        // EntityLivingBase.rotationYawHead: the yaw of the last completed tick. 1.8.9 picks the
        // block or entity under the crosshair with it at the start of a tick.
        float JavaHeadYaw() const {
            return javaHeadYaw;
        }
        // Entity.getPositionEyes(1): the simulated position, not the rendered one.
        glm::dvec3 JavaTickEye(double height) const {
            return {state.x, state.y + height, state.z};
        }

    private:
        void SyncJavaRotation(const Camera& camera);
        float javaYaw = 0.0f, javaPitch = 0.0f, javaHeadYaw = 0.0f;
        float javaCameraYaw = std::numeric_limits<float>::quiet_NaN(),
              javaCameraPitch = std::numeric_limits<float>::quiet_NaN();
        double javaLookX = 0.0, javaLookY = 0.0;
        int horseJumpCounter = 0;
        float horseJumpPower = 0.0f;
        bool javaJumpInput = false;
        struct ModCommand {
            bool teleport = false, add = false, keep = false, ax = true, ay = true, az = true;
            double x = 0, y = 0, z = 0;
        };
        std::mutex modMutex;
        std::vector<ModCommand> modQueue;
        void ApplyModCommands();
        void SetGliding(bool on) {
            movement::setFlag<movement::Gliding>(actors, self, on);
        }
        void SetSprinting(bool on) {
            movement::setFlag<movement::Sprinting>(actors, self, on);
        }
        void SetSneaking(bool on) {
            movement::setFlag<movement::Sneaking>(actors, self, on);
        }
        void ApplyServerMotion(GameSession& session, Camera& camera, GameSession::ServerMotion motion);
        void ApplyAbilityUpdates(const GameSession& session);
        void ApplyAttributeUpdates(GameSession& session);
        void ApplyEffectUpdates(GameSession& session);
        void ApplyMovementEffectUpdates(GameSession& session);
        void ApplyMovementFlagUpdates(GameSession& session);
        void ApplyMotionUpdate(GameSession& session, const GameSession::MotionUpdate& update);
        void ReplayFrom(GameSession& session, size_t first);
        void ApplyVehicleCorrections(GameSession& session);

        bool TickVehicle(GameSession& session, float forward, float strafe, bool jump, float riderPitch,
                         const physics::World& world);
        void ReadInput(const GameSession& session, const InputManager& input, const Camera& camera);
        void ReadSession(GameSession& session, const std::vector<GameSession::EffectState>& effects);
        void Tick(GameSession& session, const InputManager& input, const Camera& camera,
                  const physics::World& world, const BeforeTick& beforeTick = {});

        std::optional<movement::MoveInput::JavaVehiclePose>
        TickJava1201Boat(GameSession& session, const physics::World& world, entity::Entity& mount,
                         const physics::java1201::BoatControls& input);

        void TickJava(GameSession& session, const InputManager& input, const Camera& camera,
                      const physics::World& world, const BeforeTick& beforeTick);

        struct Record {
            uint64_t tick = 0;
            bool simulated = false;
            physics::Input input;
            physics::Attributes attributes;
            GameSession::MovementAttributeState movementAttribute;
            std::array<bool, 4> attributePresence{};
            std::vector<GameSession::AttributeUpdate> attributeUpdates;
            std::vector<GameSession::EffectState> effects;
            std::vector<GameSession::EffectUpdate> effectUpdates;
            float yaw = 0;
            physics::State before;
            physics::State after;
            std::optional<std::array<double, 3>> motion;
            std::optional<GameSession::ServerMotion> teleport;

            float freeze = 0;
            bool freezeRising = false;
        };
        std::deque<Record> history;
        std::deque<GameSession::MotionUpdate> futureMotion;
        std::deque<GameSession::ServerMotion> futureTeleports;
        std::vector<physics::bds::MovementEffect> futureMovementEffects;
        std::vector<GameSession::EffectUpdate> futureEffectUpdates;
        std::vector<GameSession::AttributeUpdate> futureAttributeUpdates;
        std::optional<uint64_t> teleportMotionBoundary;
        std::optional<int> replayDimension;
        PlayerCorrectionOffset correctionOffset;

        const BlockLibrary* blocksPtr = nullptr;
        int correctionReplays = 0;
        entt::registry actors;
        const entt::entity self = movement::spawn(actors, movement::MovingPlayer{});
        physics::State& state = actors.get<physics::State>(self);
        physics::State& previous = actors.get<movement::PreviousState>(self).state;
        Equipment& equipment = actors.emplace<Equipment>(self);
        const movement::MovementSystems* systems = &movement::bedrockMovement;
        EquipmentSnapshot<GameSession::ItemStackInfo> received;
        bool initialised = false;
        uint64_t worldSeen = 0;
        double accumulator = 0.0;
        WalkBob walkBob;
        uint64_t tickCounter = 0;
        uint64_t teleportSerial = 0;
        uint32_t jumpSerial = 0;
        double travelDistance = 0.0;
        double tickTravelDistance = 0.0;

        struct PlacementProbe {
            bool active = false;
            double x = 0, y = 0, z = 0;
            uint64_t tick = 0;
        } placement;
        TickObserver tickObserver;

        PlayerFov fov;
        bool fovEffectsEnabled = true, fovBow = false, fovScope = false;
        uint32_t abilitiesSeq = 0;
        bool tooHungryToSprint = false;
        std::optional<float> forcedYaw;
        std::optional<float> forcedPitch;
        bool resetControlPitch = false;
        std::optional<std::array<float, 3>> cameraView;
        bool sprintToggle = false, sneakToggle = false, sprintLatch = false, sneakLatch = false;
        bool jumpHeld = false;
        bool rideLock = false;
        bool itemSlow = false;
        float itemSlowModifier = 0.35f;
        uint64_t itemSlowUntil = 0;
        double rideX = 0, rideY = 0, rideZ = 0;

        bool rideSeatKnown = false;
        struct BoatRecord {
            uint64_t tick = 0;
            physics::vehicle::BoatInput input;
            physics::vehicle::Boat after;
        };
        std::deque<BoatRecord> boatHistory;
        physics::vehicle::Boat boat;
        bool boatActive = false;
        physics::java1122::BoatState javaBoat;
        physics::java1201::BoatMotion javaBoatMotion;
        uint64_t javaBoatRuntime = 0, javaBoatSpawn = 0;
        uint32_t javaBoatCorrection = 0;
        int64_t boatUid = 0;
        uint64_t boatRuntime = 0;
        struct HorseRecord {
            uint64_t tick = 0;
            physics::vehicle::HorseInput input;
            physics::vehicle::Horse after;
        };
        std::deque<HorseRecord> horseHistory;
        physics::vehicle::Horse horse;
        bool horseActive = false;
        int64_t horseUid = 0;
        uint64_t horseRuntime = 0;
        float eyeOffset = static_cast<float>(physics::kStandEye);
        float eyeDrop = 0.0f, eyeDropPrevious = 0.0f;
        uint64_t itemUseStart = 0;

        int sprintTapTicks = 0;
        int javaSprintTicks = 0;

        bool prevSneakInput = false, prevForwardHigh = false;

        float& freezeStrength = actors.get<movement::Freezing>(self).strength;
        void SyncFreeze(GameSession& session);
    };
}
