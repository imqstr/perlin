#include "client/systems/resources/ShaderSettings.hpp"
#include "client/systems/resources/BundledShaderPack.hpp"
#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include <array>
#include <cstdio>
#include <set>

using namespace perlin;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                             \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
int main() {
    const auto vv = ParseShaderSettings(BundledShaderMeta());
    const auto rt = ParseShaderSettings(BundledPathTracingMeta());
    CHECK(vv.size() == 35 && rt.size() == 12);
    std::array<double, 36> defaults{};
    std::set<std::string> ids;
    std::set<int> slots;
    for (const auto& s : vv) {
        CHECK(s.slot >= 0 && s.slot < 35 && slots.insert(s.slot).second);
        CHECK(ids.insert(s.id).second);
        defaults[s.slot] = s.def;
    }
    CHECK(defaults[1] == 1.05 && defaults[14] == 0.9 && defaults[32] == 0);
    CHECK(defaults[33] == 0.8 && defaults[34] == 1);
    slots.clear();
    defaults.fill(0.0);
    for (const auto& s : rt) {
        CHECK(s.slot >= 0 && s.slot < 36 && slots.insert(s.slot).second);
        CHECK(!ids.contains(s.id));
        defaults[s.slot] = s.def;
    }
    CHECK(defaults[12] == 0 && defaults[32] == 1 && defaults[33] == 0.8 && defaults[34] == 1 &&
          defaults[35] == 3 && defaults[19] == 1.5);
    json::Value root;
    std::string error;
    CHECK(json::Value::Parse(BundledPathTracingMeta(), root, error));
    const auto* presets = root.Find("presets");
    CHECK(presets && presets->ArrayOrEmpty().size() == 3);
    const int expected[] = {0, 3, 2};
    for (size_t i = 0; i < 3; ++i) {
        const auto* settings = presets->ArrayOrEmpty()[i].Find("settings");
        CHECK(settings && settings->Find("rtRayBudget") && !settings->Find("rtShadowFilter"));
        CHECK(settings->Find("rtRayBudget")->NumberOr(-1) == expected[i]);
    }
    using namespace rayvolume;
    CHECK(kTextureHeight == 904 && kBytes == 1851392);
    CHECK(MaterialIndex(0) == kVolumeCells && MaterialIndex(65535) + 3 == kLightStart &&
          kLightStart + kLights == kPixels);
    for (unsigned i = 0; i < 65536; ++i) {
        const auto encoded = Encode(CellKind::Solid, i, 15);
        CHECK(unsigned(encoded[0]) + unsigned(encoded[1]) * 256u == i);
        CHECK(MaterialIndex(static_cast<uint16_t>(i)) + 2 < kPixels);
    }
    CHECK(Encode(CellKind::Transmissive)[3] == 32);
    std::puts("built-in settings and 65536 material addresses passed");
}
