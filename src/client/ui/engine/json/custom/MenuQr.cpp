#include "client/ui/engine/json/custom/MenuQr.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/json/custom/QrSymbol.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/packing.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        using Pixel = std::array<std::uint8_t, 4>;
        Pixel opaque(glm::vec4 color) {
            return { static_cast<std::uint8_t>(255.f * color.r),
                     static_cast<std::uint8_t>(255.f * color.g),
                     static_cast<std::uint8_t>(255.f * color.b),
                     255 };
        }
        class QrRenderer final : public HudPainter {
        public:
            explicit QrRenderer(HudRenderServices services) : HudPainter(services) {
            }
            ~QrRenderer() override {
                this->release();
            }

        private:
            void release() {
                if (this->mTexture != UiTextureId{}) this->mServices.mUi.mBackend.destroy(this->mTexture);
                this->mTexture = {};
                this->mSide = 0;
            }
            void paint(const CustomContext& context, float) override {
                const auto found = context.mProperties.mValues.find(fnv1a32Hash("#qr_code_content"));
                const auto* content =
                    found == context.mProperties.mValues.end() ? nullptr : std::get_if<std::string>(&found->second);
                if (!content || content->empty() || content->size() > QrSymbol::MaxBytes) {
                    this->release();
                    this->mContent.clear();
                    this->mSymbol.reset();
                    return;
                }
                const bool changed = *content != this->mContent;
                if (changed) {
                    this->mContent = *content;
                    this->mSymbol = QrSymbol::encode(*content, this->mServices.mSwitches.mQrCorrection);
                }
                if (!this->mSymbol) {
                    this->release();
                    return;
                }
                const auto side = static_cast<unsigned>(this->mSymbol->mSide);
                const auto dark =
                    opaque(hudColor(context, "foreground_color", glm::unpackUnorm4x8(this->mServices.mSwitches.mQrForeground)));
                const auto light =
                    opaque(hudColor(context, "background_color", glm::unpackUnorm4x8(this->mServices.mSwitches.mQrBackground)));
                if (this->mSide != side) this->release();
                const bool allocate = this->mTexture == UiTextureId{};
                if (allocate) {
                    this->mTexture = this->mServices.mUi.mBackend.createTextureArray(
                        {
                            { side, side },
                            1, UiPixelFormat::Rgba8
                    }
                    );
                    if (this->mTexture == UiTextureId{}) return;
                    this->mSide = side;
                }
                if (changed || allocate || this->mDark != dark || this->mLight != light) {
                    std::vector<Pixel> pixels;
                    pixels.reserve(this->mSymbol->mModules.size());
                    for (auto module : this->mSymbol->mModules)
                        pixels.push_back(module ? dark : light);
                    this->mServices.mUi.mBackend.writeTexture(
                        this->mTexture,
                        0,
                        {
                            { 0,    0    },
                            { side, side }
                    },
                        std::as_bytes(std::span(pixels))
                    );
                    this->mDark = dark;
                    this->mLight = light;
                }
                this->mask(this->mTexture, context.mRect);
            }
            UiTextureId mTexture{};
            unsigned mSide{};
            std::string mContent{};
            std::optional<QrSymbol> mSymbol{};
            Pixel mDark{}, mLight{};
        };
    } // namespace
    void registerMenuQr(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("qr_code_renderer", [services] { return std::make_unique<QrRenderer>(services); });
    }
} // namespace perlin::ui::engine::json
