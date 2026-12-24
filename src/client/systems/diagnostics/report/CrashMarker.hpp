#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::crash {
    inline constexpr const char* kMarkerFile = "crash.marker";
    // Deep enough to leave the functions that end the process behind.
    inline constexpr size_t kMarkerFrames = 20;

    struct Frame {
        std::array<char, 48> module{};
        uint64_t offset = 0;

        void SetModule(std::string_view path);
    };

    // Text in a fixed buffer. It allocates nothing, so a signal handler can use it.
    class FixedText {
    public:
        FixedText& Put(std::string_view text);
        FixedText& Put(const Frame& frame);
        FixedText& Hex(uint64_t value);
        FixedText& Number(int64_t value);

        std::string_view View() const {
            return {data.data(), size};
        }
        void Clear() {
            size = 0;
        }

    private:
        std::array<char, 8192> data;
        size_t size = 0;
    };

    std::string LogOpening(std::string_view run);

    void PutTrace(FixedText& out, std::string_view run, std::string_view reason, std::string_view details,
                  std::span<const Frame> frames);
    void PutName(FixedText& out, size_t frame, std::string_view name, uint64_t offset);
    void PutMarker(FixedText& out, std::string_view run, std::string_view reason,
                   std::span<const Frame> frames);

    struct Marker {
        std::string run, reason;
        std::vector<std::string> frames;

        bool operator==(const Marker&) const = default;
    };
    std::optional<Marker> ReadMarker(std::string_view text);

    struct Trace {
        std::string heading;
        std::vector<std::string> frames;
        std::vector<std::string> names;
    };
    std::optional<Trace> FindTrace(std::string_view log, const Marker& marker);
}
