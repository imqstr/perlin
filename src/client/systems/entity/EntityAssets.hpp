#pragma once
#include <future>
#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/attachable/RenderController.hpp"
#include "client/systems/entity/Materials.hpp"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace perlin {
    class ServerPacks;
}

namespace perlin::entity {
    struct ClientEntityDef {
        std::string identifier;
        std::map<std::string, std::string> textures, geometries, animations, controllers;
        std::map<std::string, std::string, std::less<>> materials;

        std::map<std::string, std::string> particleEffects;
        std::vector<ExprPtr> initialize, preAnimation;
        struct Animate {
            std::string name;
            ExprPtr weight;
            // From the older list of controllers, not the one of animations.
            bool controller = false;
        };
        std::vector<Animate> animate;
        ExprPtr scale;
        // scaleX/scaleY/scaleZ: a per-axis scale on top of scale (the slime's size and squash).
        ExprPtr scaleAxis[3];
        struct Controller {
            std::string id;
            ExprPtr condition;
        };
        std::vector<Controller> renderControllers;
        bool billboard = false;
        bool ok = false;
    };

    class EntityAssets {
    public:
        EntityAssets(ServerPacks& packs, material::Registry& materials)
            : packs(packs), materials(materials) {}
        void Configure(const std::string& root);
        bool ConfigureAsync(const std::string& root);
        void SyncOverlays();
        bool Loaded() const {
            return loaded;
        }
        bool Current() const;
        uint64_t Revision() const {
            return revision;
        }
        const ClientEntityDef* Entity(const std::string& identifier, bool nativePlayer = false) const;
        // The player of the packs with only the render controllers that they add, null without any.
        const ClientEntityDef* PlayerExtras() const {
            return playerExtras ? &*playerExtras : nullptr;
        }
        // A pack of the server moves the player in its own way.
        bool PackMovesPlayer() const {
            return packMovesPlayer;
        }
        // A bone of the game's own player, its cape or its armor.
        bool NativePlayerBone(const std::string& name) const {
            return nativePlayerRig && nativePlayerRig->bones.contains(name);
        }
        const RenderControllerDef* RenderController(const std::string& id, bool nativePlayer = false) const;
        const attachable::Geometry* Geometry(const std::string& id, bool nativePlayer) const;
        MaterialInfo Material(const std::string& name, bool nativePlayer) const;
        bool CollisionBox(const std::string& identifier, float& width, float& height) const;
        MaterialLibrary materialLibrary;
        attachable::AnimationLibrary animations;
        attachable::AnimationLibrary javaAnimationOverrides;
        attachable::GeometryLibrary geometries;
        ActivePackSettings packSettings;
        RenderResources Resources() const {
            return {geometries, animations, controllers, revision, &packSettings};
        }
        size_t EntityCount() const {
            return entities.size();
        }
        const std::string& Root() const {
            return root;
        }

    public:
        bool Seat(const std::string& identifier, float& x, float& y, float& z) const;

    private:
        ServerPacks& packs;
        material::Registry& materials;
        struct NativePlayerRig {
            ClientEntityDef definition;
            std::unordered_map<std::string, RenderControllerDef> controllers;
            std::unordered_map<std::string, attachable::Geometry> geometries;
            std::unordered_set<std::string> bones;
            std::unordered_map<std::string, MaterialInfo> materials;
        };
        void CaptureNativePlayerRig();
        void CapturePlayerExtras();
        // Differs when the scripts of the player or the clips that they play do.
        std::vector<uint64_t> PlayerMotion() const;
        void LoadAll();
        void LoadDirectory(const std::string& dir, bool overlay, bool fromServer);
        uint32_t overlayGeneration = 0;
        std::vector<std::string> overlayDirs;
        std::string root;
        bool loaded = false;
        std::unordered_map<std::string, ClientEntityDef> entities;
        std::unordered_map<std::string, RenderControllerDef> controllers;
        std::optional<NativePlayerRig> nativePlayerRig;
        std::optional<ClientEntityDef> playerExtras;
        // Before the first pack of the server.
        std::optional<std::vector<uint64_t>> ownPlayerMotion;
        bool packMovesPlayer = false;
        std::unordered_map<std::string, std::pair<float, float>> collisionBoxes;
        std::unordered_map<std::string, std::array<float, 3>> seats;
        std::shared_ptr<EntityAssets> staged;
        std::future<void> stagedJob, retiredJob;
        std::string stagedRoot;
        uint32_t stagedGeneration = 0;
        material::Mode stagedMode = material::Mode::Fancy, loadedMode = material::Mode::Fancy;
        uint64_t revision = 0;
    };
}
