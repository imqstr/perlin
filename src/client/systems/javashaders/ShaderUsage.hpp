#pragma once
#include "client/systems/javashaders/PipelineConfig.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace perlin::jshader {

    struct ShaderUsage {
        std::array<bool, kMaxColorTex> colorTex{};
        std::array<bool, kMaxColorTex> colorImage{};
        std::array<bool, 2> shadowColor{};
        bool shadow = false;
        // A separate depth snapshot is needed only for pre-water sampling.
        bool shadowTex1 = false;
        bool depthTex1 = false;
        bool depthTex2 = false;

        void Merge(const ShaderUsage& other);
    };

    ShaderUsage ScanShaderText(std::string_view text);
    size_t FragmentOutputCount(const std::string& text);

}
