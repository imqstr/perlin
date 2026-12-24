#include "client/systems/resources/ServerPacks.hpp"

#include "util/JsonValue.hpp"

#include <miniz.h>
#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "util/Log.hpp"
#include "util/Strings.hpp"
#include "util/FileIo.hpp"
#include "util/ZipFile.hpp"

namespace perlin {
    namespace fs = std::filesystem;

    namespace {
        bool DecryptCfb8(const std::string& key, const uint8_t* in, size_t n, std::vector<uint8_t>& out) {
            if (key.size() != 32)
                return false;
            EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
            if (!ctx)
                return false;
            const auto* secret = reinterpret_cast<const uint8_t*>(key.data());
            out.resize(n);
            // Each byte is hidden by the encryption of the 16 encrypted bytes before it, the key at first.
            constexpr size_t kBlock = 16, kBatch = 256;
            std::array<uint8_t, 2 * kBlock> start{};
            std::copy_n(secret, kBlock, start.begin());
            std::copy_n(in, std::min(n, kBlock), start.begin() + kBlock);
            std::array<uint8_t, kBatch * kBlock> blocks;
            bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_ecb(), nullptr, secret, nullptr) == 1 &&
                      EVP_CIPHER_CTX_set_padding(ctx, 0) == 1;
            for (size_t at = 0; ok && at < n; at += kBatch) {
                const size_t count = std::min(kBatch, n - at);
                for (size_t i = 0; i < count; i++)
                    std::copy_n(at + i < kBlock ? start.data() + at + i : in + at + i - kBlock, kBlock,
                                blocks.data() + i * kBlock);
                int length = 0;
                ok = EVP_EncryptUpdate(ctx, blocks.data(), &length, blocks.data(),
                                       static_cast<int>(count * kBlock)) == 1;
                for (size_t i = 0; i < count; i++)
                    out[at + i] = static_cast<uint8_t>(in[at + i] ^ blocks[i * kBlock]);
            }
            EVP_CIPHER_CTX_free(ctx);
            return ok;
        }

        bool SafeRel(const std::string& rel) {
            if (rel.empty() || rel[0] == '/' || rel.contains(':'))
                return false;
            return !rel.contains("..");
        }

        fs::path FindPackRoot(const fs::path& dir) {
            std::error_code ec;
            if (fs::exists(dir / "manifest.json", ec))
                return dir;
            for (const auto& e : fs::directory_iterator(dir, ec))
                if (e.is_directory() && fs::exists(e.path() / "manifest.json", ec))
                    return e.path();
            return dir;
        }

