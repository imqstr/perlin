#include "client/ui/engine/util/Gif.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine {
    namespace {
        constexpr std::size_t MaxFramePixels{ 4U << 20 };
        constexpr std::size_t MaxDecodedPixels{ 16U << 20 };
        constexpr std::size_t MaxFrames{ 512 };
        class Reader {
        public:
            explicit Reader(std::span<const std::byte> data) : mData{ data } {
            }
            std::span<const std::byte> take(std::size_t n) {
                if (n > this->mData.size()) {
                    this->mValid = false;
                    return {};
                }
                const auto head = this->mData.first(n);
                this->mData = this->mData.subspan(n);
                return head;
            }
            unsigned byte() {
                const auto next = this->take(1);
                return next.empty() ? 0 : std::to_integer<unsigned>(next.front());
            }
            std::uint16_t word() {
                const auto low = this->byte();
                return static_cast<std::uint16_t>(low | (this->byte() << 8));
            }
            bool valid() const {
                return this->mValid;
            }
            void blocks(std::vector<std::byte>* out = nullptr) {
                while (const auto n = this->byte()) {
                    const auto chunk = this->take(n);
                    if (!this->mValid) return;
                    if (out) out->insert(out->end(), chunk.begin(), chunk.end());
                }
            }

        private:
            std::span<const std::byte> mData{};
            bool mValid{ true };
        };
        bool matches(std::span<const std::byte> bytes, std::string_view text) {
            return std::ranges::equal(bytes, text, {}, [](std::byte b) { return std::to_integer<unsigned char>(b); });
        }
        std::vector<GifPixel> palette(Reader& in, unsigned packed) {
            std::vector<GifPixel> result;
            if (!(packed & 0x80)) return result;
            result.resize(2U << (packed & 7));
            for (auto& pixel : result) {
                for (unsigned channel = 0; channel < 3; ++channel)
                    pixel[channel] = static_cast<std::uint8_t>(in.byte());
                pixel[3] = 255;
            }
            return result;
        }
        bool expand(std::span<const std::byte> data, unsigned minimum, std::span<std::uint8_t> pixels) {
            if (minimum < 2 || minimum > 8) return false;
            constexpr unsigned Capacity{ 4096 };
            std::array<unsigned, Capacity> prefix{};
            std::array<std::uint8_t, Capacity> suffix{};
            std::array<std::uint8_t, Capacity> stack{};
            const unsigned clear = 1U << minimum;
            const unsigned end = clear + 1;
            unsigned width = minimum + 1;
            unsigned next = end + 1;
            unsigned previous = Capacity;
            std::uint8_t first{};
            std::size_t bit{};
            std::size_t written{};
            while (bit + width <= data.size() * 8) {
                const auto offset = bit / 8;
                unsigned bits = std::to_integer<unsigned>(data[offset]);
                if (offset + 1 < data.size()) bits |= std::to_integer<unsigned>(data[offset + 1]) << 8;
                if (offset + 2 < data.size()) bits |= std::to_integer<unsigned>(data[offset + 2]) << 16;
                const unsigned code = (bits >> (bit % 8)) & ((1U << width) - 1);
                bit += width;
                if (code == clear) {
                    width = minimum + 1;
                    next = end + 1;
                    previous = Capacity;
                    continue;
                }
                if (code == end) return written == pixels.size();
                if (code > next || (previous == Capacity && code >= clear)) return false;
                unsigned current = code;
                std::size_t size{};
                if (code == next) {
                    stack[size++] = first;
                    current = previous;
                }
                while (current >= clear) {
                    if (size == stack.size() || current <= end || current >= next) return false;
                    stack[size++] = suffix[current];
                    current = prefix[current];
                }
                first = static_cast<std::uint8_t>(current);
                if (size == stack.size() || size + 1 > pixels.size() - written) return false;
                stack[size++] = first;
                while (size)
                    pixels[written++] = stack[--size];
                if (previous != Capacity && next < Capacity) {
                    prefix[next] = previous;
                    suffix[next++] = first;
                    if (next == (1U << width) && width < 12) ++width;
                }
                previous = code;
            }
            return false;
        }
        struct Graphic {
            unsigned mDisposal{};
            std::uint16_t mDelay{};
            int mTransparent{ -1 };
        };
        class Decoder {
        public:
            explicit Decoder(std::span<const std::byte> bytes) : mInput{ bytes } {
            }
            std::optional<GifImage> read() {
                const auto magic = this->mInput.take(6);
                if (!matches(magic, "GIF89a") && !matches(magic, "GIF87a")) return {};
                this->mImage.mWidth = this->mInput.word();
                this->mImage.mHeight = this->mInput.word();
                const auto pixels = static_cast<std::size_t>(this->mImage.mWidth) * this->mImage.mHeight;
                if (!pixels || pixels > MaxFramePixels) return {};
                const auto packed = this->mInput.byte();
                const auto background = this->mInput.byte();
                this->mInput.byte();
                this->mPalette = palette(this->mInput, packed);
                if (background < this->mPalette.size()) this->mBackground = this->mPalette[background];
                while (this->mInput.valid()) {
                    switch (this->mInput.byte()) {
                    case 0x21:
                        if (!this->extension()) return {};
                        break;
                    case 0x2c:
                        if (!this->image(pixels)) return {};
                        break;
                    case 0x3b:
                        if (!this->mImage.mFrames.empty()) return std::move(this->mImage);
                        return {};
                    default:
                        return {};
                    }
                }
                return {};
            }

        private:
            Reader mInput;
            GifImage mImage{};
            Graphic mGraphic{};
            std::vector<GifPixel> mPalette{};
            std::vector<GifPixel> mCanvas{};
            GifPixel mBackground{};
            bool extension() {
                switch (this->mInput.byte()) {
                case 0xf9: {
                    if (this->mInput.byte() != 4) return false;
                    const auto flags = this->mInput.byte();
                    this->mGraphic.mDisposal = (flags >> 2) & 7;
                    this->mGraphic.mDelay = this->mInput.word();
                    const auto transparent = this->mInput.byte();
                    this->mGraphic.mTransparent = (flags & 1) ? static_cast<int>(transparent) : -1;
                    return this->mInput.byte() == 0 && this->mInput.valid();
                }
                case 0xff: {
                    const auto id = this->mInput.take(this->mInput.byte());
                    if (matches(id, "NETSCAPE2.0") || matches(id, "ANIMEXTS1.0")) {
                        const auto chunk = this->mInput.take(this->mInput.byte());
                        if (chunk.size() != 3 || chunk[0] != std::byte{ 1 }) return false;
                        Reader loop(chunk.subspan(1));
                        this->mImage.mRepeats = loop.word();
                    }
                    break;
                }
                case 0x01:
                    this->mGraphic = {};
                    break;
                default:
                    break;
                }
                this->mInput.blocks();
                return this->mInput.valid();
            }
            bool image(std::size_t pixels) {
                if (this->mImage.mFrames.size() >= std::min(MaxFrames, MaxDecodedPixels / pixels)) return false;
                const unsigned x = this->mInput.word();
                const unsigned y = this->mInput.word();
                const unsigned width = this->mInput.word();
                const unsigned height = this->mInput.word();
                if (!width || !height || x + width > this->mImage.mWidth || y + height > this->mImage.mHeight) return false;
                const auto flags = this->mInput.byte();
                const auto local = palette(this->mInput, flags);
                const auto& colors = local.empty() ? this->mPalette : local;
                if (colors.empty()) return false;
                const auto minimum = this->mInput.byte();
                std::vector<std::byte> compressed;
                this->mInput.blocks(&compressed);
                std::vector<std::uint8_t> indices(static_cast<std::size_t>(width) * height);
                if (!this->mInput.valid() || !expand(compressed, minimum, indices)) return false;
                const auto clear = this->mGraphic.mTransparent >= 0 ? GifPixel{} : this->mBackground;
                if (this->mCanvas.empty()) this->mCanvas.assign(pixels, clear);
                auto frame = this->mCanvas;
                std::size_t source{};
                const auto pass = [&](unsigned start, unsigned step) {
                    for (unsigned row = start; row < height; row += step) {
                        auto destination = static_cast<std::size_t>(row + y) * this->mImage.mWidth + x;
                        for (unsigned col = 0; col < width; ++col, ++destination) {
                            const auto index = indices[source++];
                            if (index == this->mGraphic.mTransparent) continue;
                            if (index >= colors.size()) return false;
                            frame[destination] = colors[index];
                        }
                    }
                    return true;
                };
                if (flags & 0x40) {
                    if (!pass(0, 8) || !pass(4, 8) || !pass(2, 4) || !pass(1, 2)) return false;
                } else if (!pass(0, 1))
                    return false;
                this->mImage.mFrames.push_back({ std::move(frame), this->mGraphic.mDelay });
                if (this->mGraphic.mDisposal != 3) {
                    this->mCanvas = this->mImage.mFrames.back().mPixels;
                    if (this->mGraphic.mDisposal == 2)
                        for (unsigned row = y; row < y + height; ++row)
                            std::fill_n(
                                this->mCanvas.begin() + static_cast<std::ptrdiff_t>(row * this->mImage.mWidth + x), width, clear
                            );
                }
                this->mGraphic = {};
                return true;
            }
        };
    } // namespace
    std::optional<GifImage> decodeGif(std::span<const std::byte> bytes) {
        constexpr std::size_t MaxInput{ 8U << 20 };
        if (bytes.size() > MaxInput) return {};
        return Decoder{ bytes }.read();
    }
} // namespace perlin::ui::engine
