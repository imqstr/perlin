#include "client/systems/text/FontTexture.hpp"
#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/text/McFont.hpp"

#include <cstddef>

namespace perlin::ui {
    void SyncFontTexture(RenderContext& renderer, const McFont& font, FontTexture& texture) {
        const bool current = texture.handle && texture.version == font.Version();
        if (current && texture.revision == font.Revision())
            return;
        const int stride = font.AtlasWidth() * 4;
        const auto update = [&](int x, int y, int width, int height) {
            const uint8_t* pixels = font.Atlas().data() +
                                    static_cast<size_t>(y) * static_cast<size_t>(stride) +
                                    static_cast<size_t>(x) * 4;
            return renderer.UiUpdateTexture(texture.handle, x, y, width, height, pixels, stride);
        };
        int x = 0, y = 0, width = 0, height = 0;
        // Expired dirty history and failed partial uploads both require the whole atlas.
        const bool updated = current && ((font.DirtySince(texture.revision, x, y, width, height) &&
                                          (width == 0 || height == 0 || update(x, y, width, height))) ||
                                         update(0, 0, font.AtlasWidth(), font.AtlasHeight()));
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
