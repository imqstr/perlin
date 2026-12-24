#include "client/systems/resources/BundledShaderPack.hpp"

namespace perlin {
    const char* BundledShaderMeta() {
        return "";
    }
    const char* BundledPathTracingMeta() {
        return "";
    }
    bool BundledShaderBytes(const std::string&, const std::string&, const uint8_t*&, size_t&) {
        return false;
    }
}
