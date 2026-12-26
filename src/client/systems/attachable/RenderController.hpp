#pragma once

#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/resources/PackSettings.hpp"

#include <optional>

namespace perlin::entity {
    using ExprPtr = std::shared_ptr<molang::Expr>;

    // Chooses one of the geometries, textures or materials of a definition, most often always the same.
    class ResourceName {
    public:
        ResourceName() = default;
        ResourceName(ExprPtr expression);
        explicit operator bool() const {
            return expression != nullptr;
        }
        // The name after the dot in lower case.
        const std::string& read(molang::Scope& scope, std::string& buffer) const;

    private:
        ExprPtr expression;
        std::optional<std::string> fixed;
    };

    struct RenderControllerDef {
        ResourceName geometry;
        std::vector<ResourceName> textures;
        std::shared_ptr<const molang::ArrayTable> arrays;
        struct Part {
            std::string pattern;
            ExprPtr visible;
        };
        std::vector<Part> parts;
        struct MaterialRule {
            std::string pattern;
            ResourceName value;
        };
        std::vector<MaterialRule> materials;
        ExprPtr color[4];
        bool hasColor = false;
        bool translucent = false;

        bool ignoreLighting = false;
        float lightMultiplier = 1.0f;

        ExprPtr lightMultiplierExpr;

        ExprPtr overlay[4], hurtColor[4], fireColor[4];
        bool hasOverlay = false, hasHurtColor = false, hasFireColor = false;

        ExprPtr uvOffset[2], uvScale[2];
        bool hasUvAnim = false;
    };

    using RenderControllers = std::unordered_map<std::string, RenderControllerDef>;

    struct RenderResources {
        const attachable::GeometryLibrary& geometries;
        const attachable::AnimationLibrary& animations;
        const RenderControllers& controllers;
        // Changes when the libraries are read again.
        uint64_t revision = 0;
        const ActivePackSettings* settings = nullptr;
    };

    ExprPtr ParseExpression(const json::Value& value);
    // The lines of "initialize" or "pre_animation". A block may go on over several lines.
    std::vector<ExprPtr> ParseScript(const json::Value* lines, std::string_view owner);
    void ParseRenderControllers(const json::Value& doc, RenderControllers& out);
}
