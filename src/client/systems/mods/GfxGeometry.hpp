#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>
#include "perlin/abi.hpp"
#include "render/UiPrimitives.hpp"

namespace perlin::mods::gfx_detail {
    inline constexpr uint32_t kMaxCommands = 65536;
    inline constexpr uint32_t kMaxIndices = 4u * abi::kGfxMaxVertices;

    constexpr size_t IndexStride(uint32_t flags) {
        return flags & abi::kGfxIndex32 ? sizeof(uint32_t) : sizeof(uint16_t);
    }

    struct Range {
        uint32_t texture = 0, first = 0, count = 0;
        std::array<float, 4> clip{};
    };
    struct Geometry {
        std::vector<UiVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<Range> ranges;
    };
    inline bool ValidateVertices(std::span<const uint8_t> bytes) {
        if (bytes.size() % sizeof(abi::GfxVertex))
            return false;
        bool finite = true;
        for (size_t offset = 0; offset < bytes.size(); offset += sizeof(abi::GfxVertex)) {
            abi::GfxVertex vertex;
            std::memcpy(&vertex, bytes.data() + offset, sizeof(vertex));
            for (const float value : {vertex.x, vertex.y, vertex.u, vertex.v})
                finite &= std::isfinite(value);
        }
        return finite;
    }

    // Reads the indices of a command and answers whether all of them name a vertex.
    template <class Index>
    bool ReadIndices(const uint8_t* encoded, uint32_t count, uint32_t vertexOffset, uint32_t vertexCount,
                     uint32_t* out) {
        uint32_t highest = 0;
        for (uint32_t i = 0; i < count; ++i) {
            Index index;
            std::memcpy(&index, encoded + size_t(i) * sizeof(index), sizeof(index));
            highest = std::max<uint32_t>(highest, index);
            if (out)
                out[i] = index + vertexOffset;
        }
        return uint64_t(highest) + vertexOffset < vertexCount;
    }

    // Validate offsets, finite coordinates and total referenced work. Commands may
    // overlap index ranges, so limiting the input index count alone is insufficient.
    inline bool Decode(std::span<const uint8_t> blob, Geometry* out = nullptr) {
        using namespace abi;
        if (blob.size() < sizeof(GfxHeader) || blob.size() > kGfxMaxBytes)
            return false;
        GfxHeader header;
        std::memcpy(&header, blob.data(), sizeof(header));
        if (header.flags & ~kGfxIndex32 || header.vertexCount > kGfxMaxVertices ||
            header.indexCount > kMaxIndices || header.commandCount > kMaxCommands)
            return false;
        const size_t stride = IndexStride(header.flags);
        const uint64_t expectedBytes = sizeof(header) + uint64_t(header.vertexCount) * sizeof(GfxVertex) +
                                       uint64_t(header.indexCount) * stride +
                                       uint64_t(header.commandCount) * sizeof(GfxCmd);
        if (expectedBytes != blob.size())
            return false;
        const auto* vertices = blob.data() + sizeof(header);
        const auto* indices = vertices + size_t(header.vertexCount) * sizeof(GfxVertex);
        const auto* commands = indices + size_t(header.indexCount) * stride;
        if (out) {
            out->vertices.clear();
            out->indices.clear();
            out->ranges.clear();
            out->indices.reserve(header.indexCount);
        }
        if (!ValidateVertices({vertices, size_t(header.vertexCount) * sizeof(GfxVertex)}))
            return false;
        if (out) {
            out->vertices.resize(header.vertexCount);
            for (uint32_t i = 0; i < header.vertexCount; ++i) {
                GfxVertex vertex;
                std::memcpy(&vertex, vertices + size_t(i) * sizeof(vertex), sizeof(vertex));
                out->vertices[i] = {vertex.x, vertex.y, 0, vertex.color, vertex.u, vertex.v};
            }
        }
        uint64_t referencedIndices = 0;
        for (uint32_t i = 0; i < header.commandCount; ++i) {
            GfxCmd command;
            std::memcpy(&command, commands + size_t(i) * sizeof(command), sizeof(command));
            if (command.indexCount % 3 ||
                uint64_t(command.indexOffset) + command.indexCount > header.indexCount ||
                command.vertexOffset > header.vertexCount)
                return false;
            for (float f : command.clip)
                if (!std::isfinite(f))
                    return false;
            referencedIndices += command.indexCount;
            if (referencedIndices > kMaxIndices)
                return false;
            if (!command.indexCount)
                continue;
            const uint32_t first = out ? static_cast<uint32_t>(out->indices.size()) : 0;
            uint32_t* decoded = nullptr;
            if (out) {
                out->indices.resize(size_t(first) + command.indexCount);
                decoded = out->indices.data() + first;
            }
            const auto* encoded = indices + size_t(command.indexOffset) * stride;
            const bool valid = stride == sizeof(uint32_t)
                                   ? ReadIndices<uint32_t>(encoded, command.indexCount, command.vertexOffset,
                                                           header.vertexCount, decoded)
                                   : ReadIndices<uint16_t>(encoded, command.indexCount, command.vertexOffset,
                                                           header.vertexCount, decoded);
            if (!valid)
                return false;
            if (out) {
                if (!out->ranges.empty() && out->ranges.back().texture == command.texture &&
                    out->ranges.back().clip == command.clip)
                    out->ranges.back().count += command.indexCount;
                else
                    out->ranges.push_back({command.texture, first, command.indexCount, command.clip});
            }
        }
        return true;
    }
    inline int ClipEdge(float edge, float scale, float offset, int limit, bool upper) {
        const double transformed = double(edge) * scale + offset;
        const double rounded = upper ? std::ceil(transformed) : std::floor(transformed);
        return static_cast<int>(std::clamp(rounded, 0.0, double(limit)));
    }
}
