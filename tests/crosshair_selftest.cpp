#include "client/ui/Crosshair.hpp"

#include "client/systems/resources/TextureLoader.hpp"

#include <cstdio>

int main() {
    using perlin::ui::CrosshairRect;
    const auto standard = CrosshairRect(160.0f, 120.0f, 1);
    const auto scaled = CrosshairRect(160.0f, 120.0f, 3);
    const auto odd = CrosshairRect(160.5f, 120.5f, 2);
    const auto shifted = CrosshairRect(158.75f, 124.25f, 1);
    if (standard.x != 152 || standard.y != 112 || standard.size != 15 || scaled.x != 456 || scaled.y != 336 ||
        scaled.size != 45 || odd.x != 306 || odd.y != 226 || odd.size != 30 || shifted.x != 151 ||
        shifted.y != 116 || shifted.size != 15) {
        std::fputs("Unexpected Java crosshair bounds\n", stderr);
        return 1;
    }
    using namespace perlin::ui;
    const auto hidden = BuildCursorLayers(306, 226, 30, 30, -1, 304, 258);
    const auto empty = BuildCursorLayers(306, 226, 30, 30, 0, 304, 258);
    const auto partial = BuildCursorLayers(306, 226, 30, 30, AttackIndicator(0.6f, false, false), 304, 258);
    const auto ready = BuildCursorLayers(306, 226, 30, 30, AttackIndicator(1.f, true, true), 304, 258);
    if (hidden.count != 1 || empty.count != 2 || partial.count != 3 || partial.quads[1].y != 258 ||
        partial.quads[2].w != 20 || partial.quads[2].u != 0.625f || partial.quads[2].h != 8 ||
        ready.count != 2 || ready.quads[1].h != 32 || AttackIndicator(1.f, true, false) != -1 ||
        AttackIndicator(1.f, false, true) != -1 || AttackIndicator(0.99f, true, true) != 16) {
        std::fputs("Unexpected Java attack indicator bounds or state\n", stderr);
        return 1;
    }

    const auto atlas = CursorAtlas({}, {}, {}, {}, {});
    const perlin::Texture custom{1, 1, {12, 34, 56, 255}};
    const auto overridden = CursorAtlas(custom, {}, custom, {}, {});
    if (atlas.width != 16 || atlas.height != 56 || atlas.pixels[16 * 16 * 4 + 3] != 0 ||
        atlas.pixels[(17 * 16 + 4) * 4 + 3] != 255 || atlas.pixels[(22 * 16 + 5) * 4 + 3] != 255 ||
        overridden.pixels[0] != 12 || overridden.pixels[20 * 16 * 4 + 1] != 34) {
        std::fputs("Unexpected Java cursor sprite pixels\n", stderr);
        return 1;
    }
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const bool on = (x == 7 && y >= 3 && y <= 11) || (y == 7 && x >= 3 && x <= 11);
            if (atlas.pixels[(y * 16 + x) * 4 + 3] != (on ? 255 : 0))
                return 1;
        }
    }
    const auto bedrock = BedrockCursorLayers(160.5f, 120.5f, 2);
    const auto shiftedBedrock = BedrockCursorLayers(158.75f, 124.25f, 3);
    const auto& q = bedrock.quads[0];
    if (bedrock.count != 1 || q.x != 304 || q.y != 224 || q.w != 32 || q.h != 32 || q.u != 1.f ||
        q.top != 40.f / 56 || q.bottom != 1.f || shiftedBedrock.quads[0].x != 450 ||
        shiftedBedrock.quads[0].y != 348 || shiftedBedrock.quads[0].w != 48 ||
        ready.quads[1].bottom != q.top) {
        std::fputs("Bedrock cursor or Java attack sprite bounds changed\n", stderr);
        return 1;
    }
    perlin::Texture icons{512, 512, {}};
    icons.pixels.resize(512 * 512 * 4);
    icons.pixels[(31 * 512 + 31) * 4] = 123;
    icons.pixels[(31 * 512 + 31) * 4 + 3] = 255;
    const auto tile = BedrockCursorFromIcons(icons);
    const auto both = CursorAtlas(custom, {}, {}, {}, tile);
    if (tile.width != 32 || tile.height != 32 || both.width != 32 || both.height != 112 ||
        both.pixels[0] != 12 || both.pixels[both.pixels.size() - 4] != 123 || both.pixels.back() != 255 ||
        BedrockCursorFromIcons({512, 1, {}}).width != 0) {
        std::fputs("Bedrock icon crop must preserve the last texel and keep Java separate\n", stderr);
        return 1;
    }
    const auto indicator = AttackIndicatorRect(160.5f, 120.5f, 2);
    if (indicator.x != 304 || indicator.y != 258 || indicator.size != 32 || hidden.quads[0].u != 15.f / 16 ||
        hidden.quads[0].bottom != 15.f / 56)
        return 1;
    return 0;
}
