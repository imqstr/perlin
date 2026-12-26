#pragma once
#include "client/systems/attachable/RenderController.hpp"

#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace perlin::entity {
    struct Entity;
}

namespace perlin::attachable {
    enum class ItemPose { Pack, BindPose, Native };

    struct ItemState {
        std::string identifier;
        bool mainHand = true;
        bool firstPerson = true;
        bool enchanted = false;
        bool blocking = false;
        ItemPose pose = ItemPose::Pack;
        bool using_ = false;
        float usedTicks = 0;
        float maxUseTicks = 72000;
        int animationFrame = 0;
        float partial = 0;
        double lifeSeconds = 0;
        std::string mainHandItem, offHandItem;
        const entity::Entity* owner = nullptr;
        const entity::RenderResources* resources = nullptr;
        // What the scripts of the item see of the actor that holds it.
        molang::Host* ownerHost = nullptr;
        const molang::VariableTable* ownerVariables = nullptr;
    };

    // The items in front of the camera when a pack moves the hands itself.
    struct RigHands {
        glm::mat4 right{1.0f}, left{1.0f};
        bool hasRight = false, hasLeft = false;
        molang::Host* ownerHost = nullptr;
        const molang::VariableTable* ownerVariables = nullptr;
    };

    struct Part {
        std::string texture;
        std::vector<Quad> quads;
        bool bound = false;
        glm::vec4 tint{1.0f};
    };

    struct Frame {
        bool valid = false;
        std::vector<Part> parts;
        bool glint = false;
    };

    class Attachables {
    public:
        explicit Attachables(std::function<bool(const std::string&, Texture&)> loadTexture);
        ~Attachables();
        Attachables(const Attachables&) = delete;
        Attachables& operator=(const Attachables&) = delete;
        void Configure(const std::string& root);
        // Indexes changed server packs on a worker. Call every frame: the first item asked for waits for
        // what is left of the scan. Returns whether the index matches the packs.
        bool PrepareServerIndex();
        bool Has(const std::string& identifier);
        bool HasMounted(const std::string& identifier);
        // Made to be worn. In the hand such an item is its icon.
        bool IsWorn(const std::string& identifier);
        bool HasHeldModel(const std::string& identifier);
        // A pack brings another model for the item, not a copy of the game's own definition.
        bool HasOwnModel(const std::string& identifier);
        struct Instance;
        Frame Evaluate(const ItemState& state, int slot);
        Frame Evaluate(const ItemState& state, std::shared_ptr<Instance>& instance);
        bool ArmorInfo(const std::string& identifier, std::string& geometry, std::string& texture,
                       entity::ExprPtr& parentSetup, bool vanillaOnly = false);
        void Clear();

    private:
        struct Entry {
            bool mounted = false, ok = false, worn = false;
            std::string identifier, name;
            std::map<std::string, std::string> textures, geometries, animations;
            entity::ExprPtr parentSetup;
            std::vector<std::shared_ptr<molang::Expr>> initialize, preAnimation;
            std::vector<std::pair<std::string, std::shared_ptr<molang::Expr>>> animate;
            std::vector<std::pair<std::string, entity::ExprPtr>> renderControllers;
        };

        Entry* Load(const std::string& identifier, bool vanilla = false);
        Frame BuildFrame(const Entry& entry, molang::Scope& scope, const Pose& pose, bool enchanted,
                         const entity::RenderResources& resources);
        void AppendLayer(Frame& frame, const Entry& entry, molang::Scope& scope, const Pose& pose,
                         const GeometryLibrary& models, const entity::RenderControllerDef& controller);
        void LoadSupport(Entry& entry);
        bool ReadFile(const std::string& rel, std::string& out) const;

        // The file of every attachable in the server packs, by identifier.
        using ServerIndex = std::unordered_map<std::string, std::string>;
        static ServerIndex IndexServerPacks(const std::vector<std::string>& dirs);
        void RefreshServerIndex();
        uint32_t serverGeneration = 0, scanGeneration = 0;
        ServerIndex serverFiles;
        std::future<ServerIndex> serverScan;
        const Texture* TextureFor(const std::string& path);

        std::function<bool(const std::string&, Texture&)> loadTexture;
        std::string root;
        std::unordered_map<std::string, Entry> entries;
        std::unordered_map<std::string, Entry> vanillaEntries;
        AnimationLibrary animations;
        GeometryLibrary geometries;
        entity::RenderControllers controllers;
        std::unordered_map<std::string, bool> loadedFiles;
        uint64_t generation = 0;
        std::unordered_map<int, std::shared_ptr<Instance>> instances;
        std::unordered_map<std::string, std::unique_ptr<Texture>> textureCache;
    };
}
