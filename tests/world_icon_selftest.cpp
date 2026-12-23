#include "client/application/WorldIconCapture.hpp"
#include "util/JsonText.hpp"

#include <chrono>

int main() {
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    for (bool initial : {true, false}) {
        bool hud = initial;
        perlin::WorldIconCapture capture;
        capture.Start(hud);
        if (capture.Advance(start, true, false, hud) || capture.Advance(start + 3s, false, false, hud) ||
            capture.Advance(start + 4s, true, false, hud) || capture.Advance(start + 8s, true, true, hud) ||
            hud != initial)
            return 1;
        for (int frame = 0; frame < 3; ++frame)
            if (capture.Advance(start + 9s, true, false, hud) || hud)
                return 2;
        if (!capture.Advance(start + 9s, true, false, hud) || hud)
            return 3;
        if (capture.Advance(start + 9s, true, false, hud) || hud != initial || capture.Active())
            return 4;
        capture.Start(hud);
        if (capture.Advance(start, true, false, hud) || capture.Advance(start + 4s, true, false, hud))
            return 5;
        capture.Cancel(hud);
        if (hud != initial || capture.Active())
            return 6;
    }
    if (perlin::json::Quote("a\n\"b") != R"("a\n\"b")")
        return 7;
}
