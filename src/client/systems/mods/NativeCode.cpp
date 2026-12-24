#include "client/systems/mods/NativeCode.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "network/xbox/AtomicFile.hpp"

namespace perlin::mods {
    namespace {
        namespace fs = std::filesystem;

        constexpr size_t kKeptFiles = 16;
        using Digest = std::array<uint8_t, 32>;

        fs::path keptIn;

        Digest digestOf(std::span<const uint8_t> bytes) {
            Digest digest{};
            EVP_Digest(bytes.data(), bytes.size(), digest.data(), nullptr, EVP_sha256(), nullptr);
            return digest;
        }

        fs::path fileFor(std::span<const uint8_t> wasm) {
            std::string name;
            for (const uint8_t byte : digestOf(wasm)) {
                constexpr std::string_view digits = "0123456789abcdef";
                name += digits[byte >> 4];
                name += digits[byte & 15];
            }
            return keptIn / (name + ".code");
        }

        void dropOldFiles() {
            std::error_code error;
            std::vector<std::pair<fs::file_time_type, fs::path>> files;
            for (const auto& entry : fs::directory_iterator(keptIn, error)) {
                files.emplace_back(entry.last_write_time(error), entry.path());
            }
            std::ranges::sort(files, std::ranges::greater{});
            for (size_t i = kKeptFiles; i < files.size(); ++i) {
                fs::remove(files[i].second, error);
            }
        }
    }

    void SetNativeCodeFolder(fs::path folder) {
        keptIn = std::move(folder);
    }

    std::optional<std::vector<uint8_t>> KeptNativeCode(std::span<const uint8_t> wasm) {
        if (keptIn.empty()) {
            return std::nullopt;
        }
        const fs::path path = fileFor(wasm);
        std::error_code error;
        const auto size = fs::file_size(path, error);
        Digest digest;
        if (error || size <= digest.size()) {
            return std::nullopt;
        }
        std::vector<uint8_t> code(size - digest.size());
        std::ifstream in(path, std::ios::binary);
        in.read(reinterpret_cast<char*>(digest.data()), digest.size());
        in.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(code.size()));
        if (!in || digest != digestOf(code)) {
            return std::nullopt;
        }
        fs::last_write_time(path, fs::file_time_type::clock::now(), error);
        return code;
    }

    void KeepNativeCode(std::span<const uint8_t> wasm, std::span<const uint8_t> code) {
        if (keptIn.empty()) {
            return;
        }
        const Digest digest = digestOf(code);
        std::string bytes(digest.begin(), digest.end());
        bytes.append(code.begin(), code.end());
        if (auth::WriteFileAtomic(fileFor(wasm).string(), bytes)) {
            dropOldFiles();
        }
    }
}