        void DecryptPack(const fs::path& dir, const std::string& contentKey) {
            const fs::path contents = dir / "contents.json";
            std::vector<uint8_t> raw;
            if (!file::ReadBytes(contents, raw) || raw.size() < 0x100 + 2)
                return;
            static const uint8_t magic[4] = {0xfc, 0xb9, 0xcf, 0x9b};
            if (std::memcmp(raw.data() + 4, magic, 4) != 0)
                return;
            std::vector<uint8_t> plain;
            if (!DecryptCfb8(contentKey, raw.data() + 0x100, raw.size() - 0x100, plain)) {
                Log("packs", "could not decrypt contents.json in {}", dir.string());
                return;
            }
            json::Value doc;
            std::string error;
            if (!json::Value::Parse(std::string(plain.begin(), plain.end()), doc, error)) {
                Log("packs", "contents.json is not valid after decrypting (wrong content key?) in {}",
                    dir.string());
                return;
            }
            const json::Value* list = doc.Find("content");
            if (!list || !list->IsArray())
                return;
            int decrypted = 0;
            for (const json::Value& entry : list->ArrayOrEmpty()) {
                const json::Value* path = entry.Find("path");
                const json::Value* key = entry.Find("key");
                if (!path || !path->IsString() || !key || !key->IsString() || key->StringOrEmpty().empty() ||
                    !SafeRel(path->StringOrEmpty()))
                    continue;
                const fs::path file = dir / path->StringOrEmpty();
                std::vector<uint8_t> enc, dec;
                if (!file::ReadBytes(file, enc) || enc.empty())
                    continue;
                if (DecryptCfb8(key->StringOrEmpty(), enc.data(), enc.size(), dec) &&
                    file::Write(file, {reinterpret_cast<const char*>(dec.data()), dec.size()}))
                    decrypted++;
            }
            Log("packs", "decrypted {} files in {}", decrypted, dir.filename().string());
        }
    }

    bool ServerPacks::Mount(const std::string& zipPath, const std::string& id,
                            const std::string& contentKey) {
        {
            std::lock_guard lock(mutex);
            if (root.empty())
                return false;
            for (const std::string& d : dirs)
                if (d.contains(str::Lower(id)))
                    return true;
        }
        const std::string packRoot = Extract(zipPath, id, contentKey);
        if (packRoot.empty())
            return false;
        std::lock_guard lock(mutex);
        dirs.push_back(packRoot);
        generation++;
        Log("packs", "mounted {}", packRoot);
        return true;
    }

    void ServerPacks::Replace(const std::vector<PackRef>& packs) {
        std::vector<std::string> next;
        {
            std::lock_guard lock(mutex);
            if (root.empty())
                return;
            next = pinned;
        }
        for (const PackRef& p : packs) {
            const std::string lowered = str::Lower(p.id);
            if (std::ranges::any_of(next, [&](const std::string& d) {
                    return d.contains(lowered);
                }))
                continue;
            const std::string packRoot = Extract(p.zipPath, p.id, p.contentKey);
            if (!packRoot.empty())
                next.push_back(packRoot);
        }
        std::lock_guard lock(mutex);
        if (next == dirs) {
            Log("packs", "same {} packs as before: kept loaded", next.size() - pinned.size());
            return;
        }
        dirs = std::move(next);
        generation++;
        Log("packs", "mounted {} packs", dirs.size() - pinned.size());
    }

    std::string ServerPacks::Extract(const std::string& zipPath, const std::string& id,
                                     const std::string& contentKey) {
        std::string base;
        {
            std::lock_guard lock(mutex);
            base = root;
        }
        std::error_code ec;
        const fs::path out =
            fs::path(base) /
            (str::Lower(id) + "_" +
             std::to_string(
                 std::hash<std::string>{}(zipPath + contentKey + std::to_string(fs::file_size(zipPath, ec))) &
                 0xffffff));
        const fs::path ready = out / ".mounted";
        if (!fs::exists(ready, ec)) {
            fs::remove_all(out, ec);
            fs::create_directories(out, ec);
            mz_zip_archive zip{};
            if (!mz_zip_reader_init_file(&zip, zipPath.c_str(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) {
                Log("packs", "cannot open {}", zipPath);
                return {};
            }
            const mz_uint count = mz_zip_reader_get_num_files(&zip);
            size_t extracted = 0, failed = 0;
            std::string name;
            for (mz_uint i = 0; i < count; i++) {
                if (!ZipFileName(zip, i, name) || mz_zip_reader_is_file_a_directory(&zip, i))
                    continue;
                std::replace(name.begin(), name.end(), '\\', '/');
                if (!SafeRel(name))
                    continue;
                size_t size = 0;
                void* data = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
                if (!data) {
                    if (failed++ < 3)
                        Log("packs", "cannot extract {} from {}", name, zipPath);
                    continue;
                }
                extracted++;
                file::Write(out / name, {static_cast<const char*>(data), size});
                mz_free(data);
            }
            mz_zip_reader_end(&zip);
            Log("packs", "extracted {} of {} entries ({} failed)", extracted, count, failed);
            const fs::path packRoot = FindPackRoot(out);
            {
                std::error_code ls;
                std::string top;
                for (const auto& e : fs::directory_iterator(packRoot, ls))
                    top += (top.empty() ? "" : ", ") + e.path().filename().string() +
                           (e.is_directory() ? "/" : "");
                Log("packs", "pack root holds: {}", top);
            }
            if (!contentKey.empty())
                DecryptPack(packRoot, contentKey);
            std::ofstream(ready) << packRoot.string();
        }
        std::string packRoot;
        {
            std::ifstream in(ready);
            std::getline(in, packRoot);
        }
        if (packRoot.empty())
            packRoot = out.string();
        return packRoot;
    }

}
