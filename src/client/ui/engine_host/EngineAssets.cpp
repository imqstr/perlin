#include "client/ui/engine_host/EngineHost.hpp"

#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/systems/sprites/UiTextureMeta.hpp"

#include <algorithm>
#include <memory>
#include <cstdint>
#include <string>
#include <string_view>

namespace perlin::ui::engine_host {
    namespace {
        // The draw contract samples premultiplied RGBA for ordinary images.
        void premultiply(Texture& image) {
            for (std::size_t i = 0; i + 3 < image.pixels.size(); i += 4) {
                const auto alpha = static_cast<std::uint32_t>(image.pixels[i + 3]);
                if (alpha == 255) continue;
                image.pixels[i] = static_cast<unsigned char>((image.pixels[i] * alpha + 127) / 255);
                image.pixels[i + 1] = static_cast<unsigned char>((image.pixels[i + 1] * alpha + 127) / 255);
                image.pixels[i + 2] = static_cast<unsigned char>((image.pixels[i + 2] * alpha + 127) / 255);
            }
        }
    } // namespace

    void bindPerlinItemIcons(EngineItemIcons& icons, ::perlin::ui::UiAssets& images, EngineAssets& assets) {
        icons.mLookup = [&images, &assets](const engine::ItemIconKey& key, engine::ItemIcon& out) {
            if (key.mItem.empty()) return false;
            ::perlin::Texture icon;
            if (!images.ItemIcon(key.mItem, icon) || icon.pixels.empty()) return false;
            const auto ref = assets.registerImage("icon:" + key.mItem, icon);
            if (!ref.mPage) return false;
            out.mTexture = ref;
            out.mUvRect = { 0.F, 0.F, 1.F, 1.F };
            return true;
        };
    }
    void bindPerlinPreviews(EnginePreviewService& previews, ::perlin::ui::UiAssets& images, EngineAssets& assets) {
        // Model previews (paper doll, inventory player, horse) are rendered by the
        // client into the shared head cache. The engine only knows an opaque
        // subject, so the driver names the cached entry and this binding resolves
        // it; the engine never has to know how a model is drawn.
        previews.mResolve = [&previews, &images, &assets](const engine::PreviewRequest& request)
            -> std::optional<engine::UiTextureHandle> {
            const std::string key = previews.resolveKey(request);
            if (key.empty()) return std::nullopt;
            ::perlin::Texture head;
            if (!images.Head(key, head) || head.pixels.empty()) return std::nullopt;
            const auto ref = assets.registerImage("preview:" + key, head);
            if (!ref.mPage) return std::nullopt;
            return ref;
        };
    }

    std::unique_ptr<engine::IUiAssets> createPerlinAssets(RenderContext& renderer, PerlinUiBackend& backend) {
        return std::make_unique<EngineAssets>(renderer, backend, ::perlin::ui::UiAssets::Instance());
    }

    EngineAssets::EngineAssets(RenderContext& renderer, PerlinUiBackend& backend, ::perlin::ui::UiAssets& images)
        : mRenderer(renderer), mBackend(backend), mImages(images), mGeneration(images.Generation()) {
    }
    EngineAssets::~EngineAssets() = default;
    void EngineAssets::invalidate() {
        // Walk the page map, not the decode cache: font pages are registered
        // without ever appearing in the cache, and freeing only cache entries would
        // leak their GPU storage for the lifetime of the runtime.
        for (const auto& [path, ref] : mPages) {
            if (!ref.mPage) continue;
            const auto texture = mBackend.gpuTexture(ref.mPage);
            if (texture) mRenderer.UiDestroyTexture(texture);
        }
        mDecoded.clear();
        mPages.clear();
        mGeneration = mImages.Generation();
    }
    engine::content::TextureRef EngineAssets::registerImage(std::string_view path, const ::perlin::Texture& image) {
        if (path.empty() || image.pixels.empty() || image.width <= 0 || image.height <= 0)
            return {};
        const auto key = std::string(path);
        if (const auto it = mPages.find(key); it != mPages.end()) return it->second;
        ::perlin::Texture copy = image;
        premultiply(copy);
        const auto handle = mRenderer.UiCreateTexture(
            copy.width, copy.height, copy.pixels.data(), true, false
        );
        if (!handle) return {};
        const auto page = mBackend.page(handle, { static_cast<unsigned>(copy.width), static_cast<unsigned>(copy.height) });
        if (!page) {
            mRenderer.UiDestroyTexture(handle);
            return {};
        }
        engine::content::TextureRef ref{ page, 0 };
        mPages.emplace(key, ref);
        return ref;
    }
    engine::UiTextureInfo EngineAssets::texture(std::string_view path) {
        if (path.empty()) return {};
        const auto key = std::string(path);
        if (const auto it = mDecoded.find(key); it != mDecoded.end()) return it->second;
        engine::UiTextureInfo info{};
        ::perlin::Texture image;
        if (!mImages.Image(key, image) || image.pixels.empty()) {
            // Sprite sheets and item art live under their own roots; a failed
            // lookup is reported as missing so the engine can drop the quad.
            mDecoded.emplace(key, info);
            return info;
        }
        const auto ref = this->registerImage(key, image);
        if (!ref.mPage) {
            mDecoded.emplace(key, info);
            return info;
        }
        info.mHandle = ref;
        info.mSize = { static_cast<unsigned>(image.width), static_cast<unsigned>(image.height) };
        info.mStatus = engine::UiAssetStatus::Ready;
        const auto sidecar = mImages.Sidecar(key);
        if (sidecar.present && sidecar.nine) {
            info.mNineSlice = engine::NineSlice{
                { sidecar.slice[0], sidecar.slice[1], sidecar.slice[2], sidecar.slice[3] },
                { static_cast<float>(sidecar.baseW), static_cast<float>(sidecar.baseH) }
            };
        }
        mDecoded.emplace(key, info);
        return info;
    }
    std::optional<engine::content::TextureRef>
    EngineAssets::fontPage(const engine::content::FontPageKey& key) {
        if (key.mPath.empty()) return std::nullopt;
        const auto found = mPages.find(key.mPath);
        if (found != mPages.end()) return found->second;
        ::perlin::Texture image;
        if (!mImages.Image(key.mPath, image) || image.pixels.empty()) return std::nullopt;
        const auto ref = this->registerImage(key.mPath, image);
        if (!ref.mPage) return std::nullopt;
        return ref;
    }
} // namespace perlin::ui::engine_host
