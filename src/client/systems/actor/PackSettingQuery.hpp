#pragma once
#include "client/systems/actor/Molang.hpp"
#include "client/systems/resources/PackSettings.hpp"

#include <string_view>

namespace perlin::entity {
    // The names of a pack's own settings, 0 for a name that no active pack has or that is of another kind.
    inline molang::Value QueryPackSetting(const ActivePackSettings* settings, std::string_view query,
                                          const molang::Args& args) {
        if (!settings || args.empty() || !args[0].isString)
            return molang::Value::Num(0);
        if (query == "get_pack_setting")
            return molang::Value::Num(settings->Number(args[0].s));
        if (query == "is_pack_setting_enabled")
            return molang::Value::Num(settings->Enabled(args[0].s));
        return molang::Value::Num(args.size() > 1 && args[1].isString &&
                                  settings->Selected(args[0].s, args[1].s));
    }
}
