#include "network/bedrock/BatchCodec.hpp"
#include <zlib.h>

#include <array>
#include <cstdio>
#include <vector>

int main() {
    // Pull both static zlib implementations into the same executable.
    constexpr std::array<uint8_t, 6> input{0, 1, 255, 0, 1, 255};
    std::vector<uint8_t> compressed;
    if (!perlin::batchcodec::RawDeflate(input, compressed)) {
        std::fputs("RawDeflate failed\n", stderr);
        return 1;
    }

    std::array<uint8_t, input.size()> output{};
    z_stream stream{};
    stream.next_in = compressed.data();
    stream.avail_in = static_cast<uInt>(compressed.size());
    stream.next_out = output.data();
    stream.avail_out = static_cast<uInt>(output.size());
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        std::fputs("inflateInit2 failed\n", stderr);
        return 1;
    }
    const int result = inflate(&stream, Z_FINISH);
    const bool complete = stream.total_out == input.size() && stream.avail_in == 0;
    inflateEnd(&stream);
    if (result != Z_STREAM_END || !complete || output != input) {
        std::fprintf(stderr, "Raw deflate round trip failed (inflate returned %d)\n", result);
        return 1;
    }
    return 0;
}
