#include "network/Batch.hpp"
#include <iostream>
#include <vector>
#include <algorithm>
#include <miniz.h>
using perlin::server::BatchCodec;
int main() {
    int errors = 0;
    auto expect = [&](bool ok, const char* msg) {
        if (!ok) {
            std::cerr << msg << '\n';
            ++errors;
        }
    };
    BatchCodec codec;
    std::vector<uint8_t> body(12000, 0x91), content, decoded;
    BatchCodec::AppendPacket(content, 144, body);
    BatchCodec::AppendPacket(content, 9, std::vector<uint8_t>{1, 2, 3});
    expect(codec.Open(codec.Seal(content), decoded) && decoded == content,
           "uncompressed pre-negotiation batch");
    codec.EnableCompression(256);
    auto wire = codec.Seal(content);
    expect(wire[0] == 0 && codec.Open(wire, decoded) && decoded == content,
           "compressed raw DEFLATE round trip");
    int packets = 0;
    expect(BatchCodec::Split(decoded,
                             [&](uint32_t id, std::span<const uint8_t> data) {
                                 ++packets;
                                 if (packets == 1)
                                     expect(id == 144 && std::ranges::equal(data, body), "packet body");
                                 else
                                     expect(id == 9 && data.size() == 3, "packet tail");
                             }) &&
               packets == 2,
           "valid multi-packet dispatch");
    auto bad = wire;
    bad.pop_back();
    expect(!codec.Open(bad, decoded) && decoded.empty(), "truncated deflate rejection");
    bad = wire;
    bad.push_back(0);
    expect(!codec.Open(bad, decoded) && decoded.empty(), "trailing deflate data rejected");
    bad = content;
    bad.push_back(0x80);
    packets = 0;
    expect(!BatchCodec::Split(bad,
                              [&](auto, auto) {
                                  ++packets;
                              }) &&
               packets == 0,
           "malformed tail cannot partially dispatch");
    bad = {0x80, 0x80, 0x80, 0x80, 0x10};
    expect(!BatchCodec::Split(bad, [&](auto, auto) {}), "overflowing VarInt rejected");
    const std::vector<uint8_t> shortPacket = {1, 2, 3};
    auto little = codec.Seal(shortPacket);
    expect(little[0] == 0xFF && codec.Open(little, decoded) && decoded == shortPacket,
           "below-threshold payload");
    // A valid highly-compressible frame exceeding the protocol's local decoded size budget.
    body.assign((64u << 20) + 1, 0);
    wire = codec.Seal(body);
    body.clear();
    body.shrink_to_fit();
    expect(!codec.Open(wire, decoded) && decoded.empty(),
           "oversized decoded batch rejected during inflation");
    std::cout << "Batch codec: " << errors << " failure(s)\n";
    return errors ? 1 : 0;
}
