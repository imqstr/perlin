#pragma once
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    using ControlIndex = std::uint32_t;
    inline constexpr ControlIndex NoControl = std::numeric_limits<ControlIndex>::max();
    struct ButtonComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Button };
        DefValue mDefaultControl{};
        DefValue mHoverControl{};
        DefValue mPressedControl{};
        DefValue mLockedControl{};
    };
    struct CustomRenderComponent {
        static constexpr ComponentKind Kind{ ComponentKind::CustomRender };
        DefValue mRenderer{};
    };
    struct CollectionComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Collection };
        DefValue mCollectionName{};
    };
    struct DropdownComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Dropdown };
        DefValue mDropdownName{};
        DefValue mDropdownContentControl{};
        DefValue mDropdownArea{};
    };
    struct TextEditComponent {
        static constexpr ComponentKind Kind{ ComponentKind::TextEdit };
        DefValue mTextBoxName{};
        DefValue mTextType{};
        DefValue mMaxLength{};
        DefValue mTextControl{};
    };
    struct FactoryComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Factory };
        DefValue mFactory{};
        DefValue mControlIds{};
        DefValue mControlName{};
        DefValue mFactoryVariables{};
    };
    struct GridComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Grid };
        DefValue mGridDimensions{};
        DefValue mMaximumGridItems{};
        DefValue mGridItemTemplate{};
        DefValue mGridFillDirection{};
    };
    struct SpriteComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Sprite };
        DefValue mTexture{};
        DefValue mUv{};
        DefValue mUvSize{};
        DefValue mColor{};
        DefValue mNinesliceSize{};
        DefValue mTiled{};
    };
    struct GestureComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Gesture };
        DefValue mGestureTrackingButton{};
    };
    struct TextComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Text };
        DefValue mText{};
        DefValue mFontType{};
        DefValue mFontScaleFactor{};
        DefValue mColor{};
        DefValue mLocalize{};
    };
    struct ScreenComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Screen };
        DefValue mRenderOnlyWhenTopmost{};
        DefValue mAbsorbsInput{};
    };
    struct ScrollViewComponent {
        static constexpr ComponentKind Kind{ ComponentKind::ScrollView };
        DefValue mScrollSpeed{};
        DefValue mScrollContent{};
        DefValue mScrollViewPort{};
    };
    struct SelectionWheelComponent {
        static constexpr ComponentKind Kind{ ComponentKind::SelectionWheel };
        DefValue mSliceCount{};
        DefValue mInnerRadius{};
        DefValue mOuterRadius{};
        DefValue mStateControls{};
    };
    struct SliderComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Slider };
        DefValue mSliderName{};
        DefValue mSliderSteps{};
        DefValue mSliderDirection{};
    };
    struct SliderBoxComponent {
        static constexpr ComponentKind Kind{ ComponentKind::SliderBox };
        DefValue mIndentControl{};
        DefValue mDefaultControl{};
    };
    struct StackPanelComponent {
        static constexpr ComponentKind Kind{ ComponentKind::StackPanel };
        DefValue mOrientation{};
        DefValue mUseChildAnchors{};
        DefValue mUsePriority{};
    };
    struct ToggleComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Toggle };
        DefValue mToggleName{};
        DefValue mToggleDefaultState{};
        DefValue mRadioToggleGroup{};
    };
    struct ImageCyclingComponent {
        static constexpr ComponentKind Kind{ ComponentKind::ImageCycling };
        DefValue mImages{};
    };
    struct TextCyclingComponent {
        static constexpr ComponentKind Kind{ ComponentKind::TextCycling };
        DefValue mTextLabels{};
    };
    struct PageIndicatorGridComponent {
        static constexpr ComponentKind Kind{ ComponentKind::PageIndicatorGrid };
        DefValue mGridItemWhenCurrent{};
        DefValue mGridItemWhenNotCurrent{};
    };
    struct TooltipTriggerComponent {
        static constexpr ComponentKind Kind{ ComponentKind::TooltipTrigger };
        DefValue mTooltipName{};
        DefValue mTooltipArea{};
    };
    struct FocusComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Focus };
        DefValue mFocusIdentifier{};
        DefValue mFocusEnabled{};
    };
    struct InputComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Input };
        DefValue mButtonMappings{};
    };
    struct SoundComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Sound };
        DefValue mSoundName{};
        DefValue mSounds{};
    };
    struct TtsComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Tts };
        DefValue mTtsName{};
    };
    struct AnimationsComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Animations };
        DefValue mAnims{};
    };
    struct FocusContainerComponent {
        static constexpr ComponentKind Kind{ ComponentKind::FocusContainer };
        DefValue mFocusContainer{};
        DefValue mFocusContainerCustom{};
    };
    struct ToggleGroupComponent {
        static constexpr ComponentKind Kind{ ComponentKind::ToggleGroup };
        DefValue mToggleManageGroups{};
        DefValue mToggleManagerBehavior{};
    };
    struct SliderGroupComponent {
        static constexpr ComponentKind Kind{ ComponentKind::SliderGroup };
        DefValue mSliderManageGroups{};
        DefValue mSliderManagerBehavior{};
    };
    struct CollectionItemComponent {
        static constexpr ComponentKind Kind{ ComponentKind::CollectionItem };
        DefValue mCollectionIndex{};
        DefValue mIgnoreCollectionItem{};
    };
    struct GridItemComponent {
        static constexpr ComponentKind Kind{ ComponentKind::GridItem };
        DefValue mGridPosition{};
    };
    struct TtsContainerComponent {
        static constexpr ComponentKind Kind{ ComponentKind::TtsContainer };
        DefValue mTtsSectionContainer{};
    };
    struct DebugRendererComponent {
        static constexpr ComponentKind Kind{ ComponentKind::DebugRenderer };
        DefValue mDebug{};
    };
    struct LayoutComponent {
        static constexpr ComponentKind Kind{ ComponentKind::Layout };
        DefValue mSize{};
        DefValue mOffset{};
        DefValue mMinSize{};
        DefValue mMaxSize{};
        DefValue mAnchorFrom{};
        DefValue mAnchorTo{};
    };
    struct DataBindingComponent {
        static constexpr ComponentKind Kind{ ComponentKind::DataBinding };
        DefValue mBindings{};
    };
    template <class T>
    class ComponentArray {
    public:
        [[nodiscard]] const T* get(ControlIndex index) const {
            return index < this->mSlots.size() && this->mSlots[index] != NoControl ? &this->mValues[this->mSlots[index]]
                                                                                   : nullptr;
        }
        void assign(ControlIndex index, T value) {
            if (index >= this->mSlots.size()) this->mSlots.resize(index + 1, NoControl);
            auto& slot = this->mSlots[index];
            if (slot != NoControl) {
                this->mValues[slot] = std::move(value);
                return;
            }
            slot = static_cast<ControlIndex>(this->mValues.size());
            this->mValues.push_back(std::move(value));
            this->mOwners.push_back(index);
        }
        void erase(ControlIndex index) {
            if (!this->get(index)) return;
            auto slot = this->mSlots[index];
            if (slot + 1 != this->mValues.size()) {
                this->mValues[slot] = std::move(this->mValues.back());
                this->mOwners[slot] = this->mOwners.back();
                this->mSlots[this->mOwners[slot]] = slot;
            }
            this->mValues.pop_back();
            this->mOwners.pop_back();
            this->mSlots[index] = NoControl;
        }

    private:
        std::vector<ControlIndex> mSlots{}, mOwners{};
        std::vector<T> mValues{};
    };
    using ComponentTables = std::tuple<
        ComponentArray<ButtonComponent>, ComponentArray<CustomRenderComponent>, ComponentArray<CollectionComponent>,
        ComponentArray<DropdownComponent>, ComponentArray<TextEditComponent>, ComponentArray<FactoryComponent>,
        ComponentArray<GridComponent>, ComponentArray<SpriteComponent>, ComponentArray<GestureComponent>,
        ComponentArray<TextComponent>, ComponentArray<ScreenComponent>, ComponentArray<ScrollViewComponent>,
        ComponentArray<SelectionWheelComponent>, ComponentArray<SliderComponent>, ComponentArray<SliderBoxComponent>,
        ComponentArray<StackPanelComponent>, ComponentArray<ToggleComponent>, ComponentArray<ImageCyclingComponent>,
        ComponentArray<TextCyclingComponent>, ComponentArray<PageIndicatorGridComponent>, ComponentArray<TooltipTriggerComponent>,
        ComponentArray<FocusComponent>, ComponentArray<InputComponent>, ComponentArray<SoundComponent>,
        ComponentArray<TtsComponent>, ComponentArray<AnimationsComponent>, ComponentArray<FocusContainerComponent>,
        ComponentArray<ToggleGroupComponent>, ComponentArray<SliderGroupComponent>, ComponentArray<CollectionItemComponent>,
        ComponentArray<GridItemComponent>, ComponentArray<TtsContainerComponent>, ComponentArray<DebugRendererComponent>,
        ComponentArray<LayoutComponent>, ComponentArray<DataBindingComponent>>;
    [[nodiscard]] bool componentProperty(ComponentMask mask, std::string_view key);
    void refreshComponents(ComponentTables& tables, ControlIndex index, ComponentMask mask, const DefValue::Object& fields);
    void eraseComponents(ComponentTables& tables, ControlIndex index);
} // namespace perlin::ui::engine::json
