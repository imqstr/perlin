#pragma once
#include "protocol/Packets.hpp"

#include <vector>

namespace perlin::server::player {
    // The answers to the last item requests. A request that arrives twice gets the same one again.
    struct StackAnswers {
        std::vector<proto::ItemStackResponsesEntry> recent;
    };
}
