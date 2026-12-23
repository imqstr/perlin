#include "world/level/levelgen/vanilla/BiomeZoom.hpp"
#include <openssl/evp.h>

namespace perlin::server::vanilla {
    // Retained by the Nether and End generators, independently of the removed
    // Java Overworld generator. Hash the little-endian seed, then read 8 bytes.
    int64_t ObfuscateBiomeSeed(int64_t seed) {
        uint8_t in[8];
        for (int i = 0; i < 8; ++i)
            in[i] = static_cast<uint8_t>(static_cast<uint64_t>(seed) >> (8 * i));
        uint8_t digest[EVP_MAX_MD_SIZE]{};
        unsigned int length = 0;
        EVP_Digest(in, sizeof(in), digest, &length, EVP_sha256(), nullptr);
        uint64_t out = 0;
        for (int i = 7; i >= 0; --i)
            out = (out << 8) | digest[i];
        return static_cast<int64_t>(out);
    }
}
