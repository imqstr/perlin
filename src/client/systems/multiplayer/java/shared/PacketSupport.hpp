#pragma once
#include "client/systems/multiplayer/java/ProtocolRules.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaMovement.hpp"
#include <glm/vec3.hpp>
#include <atomic>
#include <cstdint>
#include <array>
#include <string>
#include <string_view>

namespace perlin::java_session_detail {
    inline std::string Chat(std::string_view raw) {
        return java::ChatText(raw);
    }
    inline float Angle(uint8_t b) {
        return float(b) * 360.0f / 256.0f;
    }
    inline uint64_t NextJavaWorld() {
        static std::atomic<uint64_t> serial{1ull << 62};
        return ++serial;
    }
    inline int Dimension(int d) {
        return d == -1 ? 1 : d == 1 ? 2 : 0;
    }
    inline glm::dvec3 EntityPosition(java::Reader& in, const java::ProtocolRules& rules) {
        const auto [x, y, z] = rules.position(in);
        return {x, y, z};
    }
    inline glm::dvec3 EntityVelocity(java::Reader& in) {
        double x = java::WireVelocity(in.U16()), y = java::WireVelocity(in.U16()),
               z = java::WireVelocity(in.U16());
        return {x, y, z};
    }
}
