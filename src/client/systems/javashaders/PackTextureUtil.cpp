#include "client/systems/javashaders/PackTextureUtil.hpp"

namespace perlin::jshader {
    namespace {
        bool FlagIsTrue(std::string_view meta, std::string_view quotedKey) {
            const size_t at = meta.find(quotedKey);
            if (at == std::string_view::npos)
                return false;
            const size_t colon = meta.find(':', at);
            if (colon == std::string_view::npos)
                return false;
            const size_t value = meta.find("true", colon);
            return value != std::string_view::npos && value < meta.find_first_of(",}", colon);
        }
    }

    SamplerFlags ParseSamplerFlags(std::string_view mcmeta) {
        return {FlagIsTrue(mcmeta, "\"blur\""), FlagIsTrue(mcmeta, "\"clamp\"")};
    }

    std::string StripLeadingSlashes(std::string_view path) {
        const size_t first = path.find_first_not_of('/');
        return std::string(first == std::string_view::npos ? std::string_view() : path.substr(first));
    }

    std::vector<uint8_t> GenerateNoise(int resolution) {
        constexpr size_t channels = 4;
        constexpr size_t alphaChannel = 3;
        const auto side = static_cast<size_t>(resolution);
        std::vector<uint8_t> pixels(side * side * channels);

        // Advance xorshift64 even for opaque alpha to preserve the RGB sequence.
        uint64_t state = 0x9E3779B97F4A7C15ull;
        for (size_t i = 0; i < pixels.size(); i++) {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            pixels[i] = (i % channels == alphaChannel) ? 255 : static_cast<uint8_t>(state >> 56);
        }
        return pixels;
    }

}
