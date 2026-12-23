#pragma once
#include <conduit/types.hpp>
#include <array>
#include <cstring>
#include <type_traits>

namespace perlin::gpu::pack_detail {
    template <size_t Slots> struct TextureSet {
        std::array<conduit::texture_handle, Slots> texture{};
        std::array<uint8_t, Slots> sampler{};
        std::array<conduit::texture_dim, Slots> dim{};

        bool operator==(const TextureSet& other) const {
            // Handle equality is exact. Compare whole arrays on platforms without padding.
            if constexpr (std::has_unique_object_representations_v<TextureSet>)
                return texture.front() == other.texture.front() &&
                       std::memcmp(this, &other, sizeof(*this)) == 0;
            return texture == other.texture && sampler == other.sampler && dim == other.dim;
        }
    };

    // Only cache keys owned by the group map. Rehash keeps their addresses
    // stable and clearing the map also clears its recent entries.
    template <class Set> struct TextureSetRef {
        const Set* set = nullptr;
        bool operator==(const TextureSetRef& other) const {
            return set == other.set || (set && other.set && *set == *other.set);
        }
    };
}
