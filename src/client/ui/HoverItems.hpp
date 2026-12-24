#pragma once

#include "network/java/JavaChat.hpp"

namespace perlin::ui {
    // Writes out the tooltip of every item a chat message shows under the pointer.
    void DescribeHoveredItems(java::RichChat& message, bool advanced);
}
