#include "client/platform/EmbeddedProvider.hpp"
#include "util/Resources.hpp"

#include <cstring>

#if defined(_MSC_VER)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

extern "C" const char* const perlin_embedded_names[];
#else
struct PerlinEmbeddedFile {
    const char* name;
    const uint8_t* begin;
    const uint8_t* end;
};
extern "C" const PerlinEmbeddedFile perlin_embedded_files[];
#endif
extern "C" const size_t perlin_embedded_count;

namespace perlin {
    namespace {
        bool FindEmbeddedResource(const char* name, const uint8_t** data, size_t* size) {
            for (size_t i = 0; i < perlin_embedded_count; ++i) {
#if defined(_MSC_VER)
                if (std::strcmp(perlin_embedded_names[i], name) != 0)
                    continue;
                // PerlinEmbed.cmake assigns one-based RCDATA identifiers in name table order.
                const auto resourceId = MAKEINTRESOURCEW(i + 1);
                HRSRC resource = FindResourceW(nullptr, resourceId, reinterpret_cast<LPCWSTR>(RT_RCDATA));
                if (!resource)
                    return false;
                HGLOBAL handle = LoadResource(nullptr, resource);
                if (!handle)
                    return false;
                *data = static_cast<const uint8_t*>(LockResource(handle));
                *size = SizeofResource(nullptr, resource);
                return *data != nullptr;
#else
                const auto& file = perlin_embedded_files[i];
                if (std::strcmp(file.name, name) != 0)
                    continue;
                *data = file.begin;
                *size = static_cast<size_t>(file.end - file.begin);
                return true;
#endif
            }
            return false;
        }
    }

    void RegisterEmbeddedResources() {
        resources::SetProvider(&FindEmbeddedResource);
    }
}
