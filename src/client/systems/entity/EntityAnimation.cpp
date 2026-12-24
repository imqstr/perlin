#include "client/systems/entity/EntityView.hpp"
#include "client/systems/entity/AnimationRules.hpp"
#include "client/systems/entity/EntityHost.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/entity/GeometryPolicy.hpp"
#include <string_view>
#include "client/systems/entity/HeldUse.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/entity/NametagGlyphMesh.hpp"
#include "client/systems/actor/ClassicVisuals.hpp"
#include "client/systems/text/FontTexture.hpp"
#include "client/systems/entity/EntityColor.hpp"
#include "world/level/block/Blocks.hpp"
#include "client/systems/entity/CapeGeometry.hpp"
#include "client/systems/entity/CapePhysics.hpp"

#include <cstdio>
#include "client/systems/diagnostics/ProfileSettings.hpp"
#include "util/Paths.hpp"
#include "util/SimClock.hpp"
#include "client/systems/entity/EntityQuery.hpp"
#include "client/systems/actor/EntityScale.hpp"
#include "client/systems/entity/JavaAnimation.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "client/systems/sprites/ItemData.hpp"
#include "client/systems/sprites/Glint.hpp"

#include "client/systems/sprites/UiAssets.hpp"
#include "client/systems/text/FormatCodes.hpp"
#include "client/systems/text/McFont.hpp"

#include <chrono>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <unordered_set>
#include <deque>
#include <cmath>
#include <ranges>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include "util/Log.hpp"
#include "client/systems/resources/Brand.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/sprites/ClientBadge.hpp"
#include "util/Strings.hpp"
#include "util/Angles.hpp"

namespace perlin::entity {
    using namespace std::string_view_literals;
    using attachable::Animation;
    using attachable::Pose;
    using molang::Value;

    namespace {
        constexpr int kDeathPoofEvent = 2007;
    }
    void EntityRenderer::View::ServerController::Transition(std::shared_ptr<const ServerAnimation> next,
                                                            double now) {
        outgoing =
            current.request && current.request->blendOutTime > 0.0f ? std::move(current) : ServerPlayback{};
        current = {std::move(next), now};
        changed = now;
    }
    bool EntityHost::Query(const std::string& name, const molang::Args& args, Value& out) {
        return EvalEntityQuery(*this, name, args, out);
    }

    bool EntityHost::QueryFast(molang::QueryCode code, const std::string& name, const molang::Args& args,
                               Value& out) {
        return EvalEntityQueryFast(*this, code, name, args, out);
    }

    bool EntityHost::Volatile(const std::string& name) const {
        return name == "anim_time"sv || name == "all_animations_finished"sv ||
               name == "any_animation_finished"sv;
    }

    bool EntityHost::Context(const std::string& name, Value& out) {
        if (name == "is_first_person"sv) {
            out = Value::Num(firstPerson ? 1 : 0);
            return true;
        }
        if (name == "player_offhand_arm_height"sv) {
            out = Value::Num(offArmHeight);
            return true;
        }
        return false;
    }
    void EntityRenderer::TickPlayerBody(const Entity& e, View& v, float dt, float prevYaw, PlayerLook look) {
        if (v.fp && v.bodyTickAt == v.now)
            return;
        if (v.bodyTickAt >= 0.0 && v.now - v.bodyTickAt > 0.5)
            v.body.Reset(v.pos.x, v.pos.z, v.headYaw);
        v.bodyTickAt = v.now;
        const java::BodyModel& model =
            look == PlayerLook::Java ? java::kClassicPlayerBody : java::kPlayerBody;
        float body = v.body.Frame(model, v.pos.x, v.pos.z, v.headYaw, dt, v.attackTime > 0.0f,
                                  e.Has(flag::Riding), v.yaw);
        if (!e.Has(flag::Riding)) {
            // the body is ticked at 20 Hz but the head follows every frame: during a fast spin the sampled body
            // can trail far past the per-tick limit and then snap back, so the drawn body keeps that limit too
            body = v.headYaw - std::clamp(math::WrapDegrees(v.headYaw - body), -model.limit, model.limit);
        }
        if (v.fp)
            return;
        v.yaw = body;
        v.yawSpeed = math::WrapDegrees(v.yaw - prevYaw) / std::max(dt, 0.001f);
    }

