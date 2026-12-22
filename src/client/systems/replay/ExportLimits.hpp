#pragma once

namespace perlin::replay {
    inline constexpr int kMinExportSide = 16;
    inline constexpr int kMaxExportSide = 16384;
    inline constexpr double kMaxExportFps = 1000.0;
    inline constexpr int kMaxExportBitrateKbps = 2'000'000;
    inline constexpr int kMaxExportSsaa = 4;
    inline constexpr int kMaxExportCrf = 51;
}
