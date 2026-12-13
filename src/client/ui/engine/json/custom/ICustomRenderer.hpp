#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "client/ui/engine/util/UniqueFunction.hpp"
namespace perlin::ui::engine::json {
    struct CustomContext {
        const UiFrameInputs& mInputs;
        const PropertyBag& mProperties;
        const ControlTree* mTree{};
        ControlIndex mControl{ NoControl };
        DrawContext* mTransient{};
        UiRect mRect{};
        UiRect mClip{};
        float mAlpha{ 1.f };
        std::vector<std::uint32_t>* mScreenEvents{};
    };
    class ICustomRenderer {
    public:
        virtual ~ICustomRenderer() = default;
        virtual void update(float dt, const CustomContext& context) = 0;
        virtual void draw(DrawContext& draw, const UiRect& rect) = 0;
    };
    class CustomRendererRegistry {
    public:
        void add(std::string_view name, UniqueFunction<std::unique_ptr<ICustomRenderer>()> factory);
        [[nodiscard]] std::unique_ptr<ICustomRenderer> create(std::string_view name) const;

    private:
        mutable std::unordered_map<std::string, UniqueFunction<std::unique_ptr<ICustomRenderer>()>> mFactories{};
    };
} // namespace perlin::ui::engine::json
