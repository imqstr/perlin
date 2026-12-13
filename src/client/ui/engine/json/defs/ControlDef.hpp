#pragma once
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/expr/ExprCompiler.hpp"
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    enum class ControlType : std::uint8_t {
        Invalid,
        Button,
        Custom,
        CollectionPanel,
        Dropdown,
        EditBox,
        Factory,
        Grid,
        Image,
        InputPanel,
        Label,
        Panel,
        Screen,
        ScrollbarBox,
        ScrollTrack,
        ScrollView,
        SelectionWheel,
        Slider,
        SliderBox,
        StackPanel,
        Toggle,
        ImageCycler,
        LabelCycler,
        GridPageIndicator,
        TooltipTrigger
    };
    enum class ComponentKind : std::uint8_t {
        Button,
        CustomRender,
        Collection,
        Dropdown,
        TextEdit,
        Factory,
        Grid,
        Sprite,
        Gesture,
        Text,
        Screen,
        ScrollView,
        SelectionWheel,
        Slider,
        SliderBox,
        StackPanel,
        Toggle,
        ImageCycling,
        TextCycling,
        PageIndicatorGrid,
        TooltipTrigger,
        Focus,
        Input,
        Sound,
        Tts,
        Animations,
        FocusContainer,
        ToggleGroup,
        SliderGroup,
        CollectionItem,
        GridItem,
        TtsContainer,
        DebugRenderer,
        Layout,
        DataBinding,
        Count
    };
    using ComponentMask = std::bitset<static_cast<std::size_t>(ComponentKind::Count)>;
    using ControlPrograms = std::map<std::string, std::shared_ptr<const ExprProgram>, std::less<>>;
    struct BindingSlotDef {
        DefValue mRecord{};
        std::string mType{}, mCondition{};
        std::uint32_t mName{}, mOverride{};
    };
    [[nodiscard]] std::vector<BindingSlotDef> compileBindingSlots(const DefValue& entries);
    struct ControlPropertyDef {
        std::string mKey{};
        DefValue mValue{};
        bool mScoped{};
    };
    struct ControlDef {
        ControlType mType{};
        ComponentMask mComponents{};
        DefValue mFields{};
        DefValue mBindings{};
        std::vector<BindingSlotDef> mBindingSlots{};
        DefValue mAnimations{};
        DefValue mFactory{};
        DefValue mCollectionTemplate{};
        ControlPrograms mExpressions{};
        std::vector<ControlPropertyDef> mProperties{};
        std::vector<std::pair<std::string, DefValue>> mChildren{};
        std::size_t mInvalidChildren{};
    };
    [[nodiscard]] ControlType controlType(std::string_view name);
    [[nodiscard]] ComponentMask componentMask(ControlType type, const DefValue& fields);
    [[nodiscard]] ControlDef compileControl(const DefValue& fields);
    class ControlCatalogue {
    public:
        void add(const DefValue& fields);
        [[nodiscard]] const ControlDef* find(const DefValue& fields) const;
        [[nodiscard]] bool limited() const {
            return this->mLimited;
        }

    private:
        std::map<const DefValue::Object*, ControlDef> mCompiled{};
        std::size_t mWork{};
        bool mLimited{};
    };
} // namespace perlin::ui::engine::json
