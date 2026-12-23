#include "network/bedrock/BatchPipeline.hpp"

#include "network/bedrock/BatchCodec.hpp"
#include "network/bedrock/PacketHeader.hpp"

#include <algorithm>

namespace perlin {
    PreparedBatch PrepareBatch(ReceivedBatch incoming, const BatchCodec& codec, PacketCipher* cipher,
                               std::span<const uint32_t> barrierIds) {
        PreparedBatch out;
        out.received = incoming.received;
        out.decoding = NetworkClock::now();
        out.bytes = std::move(incoming.bytes);
        out.wireBytes = out.bytes.size();
        const auto offset = codec.Open(out.bytes, cipher);
        if (!offset) {
            out.error = offset.error();
            return out;
        }
        out.offset = *offset;
        // Never decode past a codec-changing packet using an old snapshot.
        // Malformed batches also stop prefetching; the owner reports the error.
        if (barrierIds.empty() || out.bytes.size() == out.offset)
            return out;
        wire::Reader reader(out.bytes.data() + out.offset, out.bytes.size() - out.offset);
        wire::FramedPacket frame;
        for (;;) {
            const auto result = wire::ReadFramedPacket(reader, frame);
            if (result == wire::PacketReadResult::End)
                break;
            if (result != wire::PacketReadResult::Packet ||
                (frame.header.ForPrimaryClient() &&
                 std::ranges::find(barrierIds, frame.header.id) != barrierIds.end())) {
                out.barrier = true;
                break;
            }
        }
        out.ready = NetworkClock::now();
        return out;
    }
}
