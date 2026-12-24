#pragma once

#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/Molang.hpp"

namespace perlin::entity {
    inline molang::Value QueryProperty(const Entity& owner, std::string_view name, const molang::Args& args) {
        using molang::Value;
        if (args.empty() || !args[0].isString)
            return Value::Num(0);
        const auto& key = args[0].s;
        if (name == "has_property")
            return Value::Num(owner.props.contains(key) || owner.propText.contains(key));
        if (const auto text = owner.propText.find(key); text != owner.propText.end())
            return Value::Str(text->second);
        if (const auto it = owner.props.find(key); it != owner.props.end())
            return Value::Num(it->second);
        if (const auto colon = key.find(':'); colon != std::string::npos) {
            const auto it = owner.props.find(std::string_view(key).substr(colon + 1));
            if (it != owner.props.end())
                return Value::Num(it->second);
        }
        if (key.contains("climate_variant"))
            return Value::Str("temperate");
        return Value::Num(0);
    }
}
