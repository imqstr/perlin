#include "client/systems/resources/ItemVisualDefinition.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>

using namespace perlin;
int main() {
    static_assert(itemvisual::RetryGenericIcon("minecraft:grass_block", false));
    static_assert(itemvisual::RetryGenericIcon("minecraft:grass", false));
    static_assert(!itemvisual::RetryGenericIcon("minecraft:missing", true));
    static_assert(itemvisual::RetryGenericIcon("server:custom_block", true));
    assert(itemvisual::BlockAppearanceKey("minecraft:grass;0") == "minecraft:grass_block");
    assert(itemvisual::BlockAppearanceKey("grass") == "minecraft:grass_block");
    assert(itemvisual::BlockAppearanceKey("minecraft:short_grass") == "minecraft:short_grass");
    assert(itemvisual::BlockAppearanceKey("server:grass#123") == "server:grass");
    const auto parse = [](std::string_view source) {
        json::Value value;
        std::string error;
        assert(json::Value::Parse(source, value, error));
        return value;
    };
    for (const auto* source : {R"("swim:throwing_tnt")", R"({"texture":"swim:throwing_tnt"})",
                               R"({"textures":{"default":"swim:throwing_tnt","dyed":"other"}})",
                               R"({"value":{"textures":{"default":{"path":"swim:throwing_tnt"}}}})"}) {
        const auto value = parse(source);
        assert(itemvisual::IconKey(&value) == "swim:throwing_tnt");
    }
    const auto properties = parse(R"({"max_stack_size":12,"max_durability":3000,"invalid":1.5})");
    assert(itemvisual::PositiveLimit(&properties, "max_stack_size", 255) == 12);
    assert(itemvisual::PositiveLimit(&properties, "max_durability", 65535) == 3000);
    assert(!itemvisual::PositiveLimit(&properties, "max_durability", 255));
    assert(!itemvisual::PositiveLimit(&properties, "invalid", 255));
    assert(!itemvisual::PositiveLimit(nullptr, "missing", 255));
    const auto empty = parse(R"({"textures":{"default":""}})");
    assert(itemvisual::IconKey(&empty).empty());
    const auto placer = parse(R"({"block":{"name":"tnt"}})");
    assert(itemvisual::BlockIcon(&placer) == "minecraft:tnt");
    const auto keys = itemvisual::IconCandidates("swimcore.pvp:throwing_tnt", "swim:custom_icon");
    assert(keys.front() == "swim:custom_icon");
    assert(std::find(keys.begin(), keys.end(), "swimcore_pvp_throwing_tnt") != keys.end());
    assert(keys.back() == "throwing_tnt");
    assert(itemvisual::FallbackBlock("swimcore.pvp:throwing_tnt", "") == "minecraft:tnt");
    assert(itemvisual::FallbackBlock("swimcore.pvp:throwing_tnt", "minecraft:stone") == "minecraft:stone");
    assert(itemvisual::FallbackBlock("example:unknown", "").empty());
    std::puts("custom_item_visual_selftest passed");
}
