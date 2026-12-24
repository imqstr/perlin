#pragma once

#include <array>
#include <cstdint>

// Tells from an ARM instruction and its registers whether it is the one that touched an address.
namespace perlin::platform::arm64 {
    inline constexpr uint32_t kInstructionFault = 0x20, kDataFault = 0x24;
    inline constexpr uint32_t kWriteBit = 1u << 6;

    constexpr uint64_t Extend(uint64_t value, uint32_t option) {
        switch (option) {
        case 2:
            return static_cast<uint32_t>(value);
        case 6:
            return static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(value)));
        default:
            return value;
        }
    }

    constexpr bool Touches(uint32_t instruction, const std::array<uint64_t, 32>& registers,
                           uint64_t address) {
        constexpr uint64_t farthestOffset = 0x10000;
        const auto reaches = [address](uint64_t base) {
            return address - base < farthestOffset || base - address < farthestOffset;
        };
        if ((instruction & 0xffffffe0u) == 0xd50b7420u) {
            const uint32_t target = instruction & 31u;
            return reaches(target == 31 ? 0 : registers[target]);
        }
        if ((instruction & 0x0a000000u) != 0x08000000u)
            return false;
        const uint64_t base = registers[(instruction >> 5) & 31u];
        if ((instruction & 0x3b200c00u) != 0x38200800u)
            return reaches(base);
        const uint32_t index = (instruction >> 16) & 31u;
        const uint64_t offset = Extend(index == 31 ? 0 : registers[index], (instruction >> 13) & 7u);
        uint32_t scale = instruction >> 30;
        // The whole vector registers have a size of their own.
        if ((instruction & 0x04800000u) == 0x04800000u)
            scale += 4;
        return address - (base + ((instruction & 0x1000u) ? offset << scale : offset)) < 16;
    }

    constexpr bool EndsProgram(uint32_t kind) {
        constexpr uint32_t undefined = 0x00, branchTarget = 0x0d, illegalState = 0x0e,
                           pointerSignature = 0x1c, floatingPoint = 0x2c, breakpoint = 0x3c;
        return kind == undefined || kind == branchTarget || kind == illegalState ||
               kind == pointerSignature || kind == floatingPoint || kind == breakpoint;
    }
}
