#include "client/ui/ScreenAnimation.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "client/systems/hud/EffectData.hpp"
#include <cstdio>
#include <limits>
int main() {
    using namespace perlin::ui;
    int count = 0;
    for (float w : {100.0f, 320.0f, 1920.0f})
        for (float h : {100.0f, 180.0f, 1080.0f}) {
            auto mid = SampleScreenAnimation(.5f, w, h);
            if (std::abs(mid.x + mid.w * .5f - w * .5f) > .001f ||
                std::abs(mid.y + mid.h * .5f - h * .5f) > .001f)
                return 1;
            for (int i = 0; i <= 1000; ++i) {
                auto p = SampleScreenAnimation(i / 1000.f, w, h);
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.w < 0 || p.w > w || p.h < 0 || p.h > h ||
                    p.alpha < 0 || p.alpha > 1)
                    return 2;
                if (i == 1000 && p.alpha != 0)
                    return 3;
                ++count;
            }
        }
    if (SampleScreenAnimation(std::numeric_limits<float>::quiet_NaN(), 100, 100).alpha != 0)
        return 4;
    perlin::TitleTextState text;
    auto now = perlin::TitleTextState::Clock::now();
    text.SetAction("3", now);
    auto serial = text.actionSerial;
    text.SetAction("3", now + std::chrono::seconds(1));
    if (text.actionSerial != serial + 1 || text.ActionRemaining(now + std::chrono::seconds(1)) != 60)
        return 5;
    EffectInfo hero;
    if (!GetEffectInfo(29, hero) || std::string(hero.texture) != "hero_of_the_village")
        return 6;
    std::printf("%d screen animation samples; actionbar retrigger and hero effect passed\n", count);
}
