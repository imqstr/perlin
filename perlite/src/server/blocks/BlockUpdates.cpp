#include "server/blocks/BlockUpdates.hpp"

#include "util/ThreadPool.hpp"
#include "network/session/SessionInternal.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "world/container/Containers.hpp"
#include "world/level/block/PistonArm.hpp"

#include <ranges>

namespace perlin::server {
    BlockUpdates::BlockUpdates(const PlayerList& players, const Dimensions& dimensions, ThreadPool& workers)
        : players(players), dimensions(dimensions), workers(workers) {}

    void BlockUpdates::Add(const BlockPos& at, uint16_t block, int layer) {
        chunks[{at.dimension, at.Chunk()}].changes[{at.x, at.y, at.z, layer}] = block;
    }

    void BlockUpdates::Send(const Containers& containers) {
        if (chunks.empty())
            return;
        std::array<std::vector<Session*>, kDimensionCount> watching;
        for (int d = 0; d < kDimensionCount; d++)
            watching[static_cast<size_t>(d)] = players.In(d);
        struct Resend {
            std::shared_ptr<ChunkEntry> entry;
            ChunkPos pos;
            const std::vector<Session*>* viewers;
        };
        // Sending a chunk again costs about as much as 1500 single updates: it is compressed once
        // and shared, while single updates cost for every player.
        std::vector<Resend> resends;
        for (const auto& [key, chunk] : chunks) {
            const auto& nearby = watching[static_cast<size_t>(key.dimension)];
            const ChunkManager* world = dimensions.Loaded(key.dimension);
            const auto entry = world ? world->Peek(key.pos) : nullptr;
            const size_t count = chunk.changes.size();
            if (entry && count >= 64 && count * nearby.size() >= 1500) {
                resends.push_back({entry, key.pos, &nearby});
                continue;
            }
            for (Session* s : nearby) {
                if (!s->HasSent(key.pos))
                    continue;
                for (const auto& [at, block] : chunk.changes)
                    s->SendBlockUpdate(at[0], at[1], at[2], BlockRegistry::Instance().Hash(block),
                                       static_cast<uint32_t>(at[3]));
                for (const auto& [at, block] : chunk.changes)
                    if (world && at[3] == 0)
                        SendBlockActor(*s, {key.dimension, at[0], at[1], at[2]}, block, containers);
            }
        }
        const auto viewers = [](const Resend& r) {
            return *r.viewers | std::views::filter([&r](const Session* s) {
                return s->HasSent(r.pos);
            });
        };
        workers.ParallelFor(resends.size(), [&](size_t i) {
            auto nearby = viewers(resends[i]);
            if (nearby.begin() != nearby.end())
                (*nearby.begin())->PrepareChunk(*resends[i].entry, resends[i].pos);
        });
        for (const Resend& r : resends)
            for (Session* s : viewers(r))
                s->ResendChunk(*r.entry, r.pos);
        chunks.clear();
    }

    void BlockUpdates::SendBlockActor(Session& to, const BlockPos& at, uint16_t block,
                                      const Containers& containers) const {
        containers.SendActor(to, at);
        const auto piston = DecodePiston(block);
        if (!piston || piston->head)
            return;
        const uint16_t front =
            dimensions.Loaded(at.dimension)->GetBlock(at.x + piston->x, at.y + piston->y, at.z + piston->z);
        nbt::Writer w(nbt::Encoding::Network);
        WritePistonArm(w, at.x, at.y, at.z, piston->sticky, MatchingPistonHead(*piston, front));
        proto::BlockEntityDataPacket packet;
        packet.position = {at.x, at.y, at.z};
        packet.nbt.bytes = std::move(w.Bytes());
        to.Send(packet);
    }
}
