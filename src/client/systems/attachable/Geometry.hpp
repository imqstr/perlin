#pragma once
#include "client/systems/attachable/Animation.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/gfx/SkinVertex.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <map>
#include <span>
#include <vector>

namespace perlin::attachable {
    struct Quad {
        glm::vec3 p[4];
        glm::vec2 uv[4];
        glm::vec3 n;
    };

    struct Cube {
        glm::vec3 origin{0.0f}, size{0.0f};
        glm::vec3 pivot{0.0f}, rotation{0.0f};
        float inflate = 0;
        bool mirror = false;
        bool hasRotation = false;
        bool boxUv = true;
        glm::vec2 uv{0.0f};
        struct FaceUv {
            glm::vec2 uv{0.0f}, size{0.0f};
            bool present = false;
            // Quarter turns.
            uint8_t rotation = 0;
        } faces[6];
    };

    struct TextureMesh {
        std::string texture;
        glm::vec3 position{0.0f}, rotation{0.0f}, scale{1.0f}, localPivot{0.0f};
        bool usePixelDepth = true;
    };

    struct Bone {
        std::string name;
        int parent = -1;
        glm::vec3 pivot{0.0f}, rotation{0.0f};
        std::vector<Cube> cubes;
        std::vector<TextureMesh> meshes;
        std::vector<Quad> voxels;

        std::vector<Quad> polys;
        bool polyNormalized = true;
        std::string binding;
        std::string parentName;
        float inflate = 0;
        bool neverRender = false;
        bool reset = false, hasInflate = false, hasNeverRender = false;
    };

    struct Geometry {
        std::string id;
        std::string parentId;
        bool linked = false;
        bool legacy = false;
        float textureWidth = 64, textureHeight = 64;
        std::vector<Bone> bones;

        std::map<std::string, glm::vec3> locators;
    };

    class GeometryLibrary {
    public:
        void Load(const std::string& text);
        const Geometry* Find(const std::string& id) const;
        size_t Size() const {
            return geometries.size();
        }
        template <class F> void ForEach(F&& fn) const {
            for (const auto& [id, geometry] : geometries)
                fn(geometry);
        }
        void Detach(const std::string& id, const std::vector<std::string>& bones);
        void Attach(const std::string& id, const std::string& bone, const std::string& parent);
        // Turns the boxes of a bone about its joint, but not the bones below it.
        void TurnBoxes(const std::string& id, const std::string& bone, const glm::vec3& degrees);

    private:
        void Link();
        std::unordered_map<std::string, Geometry> geometries;
    };

    struct BuiltMesh {
        std::vector<Quad> body;
        struct Extra {
            std::string texture;
            std::vector<Quad> quads;
        };
        std::vector<Extra> extras;
    };
    using TextureLookup = std::function<const Texture*(const std::string& shortName)>;
    using BoneFilter = std::function<bool(const std::string&)>;

    using BoneWorlds = std::unordered_map<std::string, glm::mat4>;

    // How the faces of a box are cut out of its texture.
    enum class BoxLayout { Java, Bedrock };
    // The Bedrock client keeps box faces this far inside their pixels.
    inline constexpr float kBoxInset = 1.0f / 32.0f;

    void BuildMesh(const Geometry& geometry, const Pose& pose, const TextureLookup& textures, BuiltMesh& out,
                   const BoneFilter& visible = nullptr, const glm::mat4* rootParent = nullptr,
                   bool mirrorTextures = false, const BoneWorlds* attach = nullptr,
                   BoxLayout layout = BoxLayout::Java);
    void ComputeBoneWorlds(const Geometry& geometry, const Pose& pose, BoneWorlds& out);

    struct SkinBox {
        glm::vec3 lo{0.0f}, hi{0.0f};
        bool used = false;
    };
    void BuildSkin(const Geometry& geometry, bool mirrorTextures, std::vector<SkinVertex>& out,
                   std::vector<SkinBox>& boxes, BoxLayout layout = BoxLayout::Java);
    struct BoneMatrixMemo {
        struct Entry {
            std::array<float, 15> key{};
            glm::mat4 local{1.0f};
            bool valid = false;
        };
        std::vector<Entry> entries;
    };
    // One unmasked skeleton for every piece worn by this actor. The source
    // geometry must outlive the pose. Matrices are copied before layer masking.
    class WornPose {
    public:
        void Capture(const Geometry& body, std::span<const glm::mat4> unmasked);
        void Ensure(const Geometry& body, const Pose& pose);
        bool Ready() const {
            return source != nullptr;
        }
        const glm::mat4* Root() const {
            return root < worlds.size() ? &worlds[root] : nullptr;
        }
        const glm::mat4* Find(const std::string& name) const;
        // How a layer takes the bones of the body that have the same names.
        enum class Fit {
            None,
            Bones,
            // The layer's joint sits on the body's joint, even when their pivots differ.
            Joints
        };
        // root replaces the rig root as the layer's parent when set.
        size_t Skin(const Geometry& layer, const Pose& pose, Fit fit, std::vector<glm::mat4>& out,
                    const glm::mat4* root = nullptr) const;

    private:
        std::optional<size_t> IndexOf(const std::string& name) const;
        void Index(const Geometry& body);
        const Geometry* source = nullptr;
        size_t root = 0;
        std::vector<glm::mat4> worlds;
        std::optional<std::unordered_map<std::string, size_t>> largeRig;
    };
    void ComputeBoneMatrices(const Geometry& geometry, const Pose& pose, const glm::mat4* rootParent,
                             const BoneWorlds* attach, std::vector<glm::mat4>& out,
                             BoneMatrixMemo* memo = nullptr);
    size_t MaskSkinBones(const Geometry& geometry, const BoneFilter& visible, std::span<glm::mat4> matrices);
    bool BoneWorldFromMatrices(const Geometry& geometry, std::span<const glm::mat4> matrices,
                               const std::string& name, glm::mat4& world, glm::vec3& pivot);
    size_t SkinBones(const Geometry& geometry, const Pose& pose, const BoneFilter& visible,
                     const glm::mat4* rootParent, const BoneWorlds* attach, std::vector<glm::mat4>& out);

    Geometry VoxelizeSkinLayers(const Geometry& source, const uint8_t* rgba, int width, int height);
    std::vector<Quad> ExtrudeSprite(const Texture& atlas, int tileX, int tileY, int tileWidth, int tileHeight,
                                    float width, float height, float depth);

    glm::mat4 EulerZYX(const glm::vec3& degrees);
    glm::vec3 AnglesZYX(const glm::mat3& rotation);

    bool BoneWorld(const Geometry& geometry, const Pose& pose, const std::string& lowerName, glm::mat4& world,
                   glm::vec3& pivot);
}
