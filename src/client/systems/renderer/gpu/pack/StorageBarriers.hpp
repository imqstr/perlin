#pragma once
#include <conduit/device.hpp>
#include <span>
#include <algorithm>
#include <array>

namespace perlin::gpu::pack_detail {
    template <class List> constexpr bool BatchImageWrites(conduit::api backend) {
        if constexpr (requires { List::supports_storage_transition(backend); })
            return List::supports_storage_transition(backend);
        return false;
    }

    // The next layout change already orders the write. Only another storage
    // binding in the same state needs an explicit dependency. Track physical
    // textures so two image names referring to one target share the dependency.
    template <size_t Capacity> class PendingImageWrites {
    public:
        bool add(conduit::texture_handle texture) {
            if (std::find(handles.begin(), handles.begin() + count, texture) != handles.begin() + count)
                return true;
            if (count == Capacity)
                return false;
            handles[count++] = texture;
            return true;
        }
        bool consume(conduit::texture_handle texture) {
            for (size_t i = 0; i < count; ++i)
                if (handles[i] == texture) {
                    handles[i] = handles[--count];
                    return true;
                }
            return false;
        }
        void clear() {
            count = 0;
        }

    private:
        std::array<conduit::texture_handle, Capacity> handles{};
        size_t count = 0;
    };

    // Perlin can also be built against an older upstream Conduit checkout.
    template <class List>
    void StorageBarriers(List& list, std::span<const conduit::texture_handle> textures,
                         std::span<const conduit::buffer_handle> buffers) {
        if (textures.empty() && buffers.empty())
            return;
        if constexpr (requires { list.uav_barriers(textures, buffers); }) {
            list.uav_barriers(textures, buffers);
        } else {
            for (auto texture : textures)
                list.uav_barrier(texture);
            for (auto buffer : buffers)
                list.uav_barrier(buffer);
        }
    }
}
