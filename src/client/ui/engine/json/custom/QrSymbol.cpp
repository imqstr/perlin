#include "client/ui/engine/json/custom/QrSymbol.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        using Bytes = std::vector<std::uint8_t>;
        // ISO/IEC 18004 Table 9, ordered by correction level L, M, Q, H and version 1..40.
        constexpr int Parity[4][40]{
            { 7,  10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28,
             28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 },
            { 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26,
             26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28 },
            { 13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30,
             28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 },
            { 17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28,
             30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30 }
        };
        constexpr int Blocks[4][40]{
            { 1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4,  4,  4,  4,  6,  6,  6,  6,  7,  8,
             8,  9,  9,  10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25 },
            { 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5,  8,  9,  9,  10, 10, 11, 13, 14, 16,
             17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49 },
            { 1, 1, 2, 2, 4, 4, 6, 6, 8, 8, 8,  10, 12, 16, 12, 17, 16, 18, 21, 20,
             23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68 },
            { 1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21, 25, 25,
             25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81 }
        };
        struct BlockPlan {
            int mTotal{}, mBlocks{}, mParity{};
            int data() const {
                return this->mTotal - this->mBlocks * this->mParity;
            }
        };
        BlockPlan plan(int version, int level) {
            const int side = 17 + 4 * version;
            const int alignment = version / 7 + 2;
            // Timing lines, finders/separators, format/version areas and alignment patterns each consume fixed modules.
            int raw = side * side - 3 * 64 - 31 - 2 * (side - 16);
            if (version >= 2) raw -= 25 * (alignment * alignment - 3) - 10 * (alignment - 2);
            if (version >= 7) raw -= 36;
            return { raw / 8, Blocks[level][version - 1], Parity[level][version - 1] };
        }
        class BitStream {
        public:
            Bytes mBytes{};
            int mCount{};
            void put(unsigned value, int width) {
                for (int bit = width - 1; bit >= 0; --bit) {
                    if (this->mCount % 8 == 0) this->mBytes.push_back(0);
                    this->mBytes.back() |= ((value >> bit) & 1U) << (7 - this->mCount % 8);
                    ++this->mCount;
                }
            }
        };
        // Multiply in GF(256) modulo x^8 + x^4 + x^3 + x^2 + 1.
        std::uint8_t product(unsigned a, unsigned b) {
            unsigned result{};
            while (b) {
                if (b & 1) result ^= a;
                b >>= 1;
                a <<= 1;
                if (a & 256) a ^= 0x11d;
            }
            return static_cast<std::uint8_t>(result);
        }
        Bytes interleave(const Bytes& data, BlockPlan p) {
            // Multiply the generator by each successive (x + alpha^i).
            Bytes polynomial{ 1 };
            std::uint8_t root = 1;
            for (int i = 0; i < p.mParity; ++i) {
                polynomial.push_back(0);
                for (int j = i + 1; j > 0; --j)
                    polynomial[j] ^= product(root, polynomial[j - 1]);
                root = product(root, 2);
            }
            std::vector<Bytes> blocks;
            // Short blocks precede long blocks; parity has the same length in every block.
            const int shortData = p.data() / p.mBlocks, shortBlocks = p.mBlocks - p.data() % p.mBlocks;
            int offset{};
            for (int block = 0; block < p.mBlocks; ++block) {
                const int length = shortData + (block >= shortBlocks);
                Bytes code(data.begin() + offset, data.begin() + offset + length);
                code.resize(length + p.mParity);
                for (int i = 0; i < length; ++i) {
                    const auto lead = code[i];
                    for (int j = 1; j <= p.mParity; ++j)
                        code[i + j] ^= product(polynomial[j], lead);
                }
                std::copy_n(data.begin() + offset, length, code.begin());
                offset += length;
                blocks.push_back(std::move(code));
            }
            Bytes result;
            result.reserve(p.mTotal);
            for (int i = 0; i <= shortData; ++i)
                for (int b = 0; b < p.mBlocks; ++b)
                    if (i < shortData || b >= shortBlocks) result.push_back(blocks[b][i]);
            for (int i = 0; i < p.mParity; ++i)
                for (int b = 0; b < p.mBlocks; ++b)
                    result.push_back(blocks[b][shortData + (b >= shortBlocks) + i]);
            return result;
        }
        // Produce the systematic format/version word by binary polynomial division.
        unsigned bch(unsigned value, unsigned divisor, int degree) {
            unsigned bits = value << degree;
            for (int i = degree + 5; i >= degree; --i)
                if (bits & (1U << i)) bits ^= divisor << (i - degree);
            return (value << degree) | bits;
        }
        bool flip(int mask, int x, int y) {
            const int xy = x * y;
            switch (mask) {
            case 0:
                return (x + y) % 2 == 0;
            case 1:
                return y % 2 == 0;
            case 2:
                return x % 3 == 0;
            case 3:
                return (x + y) % 3 == 0;
            case 4:
                return (y / 2 + x / 3) % 2 == 0;
            case 5:
                return xy % 2 + xy % 3 == 0;
            case 6:
                return (xy % 2 + xy % 3) % 2 == 0;
            default:
                return ((x + y) % 2 + xy % 3) % 2 == 0;
            }
        }
        class Matrix {
        public:
            explicit Matrix(int version, int level)
                : mSide(17 + 4 * version), mLevel(level), mBase(this->mSide * this->mSide, 2) {
                for (int i = 0; i < this->mSide; ++i) {
                    this->fixed(i, 6, i % 2 == 0);
                    this->fixed(6, i, i % 2 == 0);
                }
                this->pattern(3, 3, 4);
                this->pattern(this->mSide - 4, 3, 4);
                this->pattern(3, this->mSide - 4, 4);
                if (version >= 2) {
                    const int count = version / 7 + 2, last = this->mSide - 7;
                    // Version 32 is the exception to the usual even-spaced alignment grid.
                    const int step = version == 32 ? 26 : 2 * ((last - 6 + 2 * (count - 1) - 1) / (2 * (count - 1)));
                    std::vector<int> positions{ 6 };
                    for (int i = count - 2; i >= 0; --i)
                        positions.push_back(last - i * step);
                    for (int y : positions)
                        for (int x : positions)
                            if (!(x == 6 && (y == 6 || y == last)) && !(x == last && y == 6)) this->pattern(x, y, 2);
                }
                this->format(this->mBase, 0);
                if (version >= 7) {
                    const auto bits = bch(version, 0x1f25, 12);
                    for (int i = 0; i < 18; ++i) {
                        const int x = this->mSide - 11 + i % 3, y = i / 3;
                        this->fixed(x, y, (bits >> i) & 1);
                        this->fixed(y, x, (bits >> i) & 1);
                    }
                }
            }
            QrSymbol draw(const Bytes& words) const {
                QrSymbol best{ this->mSide, {} };
                int minimum = std::numeric_limits<int>::max();
                for (int mask = 0; mask < 8; ++mask) {
                    auto candidate = this->mBase;
                    this->format(candidate, mask);
                    int bit{};
                    bool upward = true;
                    // Visit data in alternating two-column stripes, skipping fixed modules.
                    for (int right = this->mSide - 1; right > 0; right -= 2) {
                        if (right == 6) --right;
                        for (int line = 0; line < this->mSide; ++line)
                            for (int column = 0; column < 2; ++column) {
                                const int x = right - column, y = upward ? this->mSide - 1 - line : line;
                                auto& module = candidate[y * this->mSide + x];
                                if (module != 2) continue;
                                bool black = bit / 8 < static_cast<int>(words.size()) && ((words[bit / 8] >> (7 - bit % 8)) & 1);
                                module = black != flip(mask, x, y);
                                ++bit;
                            }
                        upward = !upward;
                    }
                    const int score = this->penalty(candidate);
                    if (score < minimum) {
                        minimum = score;
                        best.mModules = std::move(candidate);
                    }
                }
                return best;
            }

        private:
            const int mSide, mLevel;
            Bytes mBase;
            void fixed(int x, int y, bool dark) {
                this->mBase[y * this->mSide + x] = dark;
            }
            void pattern(int cx, int cy, int radius) {
                for (int y = std::max(0, cy - radius); y <= std::min(this->mSide - 1, cy + radius); ++y)
                    for (int x = std::max(0, cx - radius); x <= std::min(this->mSide - 1, cx + radius); ++x) {
                        const int distance = std::max(std::abs(x - cx), std::abs(y - cy));
                        this->fixed(x, y, radius == 4 ? distance != 4 && distance != 2 : distance != 1);
                    }
            }
            void format(Bytes& out, int mask) const {
                constexpr std::array<unsigned, 4> levels{ 1, 0, 3, 2 };
                auto bits = bch((levels[this->mLevel] << 3) | static_cast<unsigned>(mask), 0x537, 10) ^ 0x5412;
                const auto put = [&](int x, int y, int i) { out[y * this->mSide + x] = (bits >> i) & 1; };
                for (int i = 0; i < 15; ++i) {
                    if (i < 6)
                        put(8, i, i);
                    else if (i < 8)
                        put(8, i + 1, i);
                    else if (i == 8)
                        put(7, 8, i);
                    else
                        put(14 - i, 8, i);
                    if (i < 8)
                        put(this->mSide - 1 - i, 8, i);
                    else
                        put(8, this->mSide - 15 + i, i);
                }
                out[(this->mSide - 8) * this->mSide + 8] = 1;
            }
            int penalty(const Bytes& grid) const {
                const int side = this->mSide;
                int score{}, black{};
                for (int y = 0; y < side; ++y)
                    for (int x = 0; x < side; ++x) {
                        const int i = y * side + x;
                        black += grid[i];
                        if (x && y && grid[i] == grid[i - 1] && grid[i] == grid[i - side] && grid[i] == grid[i - side - 1])
                            score += 3;
                    }
                score += 10 * (std::abs(20 * black - 10 * side * side) / (side * side));
                for (int axis = 0; axis < 2; ++axis)
                    for (int line = 0; line < side; ++line) {
                        std::array<int, 7> runs{};
                        int count{}, previous = -1;
                        int edgeLight{};
                        // Include the external light margin when scoring finder-like runs.
                        auto endRun = [&](int length) {
                            std::rotate(runs.begin(), runs.begin() + 1, runs.end());
                            runs.back() = length;
                            const int n = runs[1];
                            if (n && runs[2] == n && runs[3] == 3 * n && runs[4] == n && runs[5] == n && previous == 0) {
                                if (runs[0] >= 4 * n && runs[6] >= n) score += 40;
                                if (runs[6] >= 4 * n && runs[0] >= n) score += 40;
                            }
                        };
                        for (int i = 0; i < side; ++i) {
                            const int value = grid[axis ? i * side + line : line * side + i];
                            if (value != previous) {
                                if (previous != -1)
                                    endRun(count + edgeLight);
                                else if (value == 1)
                                    endRun(side);
                                edgeLight = i == 0 && value == 0 ? side : 0;
                                count = 0;
                                previous = value;
                            }
                            ++count;
                            if (count == 5)
                                score += 3;
                            else if (count > 5)
                                ++score;
                        }
                        if (previous == 1) {
                            endRun(count);
                            previous = 0;
                            count = 0;
                        }
                        endRun(count + edgeLight + side);
                    }
                return score;
            }
        };
    } // namespace
    std::optional<QrSymbol> QrSymbol::encode(std::string_view content, QrCorrection correction) {
        if (content.empty() || content.size() > MaxBytes) return {};
        const int level = static_cast<int>(correction);
        if (level < 0 || level > 3) return {};
        const bool eci = std::ranges::any_of(content, [](unsigned char byte) { return byte >= 128; });
        for (int version = 1; version <= 40; ++version) {
            const auto p = plan(version, level);
            const int countBits = version < 10 ? 8 : 16;
            const int bits = 4 + countBits + 8 * static_cast<int>(content.size()) + (eci ? 12 : 0);
            if (bits > p.data() * 8) continue;
            BitStream stream;
            if (eci) {
                stream.put(7, 4);
                stream.put(26, 8);
            }
            stream.put(4, 4);
            stream.put(static_cast<unsigned>(content.size()), countBits);
            for (unsigned char byte : content)
                stream.put(byte, 8);
            stream.put(0, std::min(4, p.data() * 8 - stream.mCount));
            stream.put(0, (8 - stream.mCount % 8) % 8);
            bool first = true;
            while (static_cast<int>(stream.mBytes.size()) < p.data()) {
                stream.mBytes.push_back(first ? 0xec : 0x11);
                first = !first;
            }
            return Matrix(version, level).draw(interleave(stream.mBytes, p));
        }
        return {};
    }
} // namespace perlin::ui::engine::json
