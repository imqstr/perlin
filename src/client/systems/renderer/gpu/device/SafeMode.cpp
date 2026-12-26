#include "client/systems/renderer/gpu/device/SafeMode.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <string>

namespace perlin::gpu {
    int CountedResets(const std::filesystem::path& dataDir, std::filesystem::file_time_type now) {
        constexpr std::chrono::hours kForgotten{72};
        const auto marker = dataDir / kResetMarker;
        int resets = 0;
        if (std::ifstream in(marker); !(in >> resets))
            return 0;
        std::error_code error;
        const auto last = std::filesystem::last_write_time(marker, error);
        const auto periods = error ? 0 : (now - last) / kForgotten;
        return static_cast<int>(std::clamp<int64_t>(resets - std::max<int64_t>(periods, 0), 0, resets));
    }

    void RecordReset(const std::filesystem::path& dataDir) {
        const int resets = CountedResets(dataDir) + 1;
        std::ofstream marker(dataDir / kResetMarker, std::ios::trunc);
        marker << resets << '\n';
        // The next successful startup replaces gpu-session.txt.
        std::string session;
        if (std::getline(std::ifstream(dataDir / "gpu-session.txt"), session))
            marker << session << '\n';
    }
}
