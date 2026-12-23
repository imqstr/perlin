#pragma once
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/Text.hpp"
#include <algorithm>
namespace perlin::ui::panel_text {
    inline std::string Fit(std::string text, int space, bool heading = false) {
        std::replace(text.begin(), text.end(), '\n', ' ');
        const auto face = draw::FaceFromFamily(heading ? "minecraft-five" : "minecraft", 8, false, false);
        if (draw::StringWidth(face, text) <= space)
            return text;
        const int limit = space - draw::StringWidth(face, "...");
        size_t end = 0;
        while (end < text.size()) {
            size_t next = end + 1;
            while (next < text.size() && (text[next] & 0xc0) == 0x80)
                ++next;
            if (draw::ExactStringWidth(face, std::string_view(text).substr(0, next)) > limit)
                break;
            end = next;
        }
        return text.substr(0, end) + "...";
    }
    inline void Text(SceneBuilder& b, int x, int y, int width, std::string text,
                     const char* color = "#ffffff", bool heading = false, bool right = false) {
        if (heading)
            for (char& c : text)
                if (c >= 'a' && c <= 'z')
                    c -= 'a' - 'A';
        auto& n = kit::Label(b, x, y, width, "clip", kit::Plain(Fit(text, width, heading), color));
        n.kind = SceneNode::Text;
        n.h = 11;
        n.family = heading ? "minecraft-five" : "minecraft-shadow";
        n.align = right ? "right" : "left";
    }
}
