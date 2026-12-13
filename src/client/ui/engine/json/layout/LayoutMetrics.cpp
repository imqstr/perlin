#include "client/ui/engine/json/layout/LayoutEngine.hpp"

#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LabelLayout.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <glm/vec2.hpp>
#include <string>
#include <string_view>
#include <variant>
namespace perlin::ui::engine::json {
    void LayoutEngine::useResources(IUiAssets& assets, text::FontSystem& fonts) {
        this->mAssets = &assets;
        this->mFonts = &fonts;
        this->sync();
        for (ControlIndex i{}; i < this->mSlots.size(); ++i)
            if (this->mTree.alive(i) && this->mSlots[i].mNeedsNatural) {
                this->mSlots[i].mSpriteAspectSize.reset();
                this->mTree.node(i).mLayoutDirty = true;
            }
    }
    void LayoutEngine::natural(ControlIndex id, glm::vec2 available, float wrap) {
        auto& slot = this->mSlots[id];
        slot.mRetryAsset = false;
        const auto previous = slot.mNatural;
        slot.mNatural = {};
        slot.mResult.mNaturalUnavailable = true;
        const auto type = this->mTree.node(id).mType;
        auto textValue = [&](std::string_view key) {
            const auto v = this->mTree.property(id, key);
            return v.string() ? *v.string() : std::string{};
        };
        if (type == ControlType::Image || type == ControlType::ImageCycler) {
            const auto path = textValue("texture");
            if (path != slot.mNaturalTexture) slot.mSpriteAspectSize.reset();
            slot.mNaturalTexture = path;
            const auto info = this->mAssets ? this->mAssets->texture(path) : UiTextureInfo{};
            slot.mRetryAsset = info.mStatus == UiAssetStatus::Pending;
            if (info.mStatus == UiAssetStatus::Ready) {
                slot.mNatural = layoutSize(glm::vec2(info.mSize));
                slot.mResult.mNaturalUnavailable = false;
            }
        } else if ((type == ControlType::Label || type == ControlType::LabelCycler) && this->mFonts) {
            slot.mNatural =
                layoutSize(labelLayout(this->mTree, id, *this->mFonts, wrap, 0.f, 0xffffffffU, slot.mDisplayText).mSize);
            slot.mResult.mNaturalUnavailable = false;
        } else if (!slot.mNaturalOverride && type != ControlType::Label && type != ControlType::LabelCycler) {
            slot.mNatural = available;
            slot.mResult.mNaturalUnavailable = false;
        }
        if (slot.mNaturalOverride) {
            for (int a{}; a < 2; ++a)
                slot.mNatural[a] = std::max(slot.mNatural[a], (*slot.mNaturalOverride)[a]);
            slot.mResult.mNaturalUnavailable = false;
        }
        if (previous != slot.mNatural) slot.mSpriteAspectSize.reset();
    }
} // namespace perlin::ui::engine::json
