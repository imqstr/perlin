#pragma once

#include "client/systems/diagnostics/report/Sender.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/TextEdit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace perlin::screen::report_form {
    inline constexpr const char* kPrivacyPage =
        "https://github.com/theperlinproject/perlin/blob/main/PRIVACY.md";

    enum class Field : uint8_t { None, Title, Description, Contact };
    enum class Target : uint8_t { None, Bug, Idea, Title, Description, Contact, Send, Close, Mine, Privacy };

    struct Box {
        float x = 0, y = 0, w = 0, h = 0;

        bool Contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };

    struct Layout {
        Box frame, mine, privacy, bug, idea, title, description, contact, send, close, sharing;
        std::array<Box, 5> choices;
        std::vector<std::string> notice;
        float headingTop = 0, noticeTop = 0;
        bool hasLog = false;
    };
    // A screen keyboard covers the lower half, so the whole form moves up until the raised field is free.
    Layout Arrange(int guiW, int guiH, const report::Setup& setup, bool sent, Field raised = Field::None,
                   bool sharingOpen = false);

    struct Pointer {
        float x = 0, y = 0, wheel = 0;
        bool pressed = false;
    };

    class Form {
    public:
        report::Draft draft;

        bool Type(const InputManager::Typed& typed);
        Target Point(const Layout& layout, const Pointer& pointer);
        void Focus(Field field);
        void Follow(const report::Status& status);

        Field Focused() const {
            return focus;
        }
        bool TakeSubmit();
        bool ApplySharingChoice(report::Sharing& saved, bool hasLog);
        bool SharingOpen() const {
            return sharingOpen;
        }
        ui::SceneDoc Draw(const Layout& layout, const report::Status& status, int guiW, int guiH, bool panel,
                          bool caretVisible, const report::Sharing& sharing = {}) const;

    private:
        std::string* TextOf(Field field);
        const std::string* TextOf(Field field) const;
        void MoveFocus(int step);
        void MoveLine(int step);
        void PlaceCaret(Field field, const Box& box, float x, float y);
        void DrawField(ui::SceneBuilder& scene, Field field, const Box& box, bool panel,
                       bool caretVisible) const;
        size_t FirstLine(size_t lines) const;
        void ShowCaret();

        Field focus = Field::None;
        ui::TextEdit editor;
        size_t caret = 0;
        float textWidth = 0;
        size_t firstLine = 0, shownLines = 1;
        bool locked = false, submit = false;
        bool sharingOpen = false;
        int sharingFocus = -1, sharingChoice = -1;
    };
}
