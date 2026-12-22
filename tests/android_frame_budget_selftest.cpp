#include "util/AndroidFrameBudget.hpp"
#include "util/AndroidFramePacing.hpp"

int main() {
    using namespace perlin::platform;
    for (int cap : androidFrameCaps)
        if (AndroidFrameCap(AndroidFrameCapPosition(cap)) != cap)
            return 15;
    if (AndroidFrameCap(1) != 0 || AndroidFrameCapPosition(0) != 1 ||
        AndroidFrameCap(AndroidFrameCapPosition(144)) != 144 ||
        AndroidFrameCap(AndroidFrameCapPosition(288)) != 288)
        return 16;
    for (int hz : {60, 90, 120, 144, 165, 240}) {
        for (int cap : {0, 30, 60, 72, 90, 120, 140, 144, 288}) {
            DisplayCadence cadence;
            int frames = 0;
            for (int i = 0; i < hz * 60; ++i) {
                const auto pulse = static_cast<uint32_t>(1000000000LL * i / hz);
                if (cadence.Accept(pulse, cap))
                    ++frames;
            }
            if (frames != 60 * (cap ? std::min(cap, hz) : hz))
                return 17;
        }
    }
    DisplayCadence display;
    if (!display.Accept(0, 72) || display.Accept(6944444, 72) || !display.Accept(13888889, 72) ||
        !display.Accept(400000000, 72) || display.Accept(406944444, 72) || !display.Accept(413888889, 144) ||
        !display.Accept(420833333, 0))
        return 18;
    AndroidFrameBudget budget;
    const auto sample = [&](int frames, float dt, int cap = 0) {
        int result = 0;
        for (int i = 0; i < frames; ++i)
            result = budget.Update(true, dt, cap);
        return result;
    };
    if (sample(120, 0.016f) != 50 || sample(1, 2.0f) != 50 || sample(20, 0.050f, 20) != 50)
        return 1;
    budget.Update(false, 0, 0);
    if (sample(20, 0.083f) != 40 || sample(20, 0.083f) != 33 || sample(60, 0.050f) != 33)
        return 2;
    if (sample(200, 0.016f) != 33 || sample(100, 0.016f) != 40 || sample(300, 0.016f) != 50)
        return 3;
    if (sample(60, 0.050f) == 50 || budget.Update(false, 0, 0) != 50)
        return 4;
    if (sample(120, 0.050f, 20) != 50)
        return 5;

    static_assert(AndroidFrameBudget::Available(100, false, false));
    static_assert(AndroidFrameBudget::Available(50, false, false));
    static_assert(!AndroidFrameBudget::Available(75, false, false));
    static_assert(!AndroidFrameBudget::Available(100, true, false));
    static_assert(!AndroidFrameBudget::Available(100, false, true));
    const auto native = [&](int frames, float dt, int cap = 0) {
        int result = 0;
        for (int i = 0; i < frames; ++i)
            result = budget.Update(true, dt, cap, 100);
        return result;
    };
    if (native(120, 0.05f, 20) != 100 || native(1, 0.5f) != 100 || native(20, 0.05f) != 100)
        return 11;
    if (native(12, 0.05f) != 85 || native(32, 0.05f) != 70 || native(120, 0.05f) != 50)
        return 12;
    if (native(1400, 0.016f) != 100 || native(40, 0.05f) != 85)
        return 13;
    if (budget.Update(false, 0, 0, 75) != 75 || native(1, 0.016f) != 100 || sample(1, 0.016f) != 50)
        return 14;

    int uploaded = 0;
    for (int i = 0; i < 21; ++i) {
        const int next = AtlasBatchEnd(uploaded, 1296, 16);
        if (next <= uploaded || next - uploaded > 64 || next > 1296)
            return 6;
        uploaded = next;
    }
    if (uploaded != 1296 || AtlasBatchEnd(0, 130, 128) != 4 || AtlasBatchEnd(0, 10, 1024) != 1 ||
        AtlasBatchEnd(0, 0, 16) != 0)
        return 7;
    if (LimitAtlasReserve(1296, 1792, 16) != 1792 || LimitAtlasReserve(1296, 1792, 256) != 1344 ||
        LimitAtlasReserve(2000, 2048, 128) != 2048)
        return 8;
    for (int tilePx = 16; tilePx <= 256; tilePx *= 2) {
        for (int tiles = 1; tiles <= 2048; ++tiles) {
            const int layers = LimitAtlasReserve(tiles, 2048, tilePx);
            if (layers < tiles || layers > 2048 || (layers - tiles) * tilePx * tilePx * 4 > (12 << 20))
                return 9;
        }
    }
    if (CustomBlockBudgetMs(true) != 8 || CustomBlockBudgetMs(false) != 2)
        return 10;
    return 0;
}