    void EntityRenderer::Track(const Entity& e, View& v, const FrameIn& in) {
        if (AdvanceView(e, v, in) && particleRequests.size() < 256)
            particleRequests.push_back({{}, v.pos + glm::dvec3(0.0, 0.5, 0.0), {}, kDeathPoofEvent});
    }

    // Isolated to one view. Effects, input callbacks and draws stay in actor order.
    bool EntityRenderer::AdvanceView(const Entity& e, View& v, const FrameIn& in) const {
        const float dt = std::clamp(in.dt, in.replay ? 0.0f : 0.001f, 0.25f);
        v.dt = dt;
        if (v.init && (in.time < v.now || in.time - v.now > 0.25)) {
            v.init = false;
            v.headTicks.reset();
            v.bodyTickAt = -1.0;
            v.body.Reset(e.pos.x, e.pos.z, e.headYaw);
        }
        v.now = in.time;
        const bool fresh = !v.init;
        if (fresh) {
            v.init = true;
            v.traits = TraitsOf(e.type);
            v.pos = v.lastPos = e.pos;
            v.yaw = e.yaw;
            v.headYaw = e.headYaw;
            v.pitch = e.pitch;
            v.born = in.time;
            v.hurtSerial = e.hurtSerial;
            v.swingSerial = e.swingSerial;
            v.remotePlayerSwing = {};
            v.glideTime = 0.0f;
            v.glideVelocity = glm::vec3(0);
            v.elytra = {};
            v.swimBlend = {};
            v.swimTime = 0.0f;
        }
        const AnimationRules& rules = animations.For(e);
        const PlayerLook look = animations.thirdPerson;
        const bool buffered = !e.isSelf;
        const double follow = e.isSelf ? 1.0 : 1.0 - std::exp(-static_cast<double>(dt) / 0.06);
        v.lastPos = v.pos;
        const float prevYaw = v.yaw;
        glm::dvec3 d = e.pos - v.pos;
        if (buffered) {

            const double a = std::clamp(static_cast<double>(in.partialTick), 0.0, 1.0);
            v.pos = e.InterpolatedPosition(a);
            const auto mix = [&](float from, float to) {
                return from + math::WrapDegrees(to - from) * static_cast<float>(a);
            };
            v.yaw = mix(e.prevYaw, e.yaw);
            v.headYaw = mix(e.prevHeadYaw, e.headYaw);
            v.pitch = mix(e.prevPitch, e.pitch);
            if (dt > 0.0f)
                v.yawSpeed = math::WrapDegrees(v.yaw - prevYaw) / dt;
        } else {
            v.pos = glm::length(d) > 24.0 ? e.pos : v.pos + d * follow;
            const auto turn = [&](float cur, float target) {
                return cur + math::WrapDegrees(target - cur) * static_cast<float>(follow);
            };
            v.yaw = turn(v.yaw, e.yaw);
            if (dt > 0.0f)
                v.yawSpeed = math::WrapDegrees(v.yaw - prevYaw) / dt;
            v.headYaw = turn(v.headYaw, e.headYaw);
            if (e.isSelf && e.isPlayer && look == PlayerLook::Java && !in.replay) {
                if (!v.headTicks)
                    v.headTicks = java::HeadTicks{e.headYaw, e.headYaw};
                v.headYaw = v.headTicks->Advance(e.headYaw, dt);
            } else {
                v.headTicks.reset();
            }
            v.pitch = v.pitch + math::WrapDegrees(e.pitch - v.pitch) * static_cast<float>(follow);
        }
        if (v.traits.projectile) {
            rules.aimProjectile(e, in.partialTick, v.flightAngles);
            if (v.flightAngles) {
                v.yaw = v.flightAngles->x;
                v.pitch = v.flightAngles->y;
            }
            v.headYaw = v.yaw;
            v.yawSpeed = 0.0f;
        }

        const bool bedrockPlayer = e.isPlayer && !rules.java;
        const bool nativeBedrockPlayer = bedrockPlayer && look == PlayerLook::Bedrock;
        const bool rider = e.Has(flag::Riding) || e.vehicleUid != 0;
        const bool nativeBody = nativeBedrockPlayer && !rider;
        if (fresh && nativeBedrockPlayer) {
            // A player that comes into view already lies in the water or in the air.
            v.swimBlend.Reset(e);
            v.glideTime = e.Has(flag::Gliding) ? 0.5f : 0.0f;
        }
        const float facing = v.yaw;
        if (e.isPlayer && !nativeBedrockPlayer)
            TickPlayerBody(e, v, dt, prevYaw, look);

        const glm::dvec3 step = v.pos - v.lastPos;
        const float horizontal = static_cast<float>(std::sqrt(step.x * step.x + step.z * step.z));
        if (dt > 0.0f) {
            v.walkDistance += bedrock::WalkStep(horizontal, e.onGround, e.Has(flag::Sneaking)) *
                              bedrock::kWalkDistanceScale;
            v.groundSpeed = horizontal / dt;
            v.verticalSpeed = static_cast<float>(step.y) / dt;
        }
        if (e.Has(flag::Gliding)) {
            if (e.isSelf && !in.replay) {
                v.glideVelocity = glm::vec3(e.vel);
            } else if (dt > 0.0f) {
                const glm::dvec3 perTick = e.ticked && !in.replay ? e.pos - e.prevPos : step / (dt * 20.0);
                v.glideVelocity = glm::dot(perTick, perTick) <= 64.0 ? glm::vec3(perTick) : glm::vec3(0);
            }
        } else {
            v.glideVelocity = glm::vec3(0);
        }
        const bool remotePlayer = e.isPlayer && !e.isSelf;
        const bool newSwing = e.swingSerial != v.swingSerial;
        const auto swingTicks = [&](bool offhand) {
            if (!nativeBedrockPlayer)
                return 6;
            const auto now = SimClock::Now();
            const int fast = std::max(e.swingHaste.AmplifierAt(now), e.swingConduit.AmplifierAt(now));
            return hand::ModifiedSwingTicks(perlin::bedrock::BaseSwingTicks(offhand ? e.offHand : e.mainHand),
                                            fast, e.swingFatigue.AmplifierAt(now));
        };
        if (remotePlayer && newSwing) {
            bool offhand = false;
            if (nativeBedrockPlayer) {
                offhand = e.swingOffhand.value_or(rules.offhandParity && EmptyHand(e.mainHand) &&
                                                  perlin::bedrock::FindSpear(e.offHand));
                v.remotePlayerSwing.duration = swingTicks(v.remotePlayerSwing.offhand);
            }
            v.remotePlayerSwing.Start(offhand);
        }
        {
            if (fresh) {
                v.tickPos = v.tickPosPrev = v.pos;
                v.cloak = v.cloakPrev = v.pos;
                v.bedrockWalk.Reset(e.jumpSerial);
                v.walkSamplePos = v.pos;
                v.lastFacing = v.bodyYaw = v.previousBodyYaw = facing;
            }
            v.limbAcc += dt;
            int ticks = 0;
            while (v.limbAcc >= 0.05 && ticks < 8) {
                v.limbAcc -= 0.05;
                ticks++;
                if (bedrockPlayer || !e.isPlayer)
                    v.swimBlend.Tick(e);
                if (remotePlayer)
                    v.remotePlayerSwing.Tick(swingTicks(v.remotePlayerSwing.offhand));
                v.tickPosPrev = v.tickPos;
                v.tickPos = v.pos;
                if (bedrockPlayer && dt > 0) {
                    const double fraction = std::clamp(1.0 - v.limbAcc / dt, 0.0, 1.0);
                    const auto position = glm::mix(v.lastPos, v.pos, fraction);
                    const auto step =
                        glm::vec2(position.x - v.walkSamplePos.x, position.z - v.walkSamplePos.z);
                    const float horizontal = glm::length(step);
                    const float tickFacing = java::Turn(v.lastFacing, facing, static_cast<float>(fraction));
                    v.previousBodyYaw = v.bodyYaw;
                    if (horizontal <= 8.0f) {
                        const bool swinging = e.isSelf ? in.ownAttackTime > 0 : v.remotePlayerSwing.anim > 0;
                        v.bodyYaw = rider ? tickFacing
                                          : bedrock::PlayerBodyYaw(v.bodyYaw, tickFacing, step, swinging);
                        const float turn = math::WrapDegrees(v.bodyYaw - v.previousBodyYaw);
                        v.bedrockWalk.Tick(e, horizontal, turn,
                                           v.hurtTimer > 0 || e.hurtSerial != v.hurtSerial);
                    } else {
                        v.bedrockWalk.Reset(e.jumpSerial);
                        v.bodyYaw = v.previousBodyYaw = tickFacing;
                    }
                    v.walkSamplePos = position;
                }
                const glm::dvec3 moved = v.tickPos - v.tickPosPrev;
                const float dist = static_cast<float>(std::sqrt(moved.x * moved.x + moved.z * moved.z));
                if (dist > 8.0f) {
                    v.tickPosPrev = v.tickPos;
                    v.limbSpd = v.limbSpdPrev = 0.0f;
                    v.cloak = v.cloakPrev = v.tickPos;
                    v.cape.Reset();
                    continue;
                }
                v.limbSpdPrev = v.limbSpd;
                v.limbPosPrev = v.limbPos;
                v.limbSpd += (std::min(dist * 4.0f, 1.0f) - v.limbSpd) * 0.4f;
                v.limbPos += v.limbSpd;
                const bool onGround = std::fabs(moved.y) < 0.02;
                v.bobPrev = v.bob;
                v.bob += ((onGround ? std::min(0.1f, dist) : 0.0f) - v.bob) * 0.4f;
                v.walkDistPrev = v.walkDist;
                v.walkDist += dist * 0.6f;
                v.cloakPrev = v.cloak;
                const glm::dvec3 off = v.tickPos - v.cloak;
                if (std::fabs(off.x) > 10.0 || std::fabs(off.y) > 10.0 || std::fabs(off.z) > 10.0)
                    v.cloak = v.cloakPrev = v.tickPos;
                else
                    v.cloak += off * 0.25;
                if (e.isPlayer) {
                    CapeTick ct;
                    ct.cloakX = static_cast<float>(v.cloak.x - v.tickPos.x);
                    ct.cloakZ = static_cast<float>(v.cloak.z - v.tickPos.z);
                    ct.bodyYaw = nativeBody ? v.bodyYaw : v.yaw;
                    ct.yaw = v.headYaw;
                    ct.moveX = static_cast<float>(moved.x);
                    ct.moveY = static_cast<float>(moved.y);
                    ct.moveZ = static_cast<float>(moved.z);
                    ct.crouching = e.Has(flag::Sneaking);
                    v.cape.Tick(ct);
                }
            }
            if (ticks > 1 || v.limbAcc > 0.25) {
                v.limbPosPrev = v.limbPos;
                v.limbSpdPrev = v.limbSpd;
                v.cloakPrev = v.cloak;
                v.tickPosPrev = v.tickPos;
                v.bobPrev = v.bob;
                v.walkDistPrev = v.walkDist;
            }
            v.limbAcc = std::min(v.limbAcc, 0.05);
            const float p = static_cast<float>(v.limbAcc / 0.05);
            v.lastFacing = facing;
            if (nativeBody && !v.fp) {
                v.yaw = java::Turn(v.previousBodyYaw, v.bodyYaw, p);
                if (dt > 0)
                    v.yawSpeed = math::WrapDegrees(v.yaw - prevYaw) / dt;
            }
            v.limbAmount = v.limbSpdPrev + (v.limbSpd - v.limbSpdPrev) * p;
            v.limbSwing = v.limbPosPrev + (v.limbPos - v.limbPosPrev) * p;
            const double pd = static_cast<double>(p);
            const glm::dvec3 cl = v.cloakPrev + (v.cloak - v.cloakPrev) * pd;
            const glm::dvec3 ps = v.tickPosPrev + (v.tickPos - v.tickPosPrev) * pd;
            v.capeFlap = nativeBedrockPlayer ? bedrock::CapeFlapAmount(glm::vec3(cl - ps), v.yaw)
                                             : std::clamp(v.groundSpeed / 7.0f, 0.0f, 1.0f) * 0.25f;
            const double dx = cl.x - ps.x, dy = cl.y - ps.y, dz = cl.z - ps.z;
            const float rad = v.yaw * 0.017453292f;
            const double sn = std::sin(rad), cs = std::cos(rad);
            float flap = std::clamp(static_cast<float>(dy) * 10.0f, -6.0f, 32.0f);
            const float lean = std::clamp(static_cast<float>(dx * sn - dz * cs) * 100.0f, 0.0f, 150.0f);
            const float lean2 = std::clamp(static_cast<float>(-dx * cs - dz * sn) * 100.0f, -20.0f, 20.0f);
            const float bob = v.bobPrev + (v.bob - v.bobPrev) * p;
            const float walk = v.walkDistPrev + (v.walkDist - v.walkDistPrev) * p;
            flap += std::sin(walk * 6.0f) * 32.0f * bob;
            v.capeX = 6.0f + lean / 2.0f + flap;
            v.capeZ = lean2 / 2.0f;

            if (e.isPlayer)
                v.cape.Sample(p, in.capePhysics == 2, walk * 6.0f,
                              in.capePhysics > 0 ? std::clamp(v.groundSpeed / 3.0f, 0.0f, 1.0f) *
                                                       (std::fabs(v.verticalSpeed) < 2.0f ? 1.0f : 0.0f)
                                                 : 0.0f,
                              dt);
        }

        const bool usingItem = e.Has(flag::UsingItem) || e.AimingBow();
        if (!usingItem)
            v.usingSince.reset();
        else if (!v.usingSince)
            v.usingSince = in.time;
        if (newSwing) {
            v.swingSerial = e.swingSerial;
            if (v.attackTime <= 0.0f || v.attackTime >= 0.5f)
                v.attackTime = 0.0001f;
        }
        if (e.isSelf && in.ownAttackTime >= 0.0f)
            v.attackTime = in.ownAttackTime;
        else if (remotePlayer && look == PlayerLook::Bedrock)
            v.attackTime = v.remotePlayerSwing.Progress(static_cast<float>(v.limbAcc / 0.05));
        else if (v.attackTime > 0) {
            const float seconds = 6.0f / 20.0f;
            v.attackTime = v.attackTime + dt / seconds >= 1.0f ? 0.0f : v.attackTime + dt / seconds;
        }
        if (e.hurtSerial != v.hurtSerial) {
            v.hurtSerial = e.hurtSerial;
            v.hurtTimer = 0.5f;
        }
        v.hurtTimer = std::max(0.0f, v.hurtTimer - dt);
        bool deathPoof = false;
        if (e.dying) {
            v.deathFall = look == PlayerLook::Java ? 90.0f : v.traits.bedrockDeathFall;
            v.deathSeconds = v.deathFall == 0.0f ? 10.0f : 1.0f;
            const bool fallen = v.deathTime >= v.deathSeconds;
            v.deathTime = std::min(v.deathTime + dt, v.deathSeconds);
            if (!e.flightFrames) // a dragon dissolves instead of turning red
                v.hurtTimer = 0.5f;
            deathPoof = !fallen && v.deathTime >= v.deathSeconds && !(e.isSelf && in.firstPerson);
        } else
            v.deathTime = 0.0f;
        const auto ease = [&](float& value, bool on, float seconds) {
            const float step = dt / seconds;
            value = on ? std::min(1.0f, value + step) : std::max(0.0f, value - step);
        };
        ease(v.standAmount, e.Has(flag::Rearing), 0.5f);
        ease(v.sitAmount, e.Has(flag::Sitting), 0.3f);
        const float swimAmount =
            nativeBedrockPlayer ? v.swimBlend.Sample(static_cast<float>(v.limbAcc / 0.05)) : v.swimAmount;
        v.swimTime = swimAmount > 0.0f ? v.swimTime + dt : 0.0f;
        ease(v.swimAmount, e.Has(flag::Swimming), 0.4f);
        ease(v.lieAmount, e.Has(flag::LayingDown), 0.4f);
        v.glideTime = e.Has(flag::Gliding) ? v.glideTime + dt : 0.0f;
        ease(v.swellAmount, e.Has(flag::Ignited), 1.5f);
        return deathPoof;
    }

