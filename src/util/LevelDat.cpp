#include "util/LevelDat.hpp"

#include <fstream>
#include <iterator>
#include <span>
#include <system_error>
#include <vector>

namespace perlin {
    namespace {
        constexpr size_t kHeader = 8;
    }

    bool ReadLevelDat(const std::filesystem::path& path, nbt::Value& root, uint32_t& storageVersion) {
        std::ifstream file(path, std::ios::binary);
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                         std::istreambuf_iterator<char>());
        if (bytes.size() < kHeader)
            return false;
        storageVersion = 0;
        for (int i = 0; i < 4; i++)
            storageVersion |= static_cast<uint32_t>(bytes[static_cast<size_t>(i)]) << (8 * i);
        return nbt::Read(std::span(bytes).subspan(kHeader), nbt::Encoding::LittleEndian, root);
    }

    bool WriteLevelDat(const std::filesystem::path& path, const nbt::Value& root, uint32_t storageVersion) {
        std::vector<uint8_t> bytes(kHeader);
        nbt::Write(root, nbt::Encoding::LittleEndian, bytes);
        const auto length = static_cast<uint32_t>(bytes.size() - kHeader);
        for (size_t i = 0; i < 4; i++) {
            bytes[i] = static_cast<uint8_t>(storageVersion >> (8 * i));
            bytes[4 + i] = static_cast<uint8_t>(length >> (8 * i));
        }
        std::filesystem::path temp = path;
        temp += ".tmp";
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        file.close();
        if (!file)
            return false;
        std::error_code failed;
        std::filesystem::rename(temp, path, failed);
        return !failed;
    }
}
