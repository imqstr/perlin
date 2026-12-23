#include "world/movement/java/1.8.9/Physics.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include "client/systems/model/ActorRegistry.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "client/systems/model/system/ActorTick.hpp"
#include "client/systems/model/system/DroppedItemSystem.hpp"
#include "client/systems/model/system/FallingSystem.hpp"
#include "client/systems/model/system/ProjectileSystem.hpp"
#include "client/systems/model/ProjectileMotion.hpp"
#include "util/Angles.hpp"
#include "util/SimClock.hpp"

#include <optional>

#include "client/systems/model/EntityMotion.hpp"
namespace perlin::entity {
    namespace motion {
        float SignedPitch(float degrees) {
            if (!std::isfinite(degrees))
                return 0.0f;
            return std::clamp(math::WrapDegrees(degrees), -90.0f, 90.0f);
        }

        glm::dvec3 BedrockPlayerSeat(glm::dvec3 vehiclePos, float vehicleYaw,
                                     const std::array<float, 3>& offset) {
            const auto [x, y, z] = offset;
            const double yaw = glm::radians(static_cast<double>(vehicleYaw));
            const double cosine = std::cos(yaw), sine = std::sin(yaw);
            // The wire seat locates the player's eye. Perlin's model origin is at the feet.
            return vehiclePos + glm::dvec3(x * cosine - z * sine, y - kPlayerEye, x * sine + z * cosine);
        }

        static void placeNow(Entity& e, const Entity::Lerp& to) {
            e.pos = e.prevPos = to.pos;
            e.pitch = e.prevPitch = to.pitch;
            e.yaw = e.prevYaw = to.yaw;
            e.headYaw = e.prevHeadYaw = to.headYaw;
            e.lerp.steps = 0;
            e.hasQueued = false;
        }

        static void lerpTo(Entity& e, const Entity::Lerp& to) {
            if (!to.forceCompletion && e.lerp.forceCompletion && e.lerp.steps != 0) {
                e.queued = to;
                e.hasQueued = true;
                return;
            }
            e.lerp = to;
        }

        static void receive(entt::registry& world, Actor& e, const glm::dvec3& next, float pitch, float yaw,
                            float headYaw, EntityTracker::MoveKind kind, uint64_t ticks, bool forceCompletion,
                            bool onGround) {
            if (e.isPlayer && !e.javaEdition) {
                // Some servers send only movement for sprint jumps. Compare wire positions
                // before interpolation, so a delayed render frame cannot hide a landing.
                if (onGround || kind != EntityTracker::MoveKind::Lerp || e.vehicleUid ||
                    e.Has(flag::Riding | flag::Swimming | flag::Gliding | flag::SpinAttack))
                    e.jumpGait = false;
                else if (e.onGround) {
                    const double rise = next.y - (e.haveNet ? e.netPos.y : e.pos.y);
                    e.jumpGait = e.Has(flag::Sprinting) && rise > 0.025 && rise <= 1.5;
                }
            }
            e.haveNet = true;
            e.netPos = next;
            e.netPitch = pitch;
            e.netYaw = yaw;
            e.netHeadYaw = headYaw;
            const Entity::Lerp to{next,
                                  pitch,
                                  yaw,
                                  headYaw,
                                  ticks >= 4 ? static_cast<int>(std::min<uint64_t>(ticks, 1000)) : 3,
                                  forceCompletion};
            const glm::dvec3 jump = next - e.pos;
            const bool restart = kind == EntityTracker::MoveKind::Place ||
                                 (kind == EntityTracker::MoveKind::Teleport && glm::dot(jump, jump) >= 0.25);
            auto* falling = world.try_get<Falling>(e.handle);
            auto* projectile = world.try_get<Projectile>(e.handle);
            if (!restart && e.ticked && (falling || projectile)) {
                if (falling)
                    receiveFalling(e, *falling, next, onGround);
                else
                    receiveProjectile(e, *projectile, next, onGround);
                e.pitch = pitch;
                e.yaw = yaw;
                e.headYaw = headYaw;
                return;
            }
            if (restart || !e.ticked) {
                if (projectile)
                    placeProjectile(e, *projectile, next, onGround, restart);
                if (falling)
                    placeFalling(e, *falling, next, onGround);
                motion::placeNow(e, to);
            } else
                motion::lerpTo(e, to);
        }
    }

