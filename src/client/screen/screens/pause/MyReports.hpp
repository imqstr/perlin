#pragma once

#include "client/screen/screens/pause/ReportForm.hpp"
#include "client/systems/diagnostics/report/History.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::screen::my_reports {
    using report_form::Box;

    struct Row {
        Box frame, reply, remove;
        std::vector<std::string> note;
        bool canReply = false, canRemove = false;
        bool asked = false; // the reply button deletes
    };

    struct Layout {
        Box frame, list, other, close;
        std::vector<Row> rows;
        float headingTop = 0, scroll = 0, lastScroll = 0;
    };
    Layout Arrange(int guiW, int guiH, const std::vector<report::Past>& reports, const report::Setup& setup,
                   float scroll, std::string_view asked = {});

    enum class Target : uint8_t { None, Reply, Ask, Delete, Other, Close };
    struct Hit {
        Target target = Target::None;
        size_t row = 0;
    };
    Hit Find(const Layout& layout, float x, float y);

    // With `news` these reports are the ones the player has not heard of yet.
    ui::SceneDoc Draw(const Layout& layout, const std::vector<report::Past>& reports,
                      const report::Setup& setup, bool news, int guiW, int guiH, bool panel);
}
