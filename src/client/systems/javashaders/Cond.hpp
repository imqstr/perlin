#pragma once
#include <map>
#include <string>
#include <string_view>

namespace perlin::jshader {
    using MacroMap = std::map<std::string, std::string>;

    long long EvalCondition(std::string_view expression, const MacroMap& macros);

    std::string ResolveConditionals(const std::string& text, MacroMap& macros);
}
