#pragma once
#include "client/systems/resources/TextureLoader.hpp"

#include <stb_image.h>
#include <limits>
#include <map>
#include <string>
#include <utility>

namespace perlin::ui {
    // Decode ordinary button art on the download worker. Large images stay on
    // the demand path so hidden controls cannot trigger large speculative allocations.
    inline Texture PrepareFormImage(const std::string& bytes) {
        Texture result;
        if (bytes.empty() || bytes.size() > std::numeric_limits<int>::max())
            return result;
        const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
        int w = 0, h = 0, channels = 0;
        if (stbi_info_from_memory(data, static_cast<int>(bytes.size()), &w, &h, &channels) && w > 0 &&
            h > 0 && w <= 1024 && h <= 1024)
            LoadTextureMemory(data, bytes.size(), result);
        return result;
    }

    // Access under the same lock as the encoded images. Each URL is published
    // once per epoch. The backend owns the pixels after the first upload.
    class PreparedFormImages {
    public:
        explicit PreparedFormImages(size_t limit = 16 * 1024 * 1024) : limit(limit) {}

        void Store(const std::string& url, Texture&& image) {
            const size_t size = image.pixels.size();
            if (size && size <= limit - used && images.try_emplace(url, std::move(image)).second)
                used += size;
        }

        bool Take(const std::string& url, Texture& image) {
            auto it = images.find(url);
            if (it == images.end())
                return false;
            used -= it->second.pixels.size();
            image = std::move(it->second);
            images.erase(it);
            return true;
        }

        void Clear() {
            images.clear();
            used = 0;
        }

    private:
        std::map<std::string, Texture> images;
        size_t used = 0;
        size_t limit;
    };
}
