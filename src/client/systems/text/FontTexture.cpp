#include "client/systems/text/FontTexture.hpp"
#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/text/McFont.hpp"

#include <algorithm>
#include <cstddef>

namespace perlin::ui {
    void SyncFontTexture(RenderContext& renderer, const McFont& font, FontTexture& texture) {
        const bool current = texture.handle && texture.version == font.Version();
        if (current && texture.revision == font.Revision())
            return;
        const int stride = font.AtlasWidth() * 4;
        const auto update = [&](const McFont::Area& area) {
            const uint8_t* pixels = font.Atlas().data() +
                                    static_cast<size_t>(area.y) * static_cast<size_t>(stride) +
                                    static_cast<size_t>(area.x) * 4;
            return area.w == 0 ||
                   renderer.UiUpdateTexture(texture.handle, area.x, area.y, area.w, area.h, pixels, stride);
        };
        // Expired dirty history and failed partial uploads both require the whole atlas.
        const auto areas = current ? font.DirtyAreas(texture.revision) : std::nullopt;
        const bool updated = current && ((areas && std::ranges::all_of(*areas, update)) ||
                                         update({0, 0, font.AtlasWidth(), font.AtlasHeight()}));
        if (!updated) {
            if (texture.handle)
                renderer.UiDestroyTexture(texture.handle);
            texture.handle =
                renderer.UiCreateTexture(font.AtlasWidth(), font.AtlasHeight(), font.Atlas().data(), false);
            texture.version = font.Version();
        }
        texture.revision = font.Revision();
    }
}
