#include "client/features/worldview/LocalPlayerView.hpp"

#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/features/worldview/SleepingBed.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"

namespace perlin::worldview {
    namespace {
        constexpr uint64_t worldId = 0xFFFFFFFFFFFF0001ull;
        // The doll keeps its own pose history.
        constexpr uint64_t dollId = 0xFFFFFFFFFFFF0004ull;
    }

    bool localPlayerBurns(const FrameContext& f) {
        if (!f.live) {
            return f.preview.burning;
        }
        return (f.live->Player().ActorFlags()[0] & entity::flag::Onfire) != 0 &&
               interaction::SessionGameMode(f.live) != ui::GameMode::Spectator;
    }

    void LocalPlayerView::update(FrameContext& f, uint32_t swings, std::optional<entity::Entity>& doll) {
        entity::Entity& self = shown;
        build(self, f);
        self.swingSerial = swings;
        firstPerson = self;
        f.fpSelf = &firstPerson;
        if (f.live && f.live->Movement().RidingUid() != 0) {
            mount(self, *f.live);
        }
        doll = self;
        doll->runtimeId = dollId;
        if (f.live) {
            self.scale = f.live->Player().Scale();
            self.dying = !self.spectator && f.live->Player().DeathPending();
            if (self.sleeping) {
                layInBed(deps.blockRegistry, f.live->NetLevel(), self, deps.options.bedrockAnimations);
            }
        }
        f.self = &self;
    }

    void LocalPlayerView::build(entity::Entity& self, const FrameContext& f) {
        GameSession* live = f.live;
        static const entity::Entity blank{};
        self = blank;
        self.runtimeId = worldId;
        self.type = "minecraft:player";
        self.name = "Perlin";
        self.isPlayer = self.isSelf = true;
        self.moveSerial = 1;
        if (live) {
            const auto& state = live->Player();
            const auto actorFlags = state.ActorFlags();
            self.flags = actorFlags[0];
            self.flagsExtended = actorFlags[1];
            self.javaEdition = live->gameEdition() == SessionEdition::Java;
            self.name = live->Connection().playerName;
            self.nameTag = state.NameTag();
            self.sleeping = state.Sleeping();
            if (self.sleeping) {
                self.bedPosition = state.BedPosition();
            }
            self.spectator = interaction::SessionGameMode(live) == ui::GameMode::Spectator;
            self.hurtSerial = state.HurtCount();
            self.onGround = deps.player.State().onGround;
            live->Entities().CopyLocalPresentation(self);
            self.skin = skin(*live);
        }
        if (localPlayerBurns(f)) {
            self.SetFlag(entity::flag::Onfire);
        }
        place(self, f);
        dress(self, live);
        move(self);
    }

    void LocalPlayerView::place(entity::Entity& self, const FrameContext& f) const {
        const Camera& camera = deps.camera;
        CameraPose eye{{camera.x, camera.y, camera.z}, camera.yaw, camera.pitch};
        if (f.playerViewBeforeOverride) {
            eye = *f.playerViewBeforeOverride;
        } else {
            deps.modHost.DetachedPlayerView(eye.position, eye.yaw, eye.pitch);
        }
        const double eyeHeight = f.live ? static_cast<double>(deps.player.EyeOffset()) : entity::kPlayerEye;
        self.pos = {eye.position.x, eye.position.y - eyeHeight, eye.position.z};
        self.yaw = self.headYaw = eye.yaw - 90.0f;
        self.pitch = -eye.pitch;
        if (!deps.replayCtl.Playing()) {
            return;
        }
        if (const replay::Pose pose = deps.replayCtl.InterpolatedPose(); pose.known) {
            self.pos = {pose.x, pose.y - entity::kPlayerEye, pose.z};
            self.yaw = self.headYaw = pose.yaw;
            self.pitch = pose.pitch;
        }
    }

    void LocalPlayerView::dress(entity::Entity& self, GameSession* live) const {
        const Equipment& equipment = deps.player.Equipped();
        const ui::HudItem& held = equipment.held();
        self.mainHand = held.name;
        self.mainHandAux = held.aux;
        self.mainHandHeadTexture = held.headTexture;
        self.mainHandCrossbow = held.crossbow;
        if (deps.options.hand.showOffhand || (live && live->CanUseOffhand())) {
            self.offHand = equipment.offhand.name;
            self.offHandAux = equipment.offhand.aux;
            self.offHandHeadTexture = equipment.offhand.headTexture;
            self.offHandCrossbow = equipment.offhand.crossbow;
        }
        for (size_t i = 0; i < equipment.armor.size(); ++i) {
            const ui::HudItem& piece = equipment.armor[i];
            self.armor[i] = piece.name;
            self.armorEnchanted[i] = piece.enchanted;
            self.armorColor[i] = piece.hasColor ? static_cast<uint32_t>(piece.color) & 0xFFFFFFu : -1ll;
        }
        if (!live || !deps.options.bedrockAnimations) {
            return;
        }
        if (bedrock::FindSpear(self.mainHand)) {
            self.spearRecoil = live->Entities().LocalSpearRecoil(self.mainHand, equipment.selected);
        }
        if (bedrock::FindSpear(self.offHand)) {
            self.offhandSpearRecoil = live->Entities().LocalSpearRecoil(self.offHand, inventory::kOffhand);
        }
    }

