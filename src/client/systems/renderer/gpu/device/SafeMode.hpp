#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>

namespace perlin::gpu {
    inline constexpr const char* kResetMarker = "gpu-hang.txt";
    // Three days without a reset forget one.
    int CountedResets(const std::filesystem::path& dataDir,
                      std::filesystem::file_time_type now = std::filesystem::file_time_type::clock::now());
    void RecordReset(const std::filesystem::path& dataDir);

    struct FrameNote {
        std::atomic<int> width{0}, height{0}, drawnChunks{0}, pendingUploads{0};
    };
    inline FrameNote& LastFrameNote() {
        static FrameNote note;
        return note;
    }
    inline std::atomic<bool>& CrashDiagnostics() {
        static std::atomic<bool> on{false};
        return on;
    }
    inline std::atomic<int>& SafeModeLevel() {
        static std::atomic<int> level{0};
        return level;
    }
}
