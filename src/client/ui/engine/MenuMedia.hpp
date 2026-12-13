#pragma once
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace perlin::ui::engine {
    struct MenuGifSource {
        std::uint64_t mRevision{};
        std::shared_ptr<const std::vector<std::byte>> mBytes{};
    };
    struct MenuProfileImage {
        std::uint64_t mRevision{};
        glm::uvec2 mSize{};
        std::shared_ptr<const std::vector<std::byte>> mRgba{};
    };
    struct MenuMediaState {
        std::map<std::string, MenuGifSource, std::less<>> mGifs{};
        std::map<std::string, MenuProfileImage, std::less<>> mProfiles{};
    };
} // namespace perlin::ui::engine
