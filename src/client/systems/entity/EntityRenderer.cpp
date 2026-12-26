#include "client/systems/entity/EntityView.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/actor/EntityMotion.hpp"
#include "client/systems/actor/ProjectileMotion.hpp"
#include "client/systems/entity/GeometryPolicy.hpp"
#include "client/systems/entity/MinecartCargo.hpp"
#include <string_view>
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/entity/NametagGlyphMesh.hpp"
#include "client/systems/actor/ClassicVisuals.hpp"
#include "client/systems/text/FontTexture.hpp"
#include "client/systems/entity/EntityColor.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"
#include "client/systems/entity/CapeGeometry.hpp"
#include "client/systems/entity/CapePhysics.hpp"

#include <cstdio>
#include "util/Env.hpp"
#include "util/ThreadPool.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "util/Paths.hpp"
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
#include <atomic>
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

    EntityRenderer::EntityRenderer(ui::UiAssets& uiAssets, ui::McFont& font, BlockRegistry& palette,
                                   ServerPacks& packs, material::Registry& materials)
        : uiAssets(uiAssets), font(font), palette(palette), materials(materials), assets(packs, materials) {}
    EntityRenderer::~EntityRenderer() = default;

    void EntityRenderer::Initialize(RenderContext& r) {
        renderer = &r;
        decoding.Start();
    }

    const ActorLook& EntityRenderer::LookOf(const Entity& e) {
        auto& known = looks[e.javaEdition];
        const auto it = known.find(e.type);
        return it != known.end()
                   ? it->second
                   : known.emplace(e.type, ResolveActorLook(e.type, e.javaEdition)).first->second;
    }

    glm::dvec3 EntityRenderer::SeatPosition(const Entity& v, bool playerRider) {
        return SeatPosition(v, playerRider, v.pos, v.yaw);
    }

    glm::dvec3 EntityRenderer::SeatPosition(const Entity& v, bool playerRider, glm::dvec3 pos, float yaw) {
        float sx = 0, sy = 0, sz = 0;
        if (!assets.Seat(v.type, sx, sy, sz))
            sy = -0.2f;
        const double yawRad = glm::radians(static_cast<double>(yaw));
        const glm::dvec3 forward(-std::sin(yawRad), 0.0, std::cos(yawRad)),
            side(std::cos(yawRad), 0.0, std::sin(yawRad));
        const ActorLook& look = LookOf(v);
        const double lift = look.Vehicle() ? 0.1 : playerRider ? -look.playerSeatDrop : 0.0;
        return pos + side * static_cast<double>(sx) + forward * static_cast<double>(sz) +
               glm::dvec3(0.0, sy + lift, 0.0);
    }

    void EntityRenderer::ResolveSeats(std::vector<Entity>& entities, bool bedrockAnimations) {
        ridden.clear();
        for (const Entity& e : entities)
            if (e.vehicleUid != 0)
                ridden.try_emplace(e.vehicleUid, entities.size());
        // Most frames have no mounted actors. Do not allocate an index in that case.
        if (ridden.empty())
            return;
        // Only index requested vehicles, even when the lobby contains hundreds of actors.
        for (size_t i = 0; i < entities.size(); i++)
            if (auto it = ridden.find(entities[i].uniqueId); it != ridden.end())
                it->second = i;
        const bool nativePlayers = bedrock::UsePlayerPose(false, false, bedrockAnimations);
        for (Entity& e : entities) {
            if (e.vehicleUid == 0)
                continue;
            const auto it = ridden.find(e.vehicleUid);
            if (it == ridden.end() || it->second == entities.size())
                continue;
            Entity& v = entities[it->second];
            v.ridden = true;
            v.riddenByPlayer |= e.isPlayer;
            e.vehicleType = v.type;
            const ActorLook& look = LookOf(e);
            const ActorLook& vehicle = LookOf(v);
            // The server, not the chosen animations, decides where a Bedrock rider sits.
            const bool serverSeated = look.nativeActions;
            const bool playerSeated = serverSeated && e.isPlayer;
            const bool nativeRider = nativePlayers && playerSeated;
            const float mountYaw = nativePlayers ? v.BodyYaw() : v.yaw;
            const float prevMountYaw = nativePlayers ? v.PrevBodyYaw() : v.prevYaw;

            float turn = 0;
            if (e.javaSeat && (vehicle.mount == Mount::Boat || vehicle.mount == Mount::ChestBoat)) {
                const auto rider = physics::java1201::PassengerFor(e.type, e.Has(flag::Baby), e.NoBox());
                const bool chest = vehicle.mount == Mount::ChestBoat;
                const bool bamboo = v.variant == 8;
                const auto seat = *e.javaSeat;
                const auto now =
                    physics::java1201::BoatSeat(v.yaw, chest, bamboo, seat.multiple, seat.first, rider);
                const auto before =
                    physics::java1201::BoatSeat(v.prevYaw, chest, bamboo, seat.multiple, seat.first, rider);
                if (rider.animal && (seat.multiple || chest))
                    turn = e.runtimeId % 2 == 0 ? 90.f : 270.f;

                e.pos = v.pos + glm::dvec3(now[0], now[1], now[2]);
                e.prevPos = v.prevPos + glm::dvec3(before[0], before[1], before[2]);
                e.headYaw = physics::java1201::BoatRiderYaw(e.headYaw, v.yaw) + turn;
                e.prevHeadYaw = physics::java1201::BoatRiderYaw(e.prevHeadYaw, v.prevYaw) + turn;
            } else if (e.javaSeat &&
                       (vehicle.mount == Mount::Minecart || vehicle.mount == Mount::CargoMinecart)) {
                const auto rider = physics::java1201::PassengerFor(e.type, e.Has(flag::Baby), e.NoBox());
                const double height =
                    rider.shulker && vehicle.mount == Mount::Minecart ? 0.1875 : rider.offset;
                e.pos = v.pos + glm::dvec3(0, height, 0);
                e.prevPos = v.prevPos + glm::dvec3(0, height, 0);
            } else if (look.centredOnCarrier && v.isPlayer) {
                // A player acting as a projectile carrier tracks the centre of
                // primed TNT at eye level. DrawWorldBlock expects its feet.
                constexpr double halfHeight = 0.98 / 2.0;
                const glm::dvec3 offset(0, kPlayerEye - halfHeight, 0);
                e.pos = v.pos + offset;
                e.prevPos = v.prevPos + offset;
            } else {
                if (nativeRider)
                    e.riderRootYOffset = bedrock::RiderRootYOffset(v.type);
                if (serverSeated && e.riderSeatOffset) {
                    e.pos =
                        motion::BedrockRiderSeat(v.pos, v.isPlayer, mountYaw, *e.riderSeatOffset, e.isPlayer);
                    e.prevPos = motion::BedrockRiderSeat(v.prevPos, v.isPlayer, prevMountYaw,
                                                         *e.riderSeatOffset, e.isPlayer);
                } else if (!playerSeated) {
                    e.pos = SeatPosition(v, e.isPlayer, v.pos, mountYaw);
                    e.prevPos = SeatPosition(v, e.isPlayer, v.prevPos, prevMountYaw);
                }
                if (playerSeated) {
                    e.yaw = e.riderRotation.BodyYaw(mountYaw, e.headYaw, v.hasMobMotion);
                    e.prevYaw = e.riderRotation.BodyYaw(prevMountYaw, e.prevHeadYaw, v.hasMobMotion);
                } else if (e.hasMobMotion && v.hasMobMotion) {
                    e.bodyYaw = BodyWithinReach(v.bodyYaw, e.headYaw, 85.0f);
                    e.prevBodyYaw = BodyWithinReach(v.prevBodyYaw, e.prevHeadYaw, 85.0f);
                }
            }

            e.flags |= flag::Riding;
            e.onGround = true;
            if (vehicle.Vehicle() && !playerSeated) {
                e.yaw = v.yaw + turn;
                e.prevYaw = v.prevYaw + turn;
            }
        }
    }

    void EntityRenderer::ResolveTargets(std::vector<Entity>& entities, double partialTick) {
        for (Entity& e : entities) {
            if (e.targetUid == 0 || !LookOf(e).watchesTarget)
                continue;
            const auto target = std::ranges::find(entities, e.targetUid, &Entity::uniqueId);
            if (target == entities.end())
                continue;
            const double eyes = target->isPlayer ? kPlayerEye : HitBox(*target).second * 0.85;
            e.targetEye = target->InterpolatedPosition(partialTick) + glm::dvec3(0.0, eyes, 0.0);
        }
    }

    std::pair<float, float> EntityRenderer::HitBox(const Entity& e) const {
        const float scale = e.scale > 0.0f ? e.scale : 1.0f;
        if (e.javaEdition && e.NoBox())
            return {0.f, 0.f};
        if (e.boxWidth > 0.0f && e.boxHeight > 0.0f)
            return {e.boxWidth * scale, e.boxHeight * scale};
        std::pair<float, float> box;
        if (e.isPlayer) {
            box = PlayerBox(e);
        } else if (e.isItem) {
            box = {0.25f, 0.25f};
        } else {
            float w = 0.6f, h = 1.8f;
            assets.CollisionBox(e.type, w, h);
            box = {w * scale, h * scale};
        }
        if (e.boxWidth > 0.0f)
            box.first = e.boxWidth * scale;
        if (e.boxHeight > 0.0f)
            box.second = e.boxHeight * scale;
        return box;
    }

    std::shared_ptr<EntityRenderer::SkinCache> EntityRenderer::SkinFor(const attachable::Geometry& geometry,
                                                                       bool bedrockStyle) {
        // Called from frame workers while poses are built in parallel. GPU
        // resources are released on the render thread in BeginFrame.
        auto& cache = skinCache[bedrockStyle];
        const auto current = [&](const SkinCache& skin) {
            return skin.bones == geometry.bones.size() && skin.textureWidth == geometry.textureWidth &&
                   skin.textureHeight == geometry.textureHeight;
        };
        {
            std::lock_guard lock(sharedMutex);
            if (const auto known = cache.find(&geometry); known != cache.end() && current(*known->second))
                return known->second;
        }
        // Built without the lock, so that models that appear together do not wait for each other.
        auto skin = std::make_shared<SkinCache>();
        attachable::BuildSkin(geometry, true, skin->vertices, skin->boxes,
                              bedrockStyle ? attachable::BoxLayout::Bedrock : attachable::BoxLayout::Java);
        skin->bones = geometry.bones.size();
        skin->textureWidth = geometry.textureWidth;
        skin->textureHeight = geometry.textureHeight;
        std::lock_guard lock(sharedMutex);
        auto& slot = cache[&geometry];
        if (slot && current(*slot))
            return slot;
        if (slot && slot->gpu)
            retiredSkins.push_back(std::exchange(slot->gpu, 0));
        slot = std::move(skin);
        return slot;
    }

    void EntityRenderer::DropSkins() {
        skinUnsupported = false;
        for (auto& map : skinCache) {
            for (auto& [geometry, skin] : map) {
                if (renderer && skin && skin->gpu)
                    renderer->UiDestroySkin(skin->gpu);
                if (skin)
                    skin->gpu = 0;
            }
            map.clear();
        }
    }

    void EntityRenderer::PrepareAssets() {
        if (itemRenderer)
            itemRenderer->PrepareAttachables();
        const auto before = assets.Revision();
        assetsReady = assets.ConfigureAsync(uiAssets.VanillaRoot());
        if (assets.Revision() != before) {
            ClearCaches();
            warned.clear();
        }
    }

    void EntityRenderer::ResetReplayViews() {
        views.clear();
        dollViews.clear();
        handView.reset();
        packHands.reset();
        lastViewFrame = nextViewExpiry = 0;
    }

    void EntityRenderer::ClearCaches() {
        DropSkins();
        if (renderer) {
            for (auto& [path, id] : textures)
                if (id)
                    renderer->UiDestroyTexture(id);
            for (auto& [idKey, map] : mapTextures)
                if (map.texture)
                    renderer->UiDestroyTexture(map.texture);
            for (auto& [s, id] : skinTextures)
                if (id)
                    renderer->UiDestroyTexture(id);
            for (auto& [s, id] : faceTextures)
                if (id)
                    renderer->UiDestroyTexture(id);
            for (auto& [s, id] : capeModelTextures)
                if (id)
                    renderer->UiDestroyTexture(id);
            for (auto& [s, id] : capeTextures)
                if (id)
                    renderer->UiDestroyTexture(id);
            for (auto& [tile, id] : particleTiles)
                if (id)
                    renderer->UiDestroyTexture(id);
            if (particleSheet)
                renderer->UiDestroyTexture(particleSheet);
            if (armorGlintTexture)
                renderer->UiDestroyTexture(armorGlintTexture);
            for (uint32_t m : pendingMeshes)
                renderer->UiDestroyMesh(m);
        }
        tagLayouts.clear();
        particleTiles.clear();
        particleBatchPool.Clear();
        particleIdleFrames = 0;
        particleSheet = 0;
        armorGlintTexture = 0;
        particleSheetTried = false;
        decoding.Clear();
        textures.clear();
        mapTextures.clear();
        skinTextures.clear();
        faceTextures.clear();
        capeTextures.clear();
        capeModelTextures.clear();
        pendingMeshes.clear();
        views.clear();
        dollViews.clear();
        handView.reset();
        packHands.reset();
        looks = {};
        lastViewFrame = nextViewExpiry = 0;
        blockEntityPieces.entries.clear();
        skinGeometry.clear();
        for (auto& cache : voxelGeometry)
            cache.clear();
        skinOwners.clear();
        for (auto& geometry : orbGeometry)
            geometry = {};
    }

    void EntityRenderer::ForgetSkinGeometry(const attachable::Geometry* geometry) {
        for (auto& map : skinCache) {
            const auto it = map.find(geometry);
            if (it == map.end())
                continue;
            if (renderer && it->second && it->second->gpu)
                renderer->UiDestroySkin(it->second->gpu);
            if (it->second)
                it->second->gpu = 0;
            map.erase(it);
        }
    }

    void EntityRenderer::PruneSkinCaches() {
        for (auto it = skinOwners.begin(); it != skinOwners.end();) {
            if (!it->second.expired()) {
                ++it;
                continue;
            }
            const uint64_t serial = it->first;
            for (auto* cache : {&skinTextures, &faceTextures, &capeTextures, &capeModelTextures}) {
                const auto texture = cache->find(serial);
                if (texture != cache->end()) {
                    if (texture->second)
                        renderer->UiDestroyTexture(texture->second);
                    cache->erase(texture);
                }
            }
            if (const auto geometry = skinGeometry.find(serial); geometry != skinGeometry.end()) {
                geometry->second.value.ForEach([&](const auto& g) {
                    ForgetSkinGeometry(&g);
                });
                skinGeometry.erase(geometry);
            }
            for (auto& cache : voxelGeometry)
                if (const auto geometry = cache.find(serial); geometry != cache.end()) {
                    ForgetSkinGeometry(&geometry->second.value);
                    cache.erase(geometry);
                }
            it = skinOwners.erase(it);
        }
    }

    void EntityRenderer::Shutdown() {
        ClearCaches();
        decoding.Shutdown();
        renderer = nullptr;
    }

    uint32_t EntityRenderer::TextureFor(const Entity& e, const std::string& key) {
        if (e.isPlayer && e.skin) {
            const SkinData& s = *e.skin;
            skinOwners[s.serial] = e.skin;
            if (key == "default" && s.skinWidth > 0) {
                auto& id = skinTextures[s.serial];
                if (!id)
                    id = renderer->UiCreateTexture(s.skinWidth, s.skinHeight, s.skinRgba.data(), false);
                return id;
            }
            if (key == "persona_face" && s.face) {
                auto& id = faceTextures[s.serial];
                if (!id)
                    id = renderer->UiCreateTexture(s.face->width, s.face->height, s.face->rgba.data(), false,
                                                   s.face->frames > 1);
                return id;
            }
            if (key == "capemodel" && s.capeWidth > 0) {
                auto& id = capeModelTextures[s.serial];
                if (!id) {
                    std::vector<uint8_t> swapped = s.capeRgba;
                    const int sc = std::max(1, s.capeWidth / 64);
                    for (int y = sc; y < 17 * sc && y < s.capeHeight; y++)
                        for (int x = 0; x < 10 * sc && 12 * sc + x < s.capeWidth; x++) {
                            const size_t a = (static_cast<size_t>(y) * static_cast<size_t>(s.capeWidth) +
                                              static_cast<size_t>(sc + x)) *
                                             4;
                            const size_t b = (static_cast<size_t>(y) * static_cast<size_t>(s.capeWidth) +
                                              static_cast<size_t>(12 * sc + x)) *
                                             4;
                            for (int c = 0; c < 4; c++)
                                std::swap(swapped[a + static_cast<size_t>(c)],
                                          swapped[b + static_cast<size_t>(c)]);
                        }
                    id = renderer->UiCreateTexture(s.capeWidth, s.capeHeight, swapped.data(), false);
                }
                return id;
            }
            if (key == "cape" && s.capeWidth > 0) {
                auto& id = capeTextures[s.serial];
                if (!id)
                    id = renderer->UiCreateTexture(s.capeWidth, s.capeHeight, s.capeRgba.data(), false);
                return id;
            }
        }
        if (e.isPlayer && key == "default") {
            const std::string path =
                e.skin && e.skin->slim ? "textures/entity/alex" : "textures/entity/steve";
            auto it = textures.find(path);
            if (it == textures.end()) {
                Texture t;
                uint32_t id = 0;
                if (uiAssets.Image(path, t) && t.width > 0)
                    id = renderer->UiCreateTexture(t.width, t.height, t.pixels.data(), false);
                it = textures.emplace(path, id).first;
            }
            return it->second;
        }
        return 0;
    }

    namespace {
        double gEntityProf[7] = {};
        // Summed across frame workers: CPU spent building poses, and how many.
        std::atomic<uint64_t> gPoseNs{0}, gPoseBuilds{0};
        int gEntityProfFrames = 0;
        bool EntityProfileEnabled() {
            static const bool enabled = diagnostics::Profile().enabled;
            return enabled;
        }
        struct EntityProfileScope {
            explicit EntityProfileScope(int index) : index(index), enabled(EntityProfileEnabled()) {
                if (enabled)
                    start = std::chrono::steady_clock::now();
            }
            ~EntityProfileScope() {
                if (enabled)
                    gEntityProf[index] +=
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                            .count();
            }
            int index;
            bool enabled;
            std::chrono::steady_clock::time_point start;
        };
    }

    bool EntityRenderer::BeginFrame() {
        if (!renderer)
            return false;
        decoding.BeginFrame();
        PruneSkinCaches();
        for (uint32_t skin : std::exchange(retiredSkins, {}))
            renderer->UiDestroySkin(skin);
        for (uint32_t mesh : pendingMeshes)
            renderer->UiDestroyMesh(mesh);
        pendingMeshes.clear();
        const std::string& root = uiAssets.VanillaRoot();
        if (root.empty() || !assetsReady)
            return false;
        drawn = considered = unrenderable = culled = 0;
        if (itemRenderer)
            itemRenderer->BeginWorldItems();
        tags.clear();
        return true;
    }

    bool EntityRenderer::OutsideFrustum(const Entity& e, const ActorLook& look, const View& v,
                                        const FrameIn& in) {
        float w = 0.5f, h = 0.5f;
        if (!e.isItem) {
            const auto hb = HitBox(e);
            w = hb.first;
            h = hb.second;
        }
        const float r = std::max(w, h) * 0.5f + 0.75f + (e.isItem ? 0.0f : 0.5f * h);
        const float x = static_cast<float>(v.pos.x), y = static_cast<float>(v.pos.y),
                    z = static_cast<float>(v.pos.z);
        if (!in.frustum->Visible(x - r, y - 0.5f, z - r, x + r, y + std::max(h, 0.5f) + r, z + r))
            return true;
        return in.sectionReached && !e.isSelf && !e.isPlayer && e.nameTag.empty() && !look.predictedFlight &&
               !in.sectionReached(static_cast<int>(std::floor(x)) >> 4, static_cast<int>(std::floor(y)) >> 4,
                                  static_cast<int>(std::floor(z)) >> 4);
    }

    void EntityRenderer::QueueBlobShadow(const Entity& e, const ActorLook& look, const View& v,
                                         bool modelHidden, const FrameIn& in) {
        if (!in.blobShadows || modelHidden || e.spectator || e.Has(flag::Invisible) || !look.blobShadow ||
            e.NoBox() || (e.isSelf && in.firstPerson))
            return;
        if (e.isItem) {
            DrawShadow(v.pos, 0.15f, 0.75f, in);
        } else if (!e.dying || v.deathTime < v.deathSeconds - 0.1f) {
            const float scale = e.scale > 0 ? e.scale : 1.0f;
            const auto hb = HitBox(e);
            DrawShadow(v.pos, std::min(hb.first / scale, 1.4f) * 0.8f * scale, 1.0f, in);
        }
    }

    void EntityRenderer::QueueNameTag(const Entity& e, const ActorLook& look, const View& v,
                                      const FrameIn::ModStyle* style, const glm::dvec3& delta,
                                      const FrameIn& in) {
        const bool java = bool(in.javaNameTag);
        if (!in.nametags || e.isItem || e.dying || e.spectator || (!java && !e.NameAllowedByMetadata()) ||
            (e.isSelf && (in.firstPerson || !in.ownNametag)))
            return;
        const double d2 = glm::dot(delta, delta);
        const double range = java ? (e.Has(flag::Sneaking) ? 32. : 64.) : (e.isPlayer ? 64. : 16.);
        if (d2 >= range * range)
            return;
        std::optional<std::string> javaLabel;
        if (java)
            javaLabel = in.javaNameTag(e, in.javaPointedEntity == e.runtimeId, d2 < 100.,
                                       ridden.contains(e.uniqueId));
        if (java && !javaLabel)
            return;
        const std::string_view label = style && style->nameTag == 1   ? std::string_view{}
                                       : style && style->nameTag == 2 ? std::string_view(style->nameText)
                                       : java                         ? std::string_view(*javaLabel)
                                                                      : e.NameTagText();
        if (label.empty())
            return;
        const auto hb = HitBox(e);
        Tag t;
        t.runtimeId = e.runtimeId;
        t.text = label;
        if (!java && !e.scoreTag.empty() && (!style || style->nameTag == 0) && t.text != e.scoreTag &&
            !t.text.ends_with("\n" + e.scoreTag) && !t.text.ends_with("\n§r" + e.scoreTag))
            t.text += "\n§r" + e.scoreTag;
        const double labelHeight = java && look.labelAtSentHeight && e.boxSent ? e.boxHeight : hb.second;
        t.at = v.pos + glm::dvec3(0.0, labelHeight + 0.5, 0.0);
        t.sneaking = e.Has(flag::Sneaking);
        if (java && t.sneaking)
            t.at.y -= 0.25;
        if (in.perlinBadges && e.isPlayer &&
            (e.isSelf ? in.ownPerlinBadge : e.skin && brand::IsPerlinSkinId(e.skin->skinId)))
            t.badgeName = e.name.empty() ? std::string(" ") : e.name;
        tags.push_back(std::move(t));
    }

    void EntityRenderer::SetPackLightAt(const glm::dvec3& at, const FrameIn& in) {
        if (renderer->JavaPackDrawing() && in.lightLevels) {
            const glm::ivec2 l = in.lightLevels(at);
            itemRenderer->SetPackLight(l.x, l.y);
        }
    }

    void EntityRenderer::DrawBlockEntity(const Entity& e, const ActorLook& look, const View& v,
                                         const FrameIn& in) {
        ui::HudItem item;
        const bool tnt = look.model == ActorModel::PrimedTnt;
        if (tnt) {
            item.name = "minecraft:tnt";
        } else {
            const uint16_t local = palette.Intern(e.variant);
            item.name = palette.Name(local);
            item.blockRuntimeId = e.variant;
        }
        item.count = 1;
        if (item.name.empty() || item.name == "minecraft:air")
            return;
        const glm::dvec3 centre = v.pos + glm::dvec3(0.0, 0.5, 0.0);
        glm::vec3 light(1.0f);
        if (in.light)
            light = in.light(centre);
        float scale = 1.0f, whiteFlash = 0.0f;
        if (tnt) {
            const float left =
                std::max(0.0f, e.fuseTicks >= 0 ? static_cast<float>(e.fuseTicks) - in.partialTick
                                                : 80.0f - static_cast<float>((in.time - v.born) * 20.0));
            scale = classic::TntScale(left);
            if (anim::ClassicThirdPerson(in.bedrockAnimations))
                whiteFlash = classic::TntFlash(left);
            else if (classic::TntFlash(left) > 0.0f)
                light = glm::min(light * 1.8f + glm::vec3(0.35f), glm::vec3(2.0f));
        }
        SetPackLightAt(centre, in);
        itemRenderer->SetPackEntity(e.type.c_str());
        itemRenderer->DrawWorldBlock(item, v.pos, scale, light, whiteFlash);
        itemRenderer->SetPackEntity(nullptr);
        itemRenderer->SetPackLight(-1, -1);
        drawn++;
    }

    void EntityRenderer::DrawCargo(const Entity& e, const ActorLook& look, const View& v, const FrameIn& in) {
        if (look.cargo.empty() || !itemRenderer || v.cachedLayers.empty() ||
            v.cachedLayers.front().bones.empty())
            return;
        ui::HudItem item;
        item.name = look.cargo;
        item.count = 1;
        // The block shakes and tilts with the first bone, the floor of the cart.
        glm::mat4 cart = glm::translate(glm::mat4(1.0f), glm::vec3(v.pos));
        cart = glm::rotate(cart, glm::radians(-v.yaw), glm::vec3(0, 1, 0));
        cart = glm::scale(cart, glm::vec3(1, 1, -1) * v.cachedScale / 16.0f) *
               v.cachedLayers.front().bones.front();
        const glm::dvec3 centre = v.pos + glm::dvec3(0.0, 1.0, 0.0);
        SetPackLightAt(centre, in);
        itemRenderer->SetPackEntity(e.type.c_str());
        itemRenderer->DrawWorldBlock(item, cart * CargoCell(look.cargoHeight),
                                     in.light ? in.light(centre) : glm::vec3(1.0f));
        itemRenderer->SetPackEntity(nullptr);
        itemRenderer->SetPackLight(-1, -1);
    }

    void EntityRenderer::DrawDroppedItem(const Entity& e, View& v, const FrameIn& in) {
        static thread_local ui::HudItem item;
        item.name = e.itemName;
        item.headTexture = e.itemHeadTexture;
        item.count = e.itemCount;
        item.aux = e.itemAux;
        item.blockRuntimeId = e.itemBlock;
        item.maxDamage = ui::MaxDurability(e.itemName);
        item.enchanted = e.itemEnchanted;
        const glm::dvec3 centre = v.pos + glm::dvec3(0.0, 0.5, 0.0);
        glm::vec3 light(1.0f);
        if (in.light)
            light = in.light(centre);
        SetPackLightAt(centre, in);
        itemRenderer->SetPackEntity("minecraft:item");
        const float age = static_cast<float>((in.time - v.born) * 20.0);
        std::optional<HandRenderer::LyingItem> lying;
        if (in.itemPhysics) {
            v.tumble.advance(*in.itemPhysics, static_cast<float>(std::hypot(e.vel.x, e.vel.z)), !e.onGround,
                             in.paused ? v.tumble.at : in.time);
            lying = {v.tumble.spin, v.tumble.sway, in.itemPhysics->yOffset};
        }
        itemRenderer->DrawWorldItem(item, v.pos, age, e.runtimeId, light, e.scale > 0.0f ? e.scale : 1.0f,
                                    lying);
        itemRenderer->SetPackEntity(nullptr);
        itemRenderer->SetPackLight(-1, -1);
        drawn++;
    }

    void EntityRenderer::DrawExperienceOrb(const Entity& e, const ActorLook& look, const View& v,
                                           const FrameIn& in) {
        const double age = (in.time - v.born) * 20.0;
        View facing = v;
        facing.yaw = 180.0f;
        Layer layer;
        layer.texture = "textures/entity/experience_orb";
        const int icon = std::clamp(e.variant, 0, 10);
        auto& geometry = orbGeometry[icon];
        if (geometry.quads.empty()) {
            Texture atlas;
            if (uiAssets.Image(layer.texture, atlas))
                geometry.quads = attachable::ExtrudeSprite(atlas, (icon % 4) * atlas.width / 4,
                                                           (icon / 4) * atlas.height / 4, atlas.width / 4,
                                                           atlas.height / 4, 4.8f, 4.8f, 1.2f);
        }
        layer.quads.swap(geometry.quads);
        layer.quadSphere = &geometry.sphere;
        facing.yaw = static_cast<float>(age * 2.0 + (e.runtimeId % 360) * 137.0);
        const float t = static_cast<float>(age) * 0.5f;
        layer.tint[0] = (std::sin(t) + 1.0f) * 0.5f;
        layer.tint[1] = 1.0f;
        layer.tint[2] = (std::sin(t + 4.1887903f) + 1.0f) * 0.1f;
        layer.tint[3] = 128.0f / 255.0f;
        layer.translucent = true;
        layer.material.blend = MaterialInfo::Blend::Alpha;
        layer.material.emissive = 2;
        layer.material.hurtTint = false;
        Draw(e, look, facing, std::span<const Layer>(&layer, 1), 1.0f, in);
        layer.quads.swap(geometry.quads);
        drawn++;
    }

    void EntityRenderer::DrawStyledLayers(const Entity& e, const ActorLook& look, const View& v,
                                          const std::vector<Layer>& layers, float scale,
                                          const FrameIn::ModStyle* style, const FrameIn& in) {
        EntityProfileScope profile(1);
        Draw(e, look, v, layers, scale, in, style);
    }

    double EntityRenderer::LayerReuseSeconds(const Entity& e, double dist2) {
        if (e.dying || e.Has(flag::Riding))
            return 0.0;
        return dist2 > 80.0 * 80.0   ? 0.066
               : dist2 > 48.0 * 48.0 ? 0.033
               : dist2 > 24.0 * 24.0 ? 0.016
               : dist2 > 16.0 * 16.0 ? 0.008
                                     : 0.0035;
    }

    bool EntityRenderer::WarnOnce(const std::string& key) {
        std::lock_guard lock(sharedMutex);
        auto& seen = warned[key];
        return !std::exchange(seen, true);
    }

    static bool CrowdEligible(const Entity& e, const ActorLook& look, const EntityRenderer::FrameIn& in) {
        if (e.isSelf || !look.crowdPose || in.replay || e.dying || e.sleeping || e.crawling || e.spectator ||
            e.vehicleUid || e.emote.id != emotes::Id::None ||
            e.Has(flag::Riding | flag::Gliding | flag::Swimming | flag::SpinAttack | flag::UsingItem) ||
            !e.serverAnimations.empty() || !e.molangVariables.empty() || !e.mainHandHeadTexture.empty() ||
            !e.offHandHeadTexture.empty() || (in.modBones && in.modBones->contains(e.runtimeId)))
            return false;
        return std::ranges::all_of(e.armor, [](const auto& item) {
            return item.empty() || item == "minecraft:air";
        });
    }

    bool EntityRenderer::PoseReusable(const Entity& e, const ActorLook& look, const View& v,
                                      const FrameIn& in, double dist2) const {
        const uint64_t skinSerial = e.skin ? e.skin->serial : 0;
        const bool classic = anim::ClassicThirdPerson(in.bedrockAnimations);
        const bool builtinPlayer = e.isPlayer && in.bedrockAnimations && !classic;
        if (v.cachedLayers.empty() || v.cachedClassic != classic || v.cachedSkinSerial != skinSerial ||
            v.cachedBuiltinPlayer != builtinPlayer || v.cachedVariant != e.variant ||
            v.cachedMarkVariant != e.markVariant)
            return false;
        if (in.paused)
            return true;
        const double age = in.time - v.cacheTime;
        if (e.isPlayer && look.nativeActions && !in.replay && !e.isSelf) {
            const bool eligible = v.attackTime == 0 && !v.usingSince && CrowdEligible(e, look, in);
            if (eligible != v.crowdPose.valid)
                return false;
            if (eligible) {
                if (!v.crowdPose.Matches(e, in.capePhysics))
                    return false;
                if (builtinPlayer || (dist2 > 36 && dist2 <= 48 * 48))
                    return SamePoseSample(e.runtimeId, dist2, v.cacheTime, in.time);
            } else if (builtinPlayer) {
                return false;
            }
        } else if (builtinPlayer) {
            return false;
        }
        if (age < 0)
            return false;
        const double reuseFor = LayerReuseSeconds(e, dist2);
        return reuseFor > 0.0 && age < reuseFor;
    }

    void EntityRenderer::PrebuildActor(const Entity& e, const PreparedActor& actor, const FrameIn& in) {
        // Mirrors the early exits of RenderEntity and DrawModelEntity. Anything
        // not built here is built (or skipped) by the draw pass as before.
        if (!actor.view || (actor.hidden && !actor.equipment))
            return;
        View& v = *actor.view;
        if (e.isItem || (e.dying && v.deathTime >= v.deathSeconds) || actor.look->model != ActorModel::Rig)
            return;
        const glm::dvec3 delta = v.pos - in.camera;
        const double dist2 = glm::dot(delta, delta);
        if (dist2 > static_cast<double>(in.maxDistance) * in.maxDistance)
            return;
        if (in.frustum) {
            const auto hb = HitBox(e);
            const float r = std::max(hb.first, hb.second) * 0.5f + 0.75f + 0.5f * hb.second;
            const float x = static_cast<float>(v.pos.x), y = static_cast<float>(v.pos.y),
                        z = static_cast<float>(v.pos.z);
            if (!in.frustum->Visible(x - r, y - 0.5f, z - r, x + r, y + std::max(hb.second, 0.5f) + r, z + r))
                return;
        }
        if (in.modStyle)
            if (const FrameIn::ModStyle* style = in.modStyle(e); style && style->hidden)
                return;
        if (PoseReusable(e, *actor.look, v, in, dist2))
            return;
        v.cachedLayers.clear();
        float scale = 1.0f;
        const bool timed = EntityProfileEnabled();
        const auto start = timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        v.prebuiltOk = Build(e, v, in, v.cachedLayers, scale);
        if (!skinUnsupported && !renderer->JavaPackDrawing())
            for (const Layer& layer : v.cachedLayers)
                if (layer.skin && !layer.bones.empty())
                    layer.MeasureSkin();
        if (timed) {
            gPoseNs.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                        std::chrono::steady_clock::now() - start)
                                                        .count()),
                              std::memory_order_relaxed);
            gPoseBuilds.fetch_add(1, std::memory_order_relaxed);
        }
        v.prebuiltScale = scale;
        v.prebuiltFrame = frameSerial;
    }

    void EntityRenderer::DrawModelEntity(const Entity& e, const ActorLook& look, View& v,
                                         const FrameIn::ModStyle* style, const glm::dvec3& delta,
                                         const FrameIn& in) {
        const uint64_t skinSerial = e.skin ? e.skin->serial : 0;
        const bool classic = anim::ClassicThirdPerson(in.bedrockAnimations);
        const bool builtinPlayer = e.isPlayer && in.bedrockAnimations && !classic;
        auto& layers = v.cachedLayers;
        float scale = 1.0f;
        bool built;
        if (v.prebuiltFrame == frameSerial && frameSerial != 0) {
            v.prebuiltFrame = 0;
            built = v.prebuiltOk;
            scale = v.prebuiltScale;
        } else {
            if (PoseReusable(e, look, v, in, glm::dot(delta, delta))) {
                DrawStyledLayers(e, look, v, v.cachedLayers, v.cachedScale, style, in);
                drawn++;
                return;
            }
            // Keep the per-entity vector capacity between pose evaluations.
            layers.clear();
            EntityProfileScope profile(0);
            built = Build(e, v, in, layers, scale);
        }
        if (!built) {
            layers.clear();
            v.cacheTime = 0;
            unrenderable++;
            if (assets.Current() && WarnOnce("build:" + e.type)) {
                Log("entity", "cannot render {}{}", e.type,
                    (assets.Entity(e.type, builtinPlayer) ? " (no usable layer)" : " (no definition)"));
            }
            return;
        }
        DrawStyledLayers(e, look, v, layers, scale, style, in);
        v.crowdPose.valid = false;
        if (e.isPlayer && v.attackTime == 0 && !v.usingSince && CrowdEligible(e, look, in))
            v.crowdPose.Capture(e, in.capePhysics);
        v.cachedScale = scale;
        v.cachedSkinSerial = skinSerial;
        v.cachedVariant = e.variant;
        v.cachedMarkVariant = e.markVariant;
        v.cachedClassic = classic;
        v.cachedBuiltinPlayer = builtinPlayer;
        v.cacheTime = in.time;
        drawn++;
    }

    EntityRenderer::PreparedActor EntityRenderer::PrepareActor(const Entity& e, const ActorLook& look,
                                                               const FrameIn& in) {
        const bool shadowOnlySelf = e.isSelf && in.firstPerson;
        const bool modelHidden = e.HiddenByMetadata();
        const auto equipped = [](const auto& item) {
            return !item.empty() && item != "minecraft:air";
        };
        const bool hasEquipment = modelHidden && (equipped(e.mainHand) || equipped(e.offHand) ||
                                                  std::ranges::any_of(e.armor, equipped));
        // The layer renderer hides the body but still draws armor and held items.
        // A zero-scale hologram must never become visible through its equipment.
        const bool equipmentVisible = !e.isItem && !shadowOnlySelf &&
                                      RenderHiddenEquipment(e.flags, e.scale, hasEquipment, e.spectator);
        if (modelHidden && !equipmentVisible) {
            const bool namePossible =
                in.nametags &&
                (in.javaNameTag
                     ? (e.isPlayer || (look.labelWhileHidden && e.alwaysShowNameTag.value_or(false)))
                     : (e.NameAllowedByMetadata() && !e.NameTagText().empty()));
            if (!namePossible)
                return {};
        }
        if (look.WallHung())
            return {nullptr, &look, modelHidden, equipmentVisible};
        auto& slot = views[e.runtimeId];
        if (!slot)
            slot = std::make_unique<View>();
        return {slot.get(), &look, modelHidden, equipmentVisible};
    }

    void EntityRenderer::RenderEntity(const Entity& e, const FrameIn& in, PreparedActor actor,
                                      bool advanced) {
        const bool shadowOnlySelf = e.isSelf && in.firstPerson;
        const bool hiddenSelf = shadowOnlySelf && (!in.selfShadow || e.spectator);
        if (!hiddenSelf) {
            shadowOnlyPass = shadowOnlySelf;
            considered++;
        }
        const bool modelHidden = actor.hidden, equipmentVisible = actor.equipment;
        if (!actor.view) {
            if (actor.look && actor.look->model == ActorModel::ItemFrame)
                DrawItemFrame(e, in);
            else if (actor.look && !modelHidden)
                DrawPainting(e, in);
            return;
        }
        const ActorLook& look = *actor.look;
        View& v = *actor.view;
        v.lastSeen = in.time;
        if (shadowOnlySelf)
            v.hurtTimer = 0.0f;
        // the hidden first-person body keeps being tracked so pose transitions are current in third person
        if (!advanced && !(in.paused && v.init))
            Track(e, v, in);
        if (hiddenSelf) {
            v.hurtSerial = e.hurtSerial;
            v.hurtTimer = 0.0f;
            return;
        }
        const FrameIn::ModStyle* style = in.modStyle ? in.modStyle(e) : nullptr;
        if (style && style->hidden)
            return;
        const glm::dvec3 delta = v.pos - in.camera;
        if (glm::dot(delta, delta) > static_cast<double>(in.maxDistance) * in.maxDistance)
            return;
        if (e.dying && v.deathTime >= v.deathSeconds)
            return;
        if (in.frustum && !shadowOnlySelf && OutsideFrustum(e, look, v, in)) {
            culled++;
            return;
        }
        QueueBlobShadow(e, look, v, modelHidden, in);
        QueueNameTag(e, look, v, style, delta, in);
        if (modelHidden && !equipmentVisible)
            return;
        if (look.Block() && itemRenderer)
            DrawBlockEntity(e, look, v, in);
        else if (e.isItem) {
            if (itemRenderer)
                DrawDroppedItem(e, v, in);
        } else if (look.model == ActorModel::ExperienceOrb)
            DrawExperienceOrb(e, look, v, in);
        else {
            DrawModelEntity(e, look, v, style, delta, in);
            DrawCargo(e, look, v, in);
        }
    }

    void EntityRenderer::ReportProfile() {
        if (!EntityProfileEnabled())
            return;
        static const bool reportModes = [] {
            Log("profile", "crowd pose sampling active, shared nametag meshes, actors={}, particle_draw={}",
                !PERLIN_ENV("PERLIN_NO_ACTORS"), !PERLIN_ENV("PERLIN_NO_PARTICLE_DRAW"));
            return true;
        }();
        (void)reportModes;
        // Every 120 frames, or every 5 seconds when the frame rate is low.
        static auto since = std::chrono::steady_clock::now();
        if (++gEntityProfFrames < 120 && std::chrono::steady_clock::now() - since < std::chrono::seconds(5))
            return;
        since = std::chrono::steady_clock::now();
        Log("profile",
            "entity avg ms: build={} draw={} tracking+cull+other={} particle_draw={} nametags={} extras={} "
            "parallel_pose={} pose_cpu={} pose_builds={}",
            gEntityProf[0] / gEntityProfFrames, gEntityProf[1] / gEntityProfFrames,
            std::max(0.0, gEntityProf[2] - gEntityProf[0] - gEntityProf[1] - gEntityProf[6]) /
                gEntityProfFrames,
            gEntityProf[3] / gEntityProfFrames, gEntityProf[4] / gEntityProfFrames,
            gEntityProf[5] / gEntityProfFrames, gEntityProf[6] / gEntityProfFrames,
            static_cast<double>(gPoseNs.exchange(0)) / 1e6 / gEntityProfFrames,
            gPoseBuilds.exchange(0) / gEntityProfFrames);
        std::ranges::fill(gEntityProf, 0.0);
        gEntityProfFrames = 0;
    }

    EntityRenderer::SceneCounts EntityRenderer::Render(const std::vector<Entity>& entities, const FrameIn& in,
                                                       std::span<const Entity> sceneActors) {
        if (!BeginFrame())
            return {};
        ++frameSerial;
        ChooseAnimations(in);
        std::vector<const Entity*> hooks, bolts;
        const auto draw = [&](std::span<const Entity> actors, bool world) {
            if (actors.empty())
                return;
            frame::ProfileScope actorsScope(frame::Profiler::EntityActors);
            EntityProfileScope profile(2);
            const auto prepare = [&](const Entity& e) {
                const ActorLook& look = LookOf(e);
                if (world) {
                    if (look.fishingLine && e.ownerUid != 0)
                        hooks.push_back(&e);
                    if (look.lightning)
                        bolts.push_back(&e);
                }
                return PrepareActor(e, look, in);
            };
            // Diagnostics: PERLIN_SERIAL_ENTITIES compares against the single-threaded pass.
            static const bool serialOnly = PERLIN_ENV("PERLIN_SERIAL_ENTITIES") != nullptr;
            // A pose costs tens of microseconds (controllers, MoLang, bone matrices): a few actors
            // already pay for waking the frame workers. Typical servers show 10-100 entities, so a
            // high threshold left every pose of a normal scene on the render thread.
            constexpr size_t kParallelActors = 8;
            if (!in.frameWorkers || in.paused || actors.size() < kParallelActors || serialOnly) {
                for (const Entity& e : actors)
                    RenderEntity(e, in, prepare(e), false);
                return;
            }
            // Resolve and allocate views before dispatch. A duplicate runtime ID
            // needs the original sequential update/draw order for the whole span.
            ++trackingBatch;
            preparedActors.resize(actors.size());
            bool unique = true;
            size_t eligible = 0;
            const auto parallel = [&](size_t i) {
                return preparedActors[i].view && !actors[i].isSelf && !actors[i].dying;
            };
            for (size_t i = 0; i < actors.size(); ++i) {
                auto& actor = preparedActors[i];
                actor = prepare(actors[i]);
                if (actor.view) {
                    if (actor.view->trackingBatch == trackingBatch)
                        unique = false;
                    actor.view->trackingBatch = trackingBatch;
                    eligible += parallel(i);
                }
            }
            const bool advance = unique && eligible >= kParallelActors;
            if (advance) {
                // Tracking and pose evaluation (animation controllers, MoLang,
                // render controllers, bone matrices) are isolated per view and run
                // on the frame workers; draws are then submitted in actor order.
                frame::ProfileScope poseScope(frame::Profiler::EntityPoses);
                EntityProfileScope pose(6);
                in.frameWorkers->ParallelFor(
                    actors.size(),
                    [&](size_t i) {
                        if (!parallel(i))
                            return;
                        AdvanceView(actors[i], *preparedActors[i].view, in);
                        PrebuildActor(actors[i], preparedActors[i], in);
                    },
                    (eligible + 3) / 4); // at least four poses per helper; the pool caps helpers
            }
            for (size_t i = 0; i < actors.size(); ++i)
                RenderEntity(actors[i], in, preparedActors[i], advance && parallel(i));
        };
        // Isolate actor work before tracking, pose evaluation, skinning and labels.
        const bool actorsEnabled = !PERLIN_ENV("PERLIN_NO_ACTORS");
        if (actorsEnabled)
            draw(entities, true);
        const auto beforeConsidered = considered, beforeDrawn = drawn;
        if (actorsEnabled)
            draw(sceneActors, false);
        const SceneCounts counts{considered - beforeConsidered, drawn - beforeDrawn};
        shadowOnlyPass = false;
        {
            frame::ProfileScope particlesScope(frame::Profiler::EntityParticles);
            EntityProfileScope profile(3);
            if (!PERLIN_ENV("PERLIN_NO_PARTICLE_DRAW"))
                DrawParticles(in);
        }
        {
            frame::ProfileScope labelsScope(frame::Profiler::EntityLabels);
            EntityProfileScope profile(4);
            DrawNametags(in);
        }
        {
            EntityProfileScope profile(5);
            // lastSeen only advances during normal playback. The earliest possible
            // expiry is a lower bound even when a view is refreshed between sweeps.
            if (in.time < lastViewFrame || in.time > nextViewExpiry) {
                nextViewExpiry = in.time + 5.0;
                const auto expire = [&](auto& entries) {
                    for (auto it = entries.begin(); it != entries.end();) {
                        const double seen = it->second->lastSeen;
                        if (in.time - seen > 5.0)
                            it = entries.erase(it);
                        else {
                            nextViewExpiry = std::min(nextViewExpiry, seen + 5.0);
                            ++it;
                        }
                    }
                };
                expire(views);
                expire(dollViews);
            }
            lastViewFrame = in.time;
            if (in.hitboxes)
                QueueHitboxes(entities, in);
            if (in.modLines)
                for (const FrameIn::ModLine& l : *in.modLines)
                    lines.push_back({l.a, l.b, l.colour, l.width});
            DrawModMeshes(in);
            if (actorsEnabled)
                DrawAttachedMeshes(entities, in);
            if (in.chunkBorders)
                QueueChunkBorders(in);
            QueueFishingLines(hooks, entities, in);
            QueueLightning(bolts, in);
            if (in.javaBorder) {
                const auto b = *in.javaBorder;
                const double radius = std::clamp<double>(in.maxDistance, 16, 128);
                // World border is rendered only near the camera. Reuse the depth-tested line pass.
                for (int side = 0; side < 4; side++) {
                    const bool fixedX = side % 2 == 0;
                    const double fixed = b[side];
                    const double here = fixedX ? in.camera.x : in.camera.z;
                    if (std::abs(fixed - here) > radius)
                        continue;
                    const double along = fixedX ? in.camera.z : in.camera.x;
                    const double low = std::max(b[fixedX ? 1 : 0], along - radius),
                                 high = std::min(b[fixedX ? 3 : 2], along + radius);
                    if (high <= low)
                        continue;
                    auto point = [&](double t, double y) {
                        return fixedX ? glm::dvec3(fixed, y, t) : glm::dvec3(t, y, fixed);
                    };
                    const double bottom = std::max(0.0, std::floor(in.camera.y - radius)),
                                 top = std::min(256.0, std::ceil(in.camera.y + radius));
                    if (top <= bottom)
                        continue;
                    for (double t = std::ceil(low); t <= high; t += 1)
                        lines.push_back({point(t, bottom), point(t, top), 0x8055aaffu, 1.5f});
                    for (double y = bottom; y <= top; y += 1)
                        lines.push_back({point(low, y), point(high, y), 0x8055aaffu, 1.5f});
                }
            }
            outlineLineStart = lines.size();
            if (in.outline) {
                if (!in.outlineShape.empty())
                    AddShapeOutline(in.outlineShape, in.outlineColor);
                else
                    AddBox(in.outlineLo, in.outlineHi, in.outlineColor);
            }
            DrawLines(in);
        }
        ReportProfile();
        return counts;
    }
}