    void EntityTracker::Move(uint64_t rid, glm::dvec3 pos, float pitch, float yaw, float headYaw,
                             bool onGround, MoveKind kind, uint64_t ticks, bool forceCompletion) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        Actor& e = it->second;
        if (auto* item = actors->world.try_get<DroppedItem>(e.handle)) {
            receiveDroppedItem(e, *item, pos, onGround);
            return;
        }
        const glm::dvec3 next = e.isPlayer ? glm::dvec3(pos.x, pos.y - kPlayerEye, pos.z) : pos;
        if (e.dying && e.isPlayer && glm::dot(next - e.pos, next - e.pos) > 2.25)
            e.dying = false;
        motion::receive(actors->world, e, next, motion::SignedPitch(pitch), yaw, headYaw, kind, ticks,
                        forceCompletion, onGround);
        e.onGround = onGround;
        actors->settleTnt(e);
        e.moveSerial++;
    }

    void EntityTracker::MoveJava(uint64_t rid, glm::dvec3 position, bool relative, bool hasPosition,
                                 std::optional<float> yaw, std::optional<float> pitch, bool onGround) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        auto& e = it->second;
        const auto base = e.haveNet ? e.netPos : e.pos;
        const auto next = hasPosition ? (relative ? base + position : position) : base;
        const float nextYaw = yaw.value_or(e.haveNet ? e.netYaw : e.yaw);
        const float nextPitch = motion::SignedPitch(pitch.value_or(e.haveNet ? e.netPitch : e.pitch));
        const float head = e.haveNet ? e.netHeadYaw : e.headYaw;
        if (auto* item = actors->world.try_get<DroppedItem>(e.handle)) {
            e.haveNet = true;
            e.netPos = next;
            receiveDroppedItem(e, *item, next, onGround);
            return;
        }
        // A rotation-only packet is not a position correction for a moving projectile.
        auto* projectile = actors->world.try_get<Projectile>(e.handle);
        if (!hasPosition && (projectile || actors->world.all_of<Falling>(e.handle))) {
            e.yaw = e.netYaw = nextYaw;
            e.pitch = e.netPitch = nextPitch;
            e.onGround = onGround;
            if (onGround && projectile) {
                e.projGrounded = true;
                stopProjectile(e, *projectile);
            }
            return;
        }
        motion::receive(actors->world, e, next, nextPitch, nextYaw, head, MoveKind::Lerp, 3, false, onGround);
        e.onGround = onGround;
        ++e.moveSerial;
    }

    void EntityTracker::CorrectJavaVehicle(uint64_t rid, glm::dvec3 pos, float yaw, float pitch) {
        std::lock_guard lock(mutex);
        auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        auto& e = it->second;
        e.pos = e.prevPos = e.netPos = pos;
        e.yaw = e.prevYaw = e.netYaw = yaw;
        e.pitch = e.prevPitch = e.netPitch = pitch;
        e.haveNet = true;
        e.lerp = {};
        e.hasQueued = false;
        ++e.javaVehicleCorrectionSerial;
        ++e.moveSerial;
    }
    void EntityTracker::SetJavaKnockbackResistance(uint64_t rid, double value) {
        std::lock_guard lock(mutex);
        auto it = actors->byRuntime.find(rid);
        if (it != actors->byRuntime.end() && it->second.javaEdition && std::isfinite(value))
            it->second.javaKnockbackResistance = std::clamp(value, 0.0, 1.0);
    }

    bool EntityTracker::PredictJavaImpulse(const Entity& target, glm::dvec3 velocity) {
        if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(velocity.z))
            return false;

        std::lock_guard lock(mutex);
        auto it = actors->byRuntime.find(target.runtimeId);
        if (it == actors->byRuntime.end())
            return false;

        auto& current = it->second;
        if (!current.javaEdition || current.spawnSerial != target.spawnSerial ||
            current.moveSerial != target.moveSerial || current.javaMotionSerial != target.javaMotionSerial ||
            current.vel != target.vel || current.javaKnockbackResistance != target.javaKnockbackResistance)
            return false;

        current.vel = velocity;
        ++current.javaMotionSerial;
        return true;
    }

    bool EntityTracker::PredictJavaVehicle(const Entity& mount, glm::dvec3 pos, glm::dvec3 velocity,
                                           float yaw, float pitch, bool ground,
                                           std::optional<std::array<bool, 2>> paddles) {
        std::lock_guard lock(mutex);
        auto it = actors->byRuntime.find(mount.runtimeId);
        if (it == actors->byRuntime.end() || it->second.spawnSerial != mount.spawnSerial ||
            it->second.javaVehicleCorrectionSerial != mount.javaVehicleCorrectionSerial)
            return false;

        auto& e = it->second;
        if (paddles) {
            e.props.Set("java_left_paddle", (*paddles)[0] ? 1.f : 0.f);
            e.props.Set("java_right_paddle", (*paddles)[1] ? 1.f : 0.f);
        }

        e.pos = pos;
        e.vel = velocity;
        e.yaw = yaw;
        e.pitch = pitch;
        e.onGround = ground;
        e.lerp = {};
        e.hasQueued = false;
        return true;
    }
    void EntityTracker::RotateJavaHead(uint64_t rid, float head) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        auto& e = it->second;
        e.headYaw = e.netHeadYaw = head;
        if (e.lerp.steps)
            e.lerp.headYaw = head;
        if (e.hasQueued)
            e.queued.headYaw = head;
    }

    void EntityTracker::SetJavaPlayerInfo(const std::string& uuid, const std::string& name, int mode) {
        std::lock_guard lock(mutex);
        for (auto& [rid, e] : actors->byRuntime)
            if (e.isPlayer && e.uuid == uuid) {
                e.javaEdition = true;
                if (!name.empty())
                    e.name = name;
                if (mode >= 0)
                    e.spectator = mode == 3;
            }
    }

    void EntityTracker::SetJavaSkinParts(uint64_t rid, uint8_t parts) {
        std::lock_guard lock(mutex);
        if (auto it = actors->byRuntime.find(rid); it != actors->byRuntime.end())
            it->second.javaSkinParts = parts & 0x7f;
    }

    void EntityTracker::MoveDelta(uint64_t rid, const double* x, const double* y, const double* z,
                                  const float* pitch, const float* yaw, const float* headYaw, bool onGround,
                                  bool teleport, uint64_t ticks, bool forceCompletion) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        Actor& e = it->second;
        if (auto* item = actors->world.try_get<DroppedItem>(e.handle)) {
            receiveDroppedItem(e, *item, glm::dvec3(x ? *x : e.pos.x, y ? *y : e.pos.y, z ? *z : e.pos.z),
                               onGround);
            return;
        }
        if (!e.haveNet) {
            e.netPos = e.pos;
            e.netPitch = e.pitch;
            e.netYaw = e.yaw;
            e.netHeadYaw = e.headYaw;
        }
        // Rotation-only deltas must not reset prediction or pull a projectile
        // back to its previous positional sample.
        auto* projectile = actors->world.try_get<Projectile>(e.handle);
        auto* falling = actors->world.try_get<Falling>(e.handle);
        if (!x && !y && !z && (projectile || falling)) {
            if (pitch)
                e.pitch = e.netPitch = motion::SignedPitch(*pitch);
            if (yaw)
                e.yaw = e.netYaw = *yaw;
            if (headYaw)
                e.headYaw = e.netHeadYaw = *headYaw;
            if (onGround && projectile) {
                e.projGrounded = true;
                stopProjectile(e, *projectile);
            }
            if (falling) {
                falling->serverGrounded = onGround;
                if (onGround) {
                    if (!falling->tnt)
                        e.pos.y = e.prevPos.y = e.netPos.y;
                    e.vel.y = falling->correction.y = 0.0;
                }
            }
            e.onGround = onGround;
            actors->settleTnt(e);
            return;
        }
        const bool keepContactY = !y && onGround && falling && falling->tnt;
        const double lastWireY = e.netPos.y;
        const glm::dvec3 next(x ? *x : e.netPos.x,
                              y ? (e.isPlayer ? *y - kPlayerEye : *y) : (keepContactY ? e.pos.y : lastWireY),
                              z ? *z : e.netPos.z);
        motion::receive(actors->world, e, next, pitch ? motion::SignedPitch(*pitch) : e.netPitch,
                        yaw ? *yaw : e.netYaw, headYaw ? *headYaw : e.netHeadYaw,
                        teleport ? MoveKind::Teleport : MoveKind::Lerp, ticks, forceCompletion, onGround);
        if (keepContactY)
            e.netPos.y = lastWireY;
        e.onGround = onGround;
        actors->settleTnt(e);
        e.moveSerial++;
    }

    void EntityTracker::RotateHead(uint64_t rid, float pitch, float headYaw, bool onGround) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;
        Actor& e = it->second;
        e.prevPitch = e.pitch;
        e.prevHeadYaw = e.headYaw;
        e.pitch = e.netPitch = e.lerp.pitch = e.queued.pitch = motion::SignedPitch(pitch);
        e.headYaw = e.netHeadYaw = e.lerp.headYaw = e.queued.headYaw = headYaw;
        e.onGround = onGround;
        e.moveSerial++;
    }

    void EntityTracker::TickInterpolation() {
        std::lock_guard lock(mutex);
        tickActors(actors->world);
    }

    void EntityTracker::SetMotion(uint64_t rid, glm::dvec3 velocity, std::optional<bool> onGround) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end())
            return;

        auto& e = it->second;
        if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(velocity.z) ||
            glm::dot(velocity, velocity) > 4096.0)
            return;
        e.vel = velocity;
        if (e.javaEdition)
            ++e.javaMotionSerial;

        auto& world = actors->world;
        if (onGround)
            e.onGround = *onGround;
        if (auto* falling = world.try_get<Falling>(e.handle)) {
            falling->motionFresh = true;
            if (onGround)
                falling->serverGrounded = *onGround;
            else if (velocity.y > 1e-6)
                falling->serverGrounded = false;
            if (falling->serverGrounded)
                e.vel.y = 0.0;
        }
        if (auto* projectile = world.try_get<Projectile>(e.handle))
            launchProjectile(e, *projectile, onGround.value_or(false));
        if (e.isItem)
            world.get_or_emplace<DroppedItem>(e.handle);
    }

    void EntityTracker::SetFuseLength(uint64_t rid, int ticks) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it != actors->byRuntime.end() && it->second.type == "minecraft:tnt")
            it->second.fuseTicks = std::clamp(ticks, 0, 72000);
    }

    void EntityTracker::ArrowShake(uint64_t rid) {
        std::lock_guard lock(mutex);
        const auto it = actors->byRuntime.find(rid);
        if (it == actors->byRuntime.end() || it->second.type != "minecraft:arrow")
            return;
        auto& e = it->second;
        e.arrowShakeTicks = 7;
        e.arrowStopped = true;
        if (auto* projectile = actors->world.try_get<Projectile>(e.handle)) {
            projectile->motionFresh = false;
            stopProjectile(e, *projectile);
        }
    }

    void EntityTracker::SetItemCollider(ItemCollider hit) {
        std::lock_guard lock(mutex);
        actors->world.ctx().get<BlockCollision>().hits = std::move(hit);
    }

    void EntityTracker::SetPredictionTerrain(motion::Terrain world) {
        std::lock_guard lock(mutex);
        actors->world.ctx().get<BlockCollision>().terrain = std::move(world);
    }
}
