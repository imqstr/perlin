#include "network/bedrock/BatchCodec.hpp"
#include <zlib.h>

#include <array>
#include <limits>

namespace perlin::batchcodec {
    namespace {
        struct Deflater {
            z_stream stream{};
            bool ready = deflateInit2(&stream, 7, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK;
            ~Deflater() {
                if (ready)
                    deflateEnd(&stream);
            }
        };
    }

    bool RawDeflate(std::span<const uint8_t> in, std::vector<uint8_t>& out) {
        thread_local Deflater cache;
        if (in.size() > std::numeric_limits<uInt>::max() || !cache.ready ||
            deflateReset(&cache.stream) != Z_OK)
            return false;
        z_stream& stream = cache.stream;
        stream.next_in = const_cast<Bytef*>(in.data());
        stream.avail_in = static_cast<uInt>(in.size());
        std::array<uint8_t, 16 * 1024> buffer;
        int result = Z_OK;
        while (result == Z_OK) {
            stream.next_out = buffer.data();
            stream.avail_out = static_cast<uInt>(buffer.size());
            result = deflate(&stream, Z_FINISH);
            out.insert(out.end(), buffer.begin(), buffer.end() - stream.avail_out);
        }
        return result == Z_STREAM_END;
    }
}
