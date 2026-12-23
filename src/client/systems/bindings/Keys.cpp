#include "client/systems/bindings/Keys.hpp"

#include <cctype>
#include <cstdlib>
#include <string_view>

namespace perlin {
    namespace {
        struct Named {
            int code;
            const char* name;
        };

        constexpr Named kNamed[] = {
            {Key::Backspace, "backspace"},
            {Key::Tab, "tab"},
            {Key::Enter, "enter"},
            {Key::Shift, "shift"},
            {Key::RightShift, "right.shift"},
            {Key::Control, "control"},
            {Key::Alt, "alt"},
            {Key::Escape, "escape"},
            {Key::Space, "space"},
            {Key::PageUp, "page.up"},
            {Key::PageDown, "page.down"},
            {Key::End, "end"},
            {Key::Home, "home"},
            {Key::Delete, "delete"},
            {Key::Slash, "slash"},
            {Key::Left, "left"},
            {Key::Up, "up"},
            {Key::Right, "right"},
            {Key::Down, "down"},
            {Key::Pause, "pause"},
            {Key::CapsLock, "caps.lock"},
            {Key::PrintScreen, "print.screen"},
            {Key::Insert, "insert"},
            {Key::LeftWin, "left.win"},
            {Key::RightWin, "right.win"},
            {Key::Menu, "menu"},
            {Key::KeypadMultiply, "keypad.multiply"},
            {Key::KeypadAdd, "keypad.add"},
            {Key::KeypadSubtract, "keypad.subtract"},
            {Key::KeypadDecimal, "keypad.decimal"},
            {Key::KeypadDivide, "keypad.divide"},
            {Key::NumLock, "num.lock"},
            {Key::ScrollLock, "scroll.lock"},
            {Key::Semicolon, "semicolon"},
            {Key::Equal, "equal"},
            {Key::Comma, "comma"},
            {Key::Minus, "minus"},
            {Key::Period, "period"},
            {Key::Grave, "grave.accent"},
            {Key::LeftBracket, "left.bracket"},
            {Key::Backslash, "backslash"},
            {Key::RightBracket, "right.bracket"},
            {Key::Apostrophe, "apostrophe"},
            {Key::World2, "world.2"},
        };

        constexpr Named kMouse[] = {
            {Mouse::Left, "left"}, {Mouse::Right, "right"},     {Mouse::Middle, "middle"},
            {Mouse::Back, "back"}, {Mouse::Forward, "forward"},
        };

        constexpr std::string_view kKeyPrefix = "key.keyboard.";
        constexpr std::string_view kMousePrefix = "key.mouse.";
        constexpr std::string_view kKeypadPrefix = "keypad.";
        constexpr std::string_view kCodePrefix = "code.";
        constexpr int kMaxKeyCode = 255;
        constexpr int kFunctionKeyCount = Key::F24 - Key::F1 + 1;
    }

    std::string KeyName(int key) {
        std::string out(kKeyPrefix);
        if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
            out += static_cast<char>(std::tolower(key));
            return out;
        }
        if (key >= Key::Keypad0 && key <= Key::Keypad0 + 9)
            return out + kKeypadPrefix.data() + std::to_string(key - Key::Keypad0);
        if (key >= Key::F1 && key <= Key::F24) {
            out += 'f';
            out += std::to_string(key - Key::F1 + 1);
            return out;
        }
        for (const auto& n : kNamed)
            if (n.code == key)
                return out + n.name;
        if (key > 0 && key <= kMaxKeyCode)
            return out + kCodePrefix.data() + std::to_string(key);
        return {};
    }

    int KeyFromName(const std::string& name) {
        if (!name.starts_with(kKeyPrefix))
            return 0;
        const auto tail = std::string_view(name).substr(kKeyPrefix.size());
        if (tail.size() == 1 && std::isalnum(static_cast<unsigned char>(tail[0])))
            return std::toupper(static_cast<unsigned char>(tail[0]));
        if (tail.size() >= 2 && tail[0] == 'f' && std::isdigit(static_cast<unsigned char>(tail[1]))) {
            // The view ends at name's terminator. Keep accepting a numeric prefix with trailing text.
            const int n = std::atoi(tail.data() + 1);
            if (n >= 1 && n <= kFunctionKeyCount)
                return Key::F1 + n - 1;
        }
        if (tail.size() == kKeypadPrefix.size() + 1 && tail.starts_with(kKeypadPrefix) &&
            std::isdigit(static_cast<unsigned char>(tail.back())))
            return Key::Keypad0 + (tail.back() - '0');
        for (const auto& n : kNamed)
            if (tail == n.name)
                return n.code;
        if (tail.starts_with(kCodePrefix)) {
            const int code = std::atoi(tail.data() + kCodePrefix.size());
            if (code > 0 && code <= kMaxKeyCode)
                return code;
        }
        return 0;
    }

    std::string MouseName(int button) {
        for (const auto& n : kMouse)
            if (n.code == button)
                return std::string(kMousePrefix) + n.name;
        return {};
    }

    int MouseFromName(const std::string& name) {
        if (!name.starts_with(kMousePrefix))
            return -1;
        const auto tail = std::string_view(name).substr(kMousePrefix.size());
        for (const auto& n : kMouse)
            if (tail == n.name)
                return n.code;
        return -1;
    }
}
