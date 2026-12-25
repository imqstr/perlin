#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::gpu {
    // What the last frames gave the driver to do, to explain a long wait for it.
    class GpuWork {
    public:
        // The name lives as long as the shader library.
        void AddPipeline(std::string_view name) {
            frames.front().pipelines.push_back(name);
        }
        void AddTexture() {
            frames.front().textures++;
        }
        void AddUpload(uint64_t bytes) {
            frames.front().uploaded += bytes;
        }
        void NextFrame() {
            std::ranges::rotate(frames, frames.end() - 1);
            Frame& next = frames.front();
            next.pipelines.clear();
            next.textures = 0;
            next.uploaded = 0;
        }

        std::string Describe() const {
            constexpr size_t kNames = 4;
            std::string names;
            size_t pipelines = 0;
            uint32_t textures = 0;
            uint64_t uploaded = 0;
            for (const Frame& frame : frames) {
                for (const std::string_view name : frame.pipelines) {
                    if (pipelines++ < kNames) {
                        names.append(names.empty() ? " (" : ", ").append(name);
                    }
                }
                textures += frame.textures;
                uploaded += frame.uploaded;
            }
            if (!names.empty()) {
                names += pipelines > kNames ? ", ...)" : ")";
            }
            char megabytes[32];
            std::snprintf(megabytes, sizeof(megabytes), "%.1f MB", static_cast<double>(uploaded) / (1 << 20));
            return std::to_string(pipelines) + " new pipelines" + names + ", " + std::to_string(textures) +
                   " new textures, " + megabytes + " sent";
        }

    private:
        struct Frame {
            std::vector<std::string_view> pipelines;
            uint32_t textures = 0;
            uint64_t uploaded = 0;
        };
        // The frame being built and the two that the driver may still work on.
        std::array<Frame, 3> frames;
    };
}
