#include "client/ui/engine/json/custom/HudRenderers.hpp"
#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/custom/HudDetails.hpp"
#include "client/ui/engine/json/custom/HudOverlays.hpp"
#include "client/ui/engine/json/custom/HudStatus.hpp"
#include <cmath>
#include <glm/vec2.hpp>
#include <memory>
#include <string_view>
namespace perlin::ui::engine::json {
    namespace {
        class Cursor final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                const auto* h = c.mInputs.mHud;
                if (!c.mTransient || !(c.mAlpha > 0.f) || !h || h->mHideGui || !h->mFirstPerson) return;
                const auto& p = h->mPresentation;
                const auto mode = p.mMode == HudGameMode::Default ? p.mWorldMode : p.mMode;
                if (!p.mPlayerPresent || p.mPlayerRemoved || !p.mShowCrosshair || mode == HudGameMode::Spectator) return;
                if (p.mFreeAim && !(p.mUsingHeldItem && p.mHeldItem != HudAimItem::Other) && !p.mChargedProjectile) return;
                const auto sprite = this->texture("textures/ui/cross_hair");
                if (sprite.mStatus != UiAssetStatus::Ready) return;
                constexpr glm::vec2 Size{ 16, 16 };
                const auto offset = (hudExtent(c) - c.mRect.mSize) * .5f;
                const UiRect rect{
                    { std::trunc(offset.x), std::trunc(offset.y) },
                    Size
                };
                bool cancel{};
                auto& events = this->mServices.mUi.mEvents;
                if (events.wants(UiEventKind::Crosshair)) events.crosshair(*c.mTransient, rect, cancel);
                if (!cancel) this->image(sprite.mHandle, rect, { 0, 0, 1, 1 }, 0xffffffffu, UiMaterial::InvertBlend);
            }
        };
    } // namespace
    bool nativeHudEvent(std::string_view renderer, HudControlRole role) {
        return (renderer == "cursor_renderer" && role == HudControlRole::Crosshair)
               || (renderer == "hover_text_renderer" && role == HudControlRole::HoverBox)
               || (renderer == "flying_item_renderer" && role == HudControlRole::FlyingItems)
               || (renderer == "mob_effects_renderer" && role == HudControlRole::MobEffects);
    }
    void registerHudRenderers(CustomRendererRegistry& registry, HudRenderServices services) {
        registerHudStatus(registry, services);
        registerHudDetails(registry, services);
        registerHudOverlays(registry, services);
        registry.add("cursor_renderer", [services] { return std::make_unique<Cursor>(services); });
    }
} // namespace perlin::ui::engine::json
