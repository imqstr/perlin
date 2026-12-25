#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string_view>
#include "client/systems/hud/HudState.hpp"
#include "client/ui/SceneEmit.hpp"

namespace perlin::ui {
    class JavaRandom {
    public:
        explicit JavaRandom(int64_t seed) {
            SetSeed(seed);
        }
        void SetSeed(int64_t seed) {
            state = (static_cast<uint64_t>(seed) ^ 0x5DEECE66Dull) & kMask;
        }
        int NextInt(int bound);

    private:
        int Next(int bits);
        static constexpr uint64_t kMask = (1ull << 48) - 1;
        uint64_t state = 0;
    };

    // What the rows that follow the tick show now. HudSignature covers these instead of the tick.
    bool HeartsBlink(const HudState& s);
    bool HeartsShake(const HudState& s);
    // The heart that regeneration lifts, or -1.
    int LiftedHeart(const HudState& s);
    bool HungerShakes(const HudState& s);
    struct BubbleRow {
        int full = 0, popping = 0;
    };
    BubbleRow BubblesOf(const HudState& s);
    struct LocatorDot {
        float offset = 0;
        int icon = 0;
    };
    LocatorDot LocatorDotOf(const LocatorMarker& marker);

    uint32_t LocatorColorFor(const std::array<uint8_t, 16>& id);
    void AppendScreenAnimation(const HudState& state, SceneDoc& doc);
    void RegisterHudRenderers(SceneEmitter& emitter, const HudState& state, const UiServices& services);

    using HudElementFilter =
        std::function<bool(std::string_view renderer, float& dx, float& dy, float& scale, float& alpha)>;
    void SetHudElementFilter(HudElementFilter filter);
    bool FilterHudElement(std::string_view renderer, float& dx, float& dy);
    bool FilterHudElement(std::string_view renderer, float& dx, float& dy, float& scale, float& alpha);

    struct HudControlRect {
        float x = 0, y = 0, w = 0, h = 0;
        bool valid = false;
    };
    HudControlRect& HudPlayerRect();
    // Where the elements of the HUD were drawn last. An element that was not drawn has no valid rectangle.
    void ClearHudElementRects();
    void RecordHudElementRect(std::string_view renderer, const SceneBounds& drawn);
    HudControlRect HudElementRect(std::string_view renderer);

    uint64_t HudFilterVersion();
    void BumpHudFilter();
}
