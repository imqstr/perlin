#include "client/systems/multiplayer/BlobCache.hpp"
#include "util/Env.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <concepts>
#include <cstring>
#include <filesystem>
#include <utility>

namespace perlin {
    namespace {
        constexpr char kMagic[8] = {'P', 'B', 'L', 'O', 'B', 'S', '0', '1'};
        constexpr size_t kSizeOffset = sizeof(uint64_t);
        constexpr size_t kChecksumOffset = kSizeOffset + sizeof(uint32_t);
        constexpr size_t kRecordHeader = kChecksumOffset + sizeof(uint32_t);
        constexpr uint64_t kCapBytes = 256ull << 20;
        constexpr uint32_t kMaxBlob = 1u << 20;
        constexpr size_t kIndexWindow = 64u << 10;

        uint32_t BlobChecksum(const uint8_t* data, size_t size) {
            constexpr uint32_t fnvOffsetBasis = 2166136261u;
            constexpr uint32_t fnvPrime = 16777619u;
            uint32_t checksum = fnvOffsetBasis;
            for (size_t i = 0; i < size; ++i)
                checksum = (checksum ^ data[i]) * fnvPrime;
            return checksum;
        }

        template <std::unsigned_integral T> void WriteLittleEndian(uint8_t* bytes, T value) {
            for (size_t i = 0; i < sizeof(T); ++i)
                bytes[i] = static_cast<uint8_t>(value >> (i * 8));
        }

        template <std::unsigned_integral T> T ReadLittleEndian(const uint8_t* bytes) {
            T value = 0;
            for (size_t i = 0; i < sizeof(T); ++i)
                value |= static_cast<T>(bytes[i]) << (i * 8);
            return value;
        }
    }

    BlobCache& BlobCache::Instance() {
        static BlobCache cache(
            PERLIN_ENV("PERLIN_NO_BLOB_CACHE")
                ? std::string()
                : (std::filesystem::path(paths::DataDir()) / "cache" / "chunk_blobs.bin").string());
        return cache;
    }

    BlobCache::BlobCache(std::string cachePath, WhenFull full) : path(std::move(cachePath)), whenFull(full) {}

    bool BlobCache::Usable() {
        std::lock_guard lock(mutex);
        OpenLocked();
        return usable;
    }

    void BlobCache::OpenLocked() {
        if (opened)
            return;
        opened = true;
        if (path.empty())
            return;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        if (!std::filesystem::exists(path, ec))
            std::ofstream(path, std::ios::binary).write(kMagic, sizeof(kMagic));
        file.open(path, std::ios::in | std::ios::out | std::ios::binary);
        if (!file) {
            Log("chunk", "blob cache unavailable at {}", path);
            return;
        }
        usable = true;
        char magic[sizeof(kMagic)] = {};
        file.read(magic, sizeof(magic));
        if (!file || std::memcmp(magic, kMagic, sizeof(kMagic)) != 0) {
            ResetLocked();
            return;
        }
        // Only index whole records; Get checks the bytes. A partial write leaves a tail to truncate.
        end = sizeof(kMagic);
        file.seekg(0, std::ios::end);
        const auto fileSize = static_cast<uint64_t>(file.tellg());
        std::vector<uint8_t> window;
        uint64_t windowStart = end;
        while (fileSize - end >= kRecordHeader) {
            if (end + kRecordHeader > windowStart + window.size()) {
                windowStart = end;
                window.resize(static_cast<size_t>(std::min<uint64_t>(kIndexWindow, fileSize - end)));
                file.seekg(static_cast<std::streamoff>(end));
                if (!file.read(reinterpret_cast<char*>(window.data()),
                               static_cast<std::streamsize>(window.size())))
                    break;
            }
            const uint8_t* head = window.data() + (end - windowStart);
            const uint64_t hash = ReadLittleEndian<uint64_t>(head);
            const uint32_t size = ReadLittleEndian<uint32_t>(head + kSizeOffset);
            const uint32_t check = ReadLittleEndian<uint32_t>(head + kChecksumOffset);
            if (size == 0 || size > kMaxBlob || size > fileSize - end - kRecordHeader)
                break;
            index[hash] = {end + kRecordHeader, size, check};
            end += kRecordHeader + size;
        }
        file.clear();
        if (fileSize != end)
            std::filesystem::resize_file(path, end, ec);
        Log("chunk", "blob cache: {} blobs, {} KB", index.size(), end / 1024);
    }

    void BlobCache::ResetLocked() {
        file.close();
        std::ofstream(path, std::ios::binary | std::ios::trunc).write(kMagic, sizeof(kMagic));
        file.open(path, std::ios::in | std::ios::out | std::ios::binary);
        usable = static_cast<bool>(file);
        index.clear();
        end = sizeof(kMagic);
    }

    bool BlobCache::Get(uint64_t hash, std::vector<uint8_t>& out) {
        std::lock_guard lock(mutex);
        OpenLocked();
        if (!usable)
            return false;
        const auto it = index.find(hash);
        if (it == index.end())
            return false;
        out.resize(it->second.size);
        file.clear();
        file.seekg(static_cast<std::streamoff>(it->second.offset));
        if (!file.read(reinterpret_cast<char*>(out.data()), it->second.size) ||
            BlobChecksum(out.data(), out.size()) != it->second.check) {
            file.clear();
            index.erase(it);
            return false;
        }
        return true;
    }

    void BlobCache::Put(uint64_t hash, const uint8_t* data, size_t size) {
        if (size == 0 || size > kMaxBlob)
            return;
        std::lock_guard lock(mutex);
        OpenLocked();
        if (!usable || index.contains(hash))
            return;
        if (whenFull == WhenFull::StartOver && end + kRecordHeader + size > kCapBytes)
            ResetLocked();
        uint8_t head[kRecordHeader];
        const uint32_t check = BlobChecksum(data, size);
        WriteLittleEndian(head, hash);
        WriteLittleEndian(head + kSizeOffset, static_cast<uint32_t>(size));
        WriteLittleEndian(head + kChecksumOffset, check);
        file.clear();
        file.seekp(static_cast<std::streamoff>(end));
        file.write(reinterpret_cast<const char*>(head), kRecordHeader);
        file.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!file) {
            file.clear();
            return;
        }
        index[hash] = {end + kRecordHeader, static_cast<uint32_t>(size), check};
        end += kRecordHeader + size;
    }

    void BlobCache::CopyTo(BlobCache& target, const std::vector<uint64_t>& hashes) {
        std::vector<uint8_t> blob;
        for (const uint64_t hash : hashes)
            if (Get(hash, blob))
                target.Put(hash, blob.data(), blob.size());
    }

    void BlobCache::Flush() {
        std::lock_guard lock(mutex);
        if (usable)
            file.flush();
    }
}
