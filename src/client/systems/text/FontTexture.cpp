#include "client/systems/text/FontTexture.hpp"
#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/text/McFont.hpp"

#include <algorithm>
#include <vector>

namespace perlin::ui {
    namespace {
        void CopyRect(const McFont& font, int x, int y, int width, int height, bool premultiply,
                      std::vector<uint8_t>& out) {
            const std::vector<uint8_t>& atlas = font.Atlas();
            const size_t atlasStride = static_cast<size_t>(font.AtlasWidth()) * 4;
            out.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
            for (int row = 0; row < height; row++) {
                const uint8_t* src =
                    atlas.data() + static_cast<size_t>(y + row) * atlasStride + static_cast<size_t>(x) * 4;
                uint8_t* dst = out.data() + static_cast<size_t>(row) * static_cast<size_t>(width) * 4;
                if (!premultiply) {
                    std::copy_n(src, static_cast<size_t>(width) * 4, dst);
                    continue;
                }
                for (int i = 0; i < width * 4; i += 4) {
                    const unsigned alpha = src[i + 3];
                    dst[i] = static_cast<uint8_t>((src[i] * alpha + 127) / 255);
                    dst[i + 1] = static_cast<uint8_t>((src[i + 1] * alpha + 127) / 255);
                    dst[i + 2] = static_cast<uint8_t>((src[i + 2] * alpha + 127) / 255);
                    dst[i + 3] = static_cast<uint8_t>(alpha);
                }
            }
        }

        bool TryUpdateRegion(RenderContext& renderer, const McFont& font, const FontTexture& texture,
                             bool premultiply, std::vector<uint8_t>& scratch) {
            int x = 0, y = 0, width = 0, height = 0;
            if (!font.DirtySince(texture.revision, x, y, width, height))
                return false;
            if (width == 0 || height == 0)
                return true;
            CopyRect(font, x, y, width, height, premultiply, scratch);
            return renderer.UiUpdateTexture(texture.handle, x, y, width, height, scratch.data(), width * 4);
        }
    }

    void SyncFontTexture(RenderContext& renderer, const McFont& font, FontTexture& texture,
                         bool premultiply) {
        static thread_local std::vector<uint8_t> scratch;
        if (texture.handle && texture.version == font.Version() && texture.revision == font.Revision())
            return;
        if (texture.handle && texture.version == font.Version() &&
            TryUpdateRegion(renderer, font, texture, premultiply, scratch)) {
            texture.revision = font.Revision();
            return;
        }

        // Expired dirty history and failed partial uploads both require a full copy.
        CopyRect(font, 0, 0, font.AtlasWidth(), font.AtlasHeight(), premultiply, scratch);
        if (texture.handle && texture.version == font.Version() &&
            renderer.UiUpdateTexture(texture.handle, 0, 0, font.AtlasWidth(), font.AtlasHeight(),
                                     scratch.data(), font.AtlasWidth() * 4)) {
            texture.revision = font.Revision();
            return;
        }
        if (texture.handle)
            renderer.UiDestroyTexture(texture.handle);
        texture.handle =
            renderer.UiCreateTexture(font.AtlasWidth(), font.AtlasHeight(), scratch.data(), false);
        texture.version = font.Version();
        texture.revision = font.Revision();
    }
}
