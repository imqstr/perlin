#include "client/platform/sdl/MobileImport.hpp"
#include "util/Strings.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <memory>
#include <utility>

namespace perlin::platform {
    namespace {
        using ImportBuffer = std::array<char, 64 * 1024>;

        bool ValidMediaExtension(std::string_view extension) {
            constexpr size_t maxSuffixLength = 8; // Includes the leading dot.
            return extension.size() >= 2 && extension.size() <= maxSuffixLength && extension.front() == '.' &&
                   extension.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789", 1) ==
                       std::string_view::npos;
        }

        std::string_view ImportExtension(std::string_view supplied, std::string_view bytes) {
            if (supplied == ".perlinmod" || supplied == ".perlinreplay" || supplied == ".mcpack" ||
                supplied == ".zip" || supplied == ".png" || supplied == ".wasm")
                return supplied;

            // Opaque provider names require a four-byte probe even for the short ZIP marker.
            if (bytes.size() < 4)
                return {};
            if (bytes.starts_with("PK"))
                return ".zip";
            if (bytes.starts_with(std::string_view("\0asm", 4)))
                return ".wasm";
            if (bytes.starts_with("\x89PNG"))
                return ".png";
            return {};
        }

        bool CopyImport(SDL_IOStream* input, FILE* output, ImportBuffer& buffer, size_t count) {
            while (count) {
                if (std::fwrite(buffer.data(), 1, count, output) != count)
                    return false;
                const auto status = SDL_GetIOStatus(input);
                if (status != SDL_IO_STATUS_READY)
                    return status == SDL_IO_STATUS_EOF;
                count = SDL_ReadIO(input, buffer.data(), buffer.size());
            }
            return SDL_GetIOStatus(input) == SDL_IO_STATUS_EOF;
        }
    }

    std::filesystem::path StageMobileImport(const std::filesystem::path& directory, const char* source,
                                            std::string_view kind, std::string extension) {
        namespace fs = std::filesystem;
        std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> input(SDL_IOFromFile(source, "rb"),
                                                                    SDL_CloseIO);
        if (!input)
            return {};

        // Content providers can return non-seekable streams. Keep memory bounded
        // even for videos and large packs on 32-bit phones.
        ImportBuffer buffer;
        const size_t count = SDL_ReadIO(input.get(), buffer.data(), buffer.size());
        if (!count)
            return {};
        extension = str::Lower(std::move(extension));
        if (kind == "replay_media") {
            if (!ValidMediaExtension(extension))
                return {};
        } else {
            const auto detected = ImportExtension(extension, {buffer.data(), count});
            if (detected.empty())
                return {};
            if (detected != extension)
                extension = detected;
        }

        const auto prefix = ImportPrefix(kind);
        const auto stamp = std::chrono::duration_cast<std::chrono::microseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
        const auto path = directory / (prefix + std::to_string(stamp) + extension);
        FILE* out = std::fopen(path.string().c_str(), "wbx");
        if (!out)
            return {};
        const bool complete = CopyImport(input.get(), out, buffer, count);
        if (std::fclose(out) != 0 || !complete) {
            std::error_code ec;
            fs::remove(path, ec);
            return {};
        }
        return path;
    }
}
