#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include <memory>
#include <span>
#include <string_view>
namespace perlin::ui::engine::content {
    struct UiDocumentSet;
    struct FontData;
    struct StringTable;
} // namespace perlin::ui::engine::content
namespace perlin::ui::engine {
    struct UiContentSet {
        std::shared_ptr<const content::UiDocumentSet> mDocuments{};
        std::shared_ptr<const content::FontData> mFonts{};
        std::shared_ptr<const content::StringTable> mStrings{};
    };
    class UiSystem {
    public:
        explicit UiSystem(UiServices& services, UiBehaviourSwitches switches = {});
        ~UiSystem();
        void setContent(UiContentSet content);
        // True when the published content defines `name` as a screen. A push of an
        // unknown name is accepted and builds nothing, so callers check first when
        // they need to distinguish "not authored" from "authored but empty".
        [[nodiscard]] bool hasScreen(std::string_view name) const;
        // True once a content generation has been published. A push may precede
        // publication, so callers validate names only when this is true.
        [[nodiscard]] bool contentPublished() const;
        UiScreenId pushScreen(std::string_view name, std::unique_ptr<json::IScreenLogic> logic);
        void popScreen(UiScreenId screen);
        void input(std::span<const UiInputEvent> events);
        void update(const UiFrameInputs& inputs);

    private:
        struct State;
        std::unique_ptr<State> mState{};
    };
} // namespace perlin::ui::engine