    bool EntityRenderer::RunAnimations(const Entity& e, View& v, const ClientEntityDef& def, Pose& pose,
                                       const attachable::Geometry* bindGeometry, bool nativePlayer) {
        const PlayerLook look = v.fp ? animations.firstPerson : animations.thirdPerson;
        if (nativePlayer) {
            v.ctrl.clear();
            v.ctrlTop.clear();
            if (look == PlayerLook::Bedrock || e.serverAnimations.empty()) {
                v.animStart.clear();
                v.serverControllers.clear();
                return false;
            }
        }
        const bool classic = look == PlayerLook::Java;
        const auto findAnimation = [&](const std::string& id) {
            return assets.animations.Find(id, classic ? &assets.javaAnimationOverrides : nullptr);
        };
        if (v.animRoutesDef != &def || v.animRoutesClassic != classic) {
            v.animRoutes.clear();
            v.ctrlTop.clear();
            v.animRoutesDef = &def;
            v.animRoutesClassic = classic;
        }
        const auto routeOf = [&](const std::string& shortName) -> const View::AnimRoute& {
            auto [it, inserted] = v.animRoutes.try_emplace(&shortName);
            if (inserted) {
                if (const auto found = def.animations.find(shortName); found != def.animations.end()) {
                    it->second.id = &found->second;
                    it->second.controller = assets.animations.FindController(found->second);
                    it->second.animation = findAnimation(found->second);
                }
            }
            return it->second;
        };
        const attachable::BindLookup restRotation = attachable::RestRotationLookup(bindGeometry);
        const attachable::BindLookup defaultTranslation = attachable::DefaultTranslationLookup(bindGeometry);
        molang::Scope& scope = v.scope;
        const double now = v.now;
        const uint32_t epoch = ++v.animEpoch;
        const auto activate = [&](const std::string& key, const Animation& clip) -> View::AnimStamp& {
            auto it = v.animStart.find(key);
            if (it == v.animStart.end()) {
                const double delay = clip.startDelay ? std::max(clip.startDelay->Number(scope), 0.0) : 0.0;
                it = v.animStart.emplace(key, View::AnimStamp{{now + delay}, epoch}).first;
            }
            it->second.seen = epoch;
            return it->second;
        };
        EntityHost* host = static_cast<EntityHost*>(scope.host);

        const auto fire = [&](const attachable::ParticleCue& cue) {
            const auto fx = def.particleEffects.find(str::Lower(cue.effect));
            if (fx == def.particleEffects.end() || v.fp)
                return;
            glm::dvec3 at = v.pos;
            if (!cue.locator.empty() && bindGeometry)
                if (const auto loc = bindGeometry->locators.find(str::Lower(cue.locator));
                    loc != bindGeometry->locators.end()) {
                    const float scale = e.scale > 0.0f ? e.scale : 1.0f;
                    const glm::vec3 local = loc->second / 16.0f * scale * glm::vec3(1.0f, 1.0f, -1.0f);
                    const float yaw = glm::radians(-v.yaw);
                    const float c = std::cos(yaw), s = std::sin(yaw);
                    at += glm::dvec3(c * local.x + s * local.z, local.y, -s * local.x + c * local.z);
                }
            std::lock_guard lock(sharedMutex);
            if (particleRequests.size() < 256)
                particleRequests.push_back({fx->second, at, cue.preScript});
        };

        std::function<void(const std::string&, float, int, const std::string&)> run;
        std::function<void(const std::string&, float, int, const std::string&, const View::AnimRoute*)> runId;
        run = [&](const std::string& shortName, float weight, int depth, const std::string& path) {
            if (weight == 0.0f || depth > 4)
                return;
            const View::AnimRoute& route = routeOf(shortName);
            if (!route.id)
                return;
            runId(*route.id, weight, depth, path, &route);
        };
        runId = [&](const std::string& id, float weight, int depth, const std::string& path,
                    const View::AnimRoute* route) {
            if (id == "animation.actor.billboard")
                return;
            if (weight == 0.0f || depth > 4)
                return;
            // Keys are built in a reused buffer; map references stay valid.
            thread_local std::string scratchKey;
            if (const auto* controller = route ? route->controller : assets.animations.FindController(id)) {
                attachable::StateTimeGuard restore{scope};
                attachable::ControllerPlayback* playback = nullptr;
                if (route && path.empty()) {
                    auto [top, fresh] = v.ctrlTop.try_emplace(route->id, nullptr);
                    if (fresh)
                        top->second = &v.ctrl[id];
                    playback = top->second;
                } else {
                    scratchKey.assign(path).append(id);
                    playback = &v.ctrl[scratchKey];
                }
                auto& cs = *playback;
                // Per-depth buffers: recursion below never touches this depth's strings.
                thread_local std::array<std::string, 8> stateBuffers, keyBuffers, pathBuffers;
                const size_t slot = static_cast<size_t>(std::clamp(depth, 0, 7));
                std::string& stateBefore = stateBuffers[slot];
                stateBefore.assign(cs.state);
                const bool startedBefore = cs.started;
                attachable::StartController(*controller, scope, cs.state, cs.entered, cs.started, now);
                std::string& key = keyBuffers[slot];
                if (const auto st = controller->states.find(cs.state); st != controller->states.end()) {
                    host->animTime = static_cast<float>(now - cs.entered);
                    {
                        bool all = true, any = false;
                        for (const auto& [animShort, blend] : st->second.animations) {
                            (void)blend;
                            const View::AnimRoute& child = routeOf(animShort);
                            const Animation* ca = child.animation;
                            if (!ca) {
                                all = false;
                                continue;
                            }
                            key.assign(path).append(id).append("/").append(cs.state).append("/").append(
                                *child.id);
                            const auto startIt = v.animStart.find(key);
                            const bool done = startIt != v.animStart.end() && startIt->second.clock.finished;
                            all = all && done;
                            any = any || done;
                        }
                        host->allFinished = all && !st->second.animations.empty();
                        host->anyFinished = any;
                    }
                    cs.Advance(*controller, scope, now);
                }
                const auto st = controller->states.find(cs.state);
                if (st == controller->states.end())
                    return;

                if (!startedBefore || cs.state != stateBefore)
                    for (const attachable::ParticleCue& cue : st->second.particles)
                        fire(cue);
                cs.BeginPose(st->second, pose);
                std::string& childPath = pathBuffers[slot];
                childPath.assign(path).append(id).append("/").append(cs.state).append("/");
                for (const auto& [animShort, blend] : st->second.animations) {
                    const float w = blend ? static_cast<float>(blend->Number(scope)) : 1.0f;
                    run(animShort, w * weight, depth + 1, childPath);
                }
                cs.FinishPose(st->second, pose);
                return;
            }
            const Animation* a = route ? route->animation : findAnimation(id);
            if (!a)
                return;
            scratchKey.assign(path).append(id);
            auto& stamp = activate(scratchKey, *a);
            if (now < stamp.clock.start)
                return;
            const double since = stamp.clock.Update(*a, scope, now, host->animTime);
            if (!a->particles.empty()) {
                const double prev = stamp.last;
                for (const auto& [time, cue] : a->particles) {
                    const bool passed = prev < 0.0      ? time <= since
                                        : since >= prev ? time > prev && time <= since
                                                        : time > prev || time <= since;
                    if (passed)
                        fire(cue);
                }
                stamp.last = since;
            }
            attachable::Apply(*a, scope, static_cast<float>(since), weight, pose, restRotation,
                              defaultTranslation);
        };
        // A plugin can select the Bedrock base pose independently of the built-in mode.
        if (!nativePlayer) {
            for (const auto& entry : def.animate) {
                const float w = entry.weight ? static_cast<float>(entry.weight->Number(scope)) : 1.0f;
                if (entry.name.starts_with("ctrl:")) {
                    if (const auto c = def.controllers.find(entry.name.substr(5)); c != def.controllers.end())
                        runId(c->second, w, 0, "", nullptr);
                } else {
                    run(entry.name, w, 0, "");
                }
            }
        }
        const auto resolveClip = [&](const std::string& name) -> const std::string& {
            if (const auto alias = def.animations.find(name); alias != def.animations.end())
                return alias->second;
            return name;
        };
        const auto applyServerClip = [&](const View::ServerPlayback& playback, float weight) {
            attachable::StateTimeGuard restore{scope};
            scope.stateTime = std::max(0.0, now - playback.started);
            const auto& id = resolveClip(playback.request->animation);
            const std::string path =
                "server/" + std::to_string(reinterpret_cast<uintptr_t>(playback.request.get())) + "/";
            auto& stamp = v.animStart[path + id];
            if (stamp.clock.start != playback.started)
                stamp = {{playback.started}, epoch};
            runId(id, weight, 0, path, nullptr);
            return stamp.clock.sample;
        };

        if (v.serverAnimationOwner != e.uniqueId) {
            v.serverControllers.clear();
            v.serverAnimationOwner = e.uniqueId;
        }
        bool serverPosed = false;
        for (const auto& request : std::views::reverse(e.serverAnimations)) {
            const auto* clip = findAnimation(resolveClip(request->animation));
            if (!clip)
                continue;
            auto& controller = v.serverControllers[request->controller];
            if (controller.seen == epoch)
                continue;
            controller.seen = epoch;
            if (controller.latest != request) {
                controller.latest = request;
                controller.evaluatedAt = -1;
                controller.Transition(request, now);
            }

            float amount = 1.0f;
            if (controller.outgoing.request) {
                amount = static_cast<float>(std::clamp(
                    (now - controller.changed) / controller.outgoing.request->blendOutTime, 0.0, 1.0));
                if (amount < 1.0f) {
                    applyServerClip(controller.outgoing, 1.0f - amount);
                    serverPosed = true;
                } else {
                    controller.outgoing = {};
                }
            }

            const auto current = controller.current.request;
            if (!current)
                continue;
            clip = findAnimation(resolveClip(current->animation));
            if (!clip)
                continue;
            const double elapsed = now - controller.current.started;
            attachable::StateTimeGuard restore{scope};
            scope.stateTime = std::max(0.0, elapsed);
            bool finished =
                !clip->animTimeUpdate && clip->loop != Animation::Loop::Yes && elapsed >= clip->length;
            host->animTime = static_cast<float>(elapsed);
            host->allFinished = host->anyFinished = finished;
            if (amount > 0.0f) {
                const double sample = applyServerClip(controller.current, amount);
                if (clip->animTimeUpdate) {
                    finished = clip->loop != Animation::Loop::Yes && sample >= clip->length;
                    host->allFinished = host->anyFinished = finished;
                }
                serverPosed = true;
            }

            // The local view can be evaluated again for first-person rendering in the same frame.
            if (controller.evaluatedAt == now)
                continue;
            controller.evaluatedAt = now;
            const bool stop = current->stop ? current->stop->Eval(scope).Truthy()
                                            : finished && clip->loop == Animation::Loop::No;
            if (!stop)
                continue;
            const auto next = std::ranges::find_if(e.serverAnimations, [&](const auto& candidate) {
                return candidate->controller == current->controller &&
                       candidate->animation == current->nextState &&
                       findAnimation(resolveClip(candidate->animation));
            });
            controller.Transition(next == e.serverAnimations.end() ? nullptr : *next, now);
        }
        std::erase_if(v.serverControllers, [epoch](const auto& entry) {
            return entry.second.seen != epoch;
        });
        for (auto it = v.animStart.begin(); it != v.animStart.end();)
            it = it->second.seen == epoch ? std::next(it) : v.animStart.erase(it);
        return serverPosed;
    }

}
