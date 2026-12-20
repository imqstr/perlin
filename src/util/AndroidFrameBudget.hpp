#pragma once

namespace perlin::platform {
    // Leave room for appends without allocating hundreds of unused high-resolution layers.
    // 12 MiB of RGBA8 base levels plus their mip chains costs at most 16 MiB per page.
    constexpr int LimitAtlasReserve(int tiles, int layers, int tilePx) {
        if (tilePx <= 0 || layers <= tiles)
            return layers;
        const int spare = (12 << 20) / 4 / tilePx / tilePx;
        return layers - tiles > spare ? tiles + spare : layers;
    }

    constexpr double CustomBlockBudgetMs(bool loading, bool lowMemory) {
        // The render thread still has to extract sheets, upload tiles and render the frame.
        if (lowMemory)
            return loading ? 8.0 : 2.0;
        return loading ? 40.0 : 6.0;
    }

    constexpr int AtlasBatchEnd(int uploaded, int tiles, int tilePx) {
        if (uploaded >= tiles || tilePx <= 0)
            return tiles;
        // Bound both the number of GPU writes and the input pixels per frame.
        const int bySize = 65536 / tilePx / tilePx;
        const int batch = bySize < 1 ? 1 : bySize > 64 ? 64 : bySize;
        return tiles - uploaded <= batch ? tiles : uploaded + batch;
    }

    // Limit changes to sustained load. Each transition reallocates the world targets.
    class AndroidFrameBudget {
    public:
        int Update(bool active, float seconds, int cap) {
            if (!active) {
                *this = {};
                return 50;
            }
            // Ignore resume gaps and isolated loading stalls.
            if (!(seconds > 0 && seconds <= 0.25f)) {
                ResetWindow();
                return percent;
            }
            const float target = 1.0f / (cap > 0 && cap < 30 ? cap : 30);
            elapsed += seconds;
            ++frames;
            if (seconds > target * 1.15f)
                ++slow;
            if (seconds < target * 0.75f)
                ++fast;
            if (elapsed >= 1.5f && frames >= 8) {
                if (slow * 3 >= frames * 2) {
                    percent = percent == 50 ? 40 : 33;
                    fastWindows = 0;
                } else if (fast * 5 >= frames * 4) {
                    if (++fastWindows >= 3) {
                        percent = percent == 33 ? 40 : 50;
                        fastWindows = 0;
                    }
                } else {
                    fastWindows = 0;
                }
                ResetWindow();
            }
            return percent;
        }

    private:
        void ResetWindow() {
            elapsed = 0;
            frames = slow = fast = 0;
        }
        int percent = 50;
        int frames = 0, slow = 0, fast = 0, fastWindows = 0;
        float elapsed = 0;
    };
}