    void LocalPlayerView::move(entity::Entity& self) const {
        const LocalPlayer& player = deps.player;
        const HandRenderer::RigState hands = deps.handRenderer.Rig(0.0f);
        self.jumpGait = player.JumpGait() && !deps.replayCtl.Playing();
        self.crawling = player.Crawling() || (self.flagsExtended & proto::FlagsMetadataFlags2::Crawling) != 0;
        if (hands.blocking) {
            self.SetFlag(entity::flag::Blocking);
        }
        if (hands.using_ || hands.blocking || hands.swordBlocking || deps.handRenderer.EatTicks() > 0) {
            self.SetFlag(entity::flag::UsingItem);
        }
        if (player.Sneaking() && !player.Crawling()) {
            self.SetFlag(entity::flag::Sneaking);
        }
        if (player.Gliding()) {
            const physics::State& state = player.State();
            self.SetFlag(entity::flag::Gliding);
            self.vel = {state.vx, state.vy, state.vz};
        }
        if (player.Swimming()) {
            self.SetFlag(entity::flag::Swimming);
        }
        if (player.SpinAttack()) {
            self.SetFlag(entity::flag::SpinAttack);
        }
        if (player.Sprinting()) {
            self.SetFlag(entity::flag::Sprinting);
        }
    }

    void LocalPlayerView::mount(entity::Entity& self, GameSession& live) const {
        self.vehicleUid = live.Movement().RidingUid();
        self.SetFlag(entity::flag::Riding);
        entity::Entity vehicle;
        if (self.javaEdition || !live.Entities().FindUnique(self.vehicleUid, vehicle)) {
            return;
        }
        self.vehicleType = vehicle.type;
        if (entity::bedrock::UsePlayerPose(false, false, deps.options.bedrockAnimations)) {
            self.riderRootYOffset = entity::bedrock::RiderRootYOffset(vehicle.type);
        }
        const float mountYaw =
            vehicle.PrevBodyYaw() +
            math::WrapDegrees(vehicle.BodyYaw() - vehicle.PrevBodyYaw()) * deps.player.PartialTick();
        self.yaw = live.Movement().ownRiderRotation.BodyYaw(mountYaw, self.headYaw, vehicle.hasMobMotion);
    }

    std::shared_ptr<const entity::SkinData> LocalPlayerView::skin(const GameSession& live) {
        if (deps.replayCtl.Playing()) {
            const replay::Metadata& recorded = deps.replayCtl.Meta();
            std::shared_ptr<const entity::SkinData> found;
            for (const auto& listed : live.ServerUi().tabPlayers) {
                if (!listed.skin || listed.skin->skinRgba.empty()) {
                    continue;
                }
                if (listed.name == recorded.playerName) {
                    return listed.skin;
                }
                if (listed.uid == static_cast<int64_t>(recorded.localRuntimeId)) {
                    found = listed.skin;
                }
            }
            return found;
        }
        if (auto worn = live.ServerUi().OwnSkin()) {
            return worn;
        }
        const LoadedSkin& loaded = live.Connection().skin;
        const std::string key =
            loaded.skinId + (loaded.slimArms ? "/slim" : "/classic") + "/" + loaded.capeId;
        if (!ownSkin || key != ownSkinKey) {
            auto data = std::make_shared<entity::SkinData>();
            data->skinWidth = loaded.skinWidth;
            data->skinHeight = loaded.skinHeight;
            data->skinRgba = loaded.skinRgba;
            ValidateSkinAlpha(data->skinRgba, data->skinWidth, data->skinHeight, false);
            data->capeWidth = loaded.capeWidth;
            data->capeHeight = loaded.capeHeight;
            data->capeRgba = loaded.capeRgba;
            data->slim = loaded.slimArms;
            ownSkin = std::move(data);
            ownSkinKey = key;
        }
        return ownSkin;
    }
}
