#include "server/blocks/ScheduledTicks.hpp"

namespace perlin::server {
    void ScheduledTicks::Add(BlockTick kind, const BlockPos& at, uint64_t due) {
        Lane& lane = lanes[static_cast<size_t>(kind)];
        if (lane.entries.size() >= lane.limit || (lane.unique && !lane.waiting.insert(at).second))
            return;
        lane.entries.push_back({at, due});
    }

    std::vector<BlockPos> ScheduledTicks::Take(BlockTick kind, uint64_t now, size_t budget) {
        Lane& lane = lanes[static_cast<size_t>(kind)];
        std::vector<BlockPos> due;
        std::erase_if(lane.entries, [&](const Entry& e) {
            if (e.due > now || due.size() >= budget)
                return false;
            due.push_back(e.at);
            return true;
        });
        for (const BlockPos& at : due)
            lane.waiting.erase(at);
        return due;
    }
}
