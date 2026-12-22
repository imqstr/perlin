#pragma once

#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Geometry.hpp"

namespace perlin::entity {
    using ExprPtr = std::shared_ptr<molang::Expr>;

    struct RenderControllerDef {
        ExprPtr geometry;
        std::vector<ExprPtr> textures;
        std::shared_ptr<const molang::ArrayTable> arrays;
        struct Part {
            std::string pattern;
            ExprPtr visible;
        };
        std::vector<Part> parts;
        struct MaterialRule {
            std::string pattern;
            ExprPtr value;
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
    };

    ExprPtr ParseExpression(const json::Value& value);
    void ParseRenderControllers(const json::Value& doc, RenderControllers& out);
}
