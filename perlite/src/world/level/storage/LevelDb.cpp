#include "world/level/storage/LevelDb.hpp"

#include <map>
#include <mutex>
#include <optional>
#include <utility>

#if defined(PERLITE_HAS_LEVELDB)
#include <leveldb/cache.h>
#include <leveldb/db.h>
#include <leveldb/filter_policy.h>
#include <leveldb/options.h>
#include <leveldb/write_batch.h>
#endif

namespace perlin::server {

#if defined(PERLITE_HAS_LEVELDB)
    struct LevelDb::Impl {
        leveldb::DB* db = nullptr;
        leveldb::Options options;
        const leveldb::FilterPolicy* filter = nullptr;
        leveldb::Cache* cache = nullptr;
        // By key, without a value for a deleted one. Every thread that loads or saves uses them.
        using Changes = std::map<std::string, std::optional<std::string>, std::less<>>;
        Changes pending, committing;
        std::mutex changesMutex, commitMutex;

        ~Impl() {
            delete db;
            delete filter;
            delete cache;
        }
    };

    LevelDb::LevelDb() : impl(std::make_unique<Impl>()) {}

    LevelDb::~LevelDb() {
        Close();
    }

    bool LevelDb::Available() {
        return true;
    }

    bool LevelDb::Open(const std::string& path, std::string& error) {
        Close();
        impl = std::make_unique<Impl>();
        impl->filter = leveldb::NewBloomFilterPolicy(10);
        impl->cache = leveldb::NewLRUCache(32 * 1024 * 1024);
        impl->options.create_if_missing = true;
        impl->options.filter_policy = impl->filter;
        impl->options.block_cache = impl->cache;
        impl->options.write_buffer_size = 4 * 1024 * 1024;
        impl->options.block_size = 160 * 1024;
        impl->options.compression = leveldb::kZlibRawCompression;
        const leveldb::Status status = leveldb::DB::Open(impl->options, path, &impl->db);
        if (!status.ok()) {
            error = status.ToString();
            impl->db = nullptr;
            return false;
        }
        return true;
    }

    void LevelDb::Close() {
        if (!impl || !impl->db)
            return;
        Commit();
        delete impl->db;
        impl->db = nullptr;
    }

    bool LevelDb::IsOpen() const {
        return impl && impl->db;
    }

    bool LevelDb::Get(std::string_view key, std::string& value) const {
        bool missing = false;
        return Get(key, value, missing);
    }

    bool LevelDb::Get(std::string_view key, std::string& value, bool& missing) const {
        missing = false;
        if (!IsOpen())
            return false;
        {
            std::lock_guard lock(impl->changesMutex);
            for (const Impl::Changes* changes : {&impl->pending, &impl->committing}) {
                if (const auto it = changes->find(key); it != changes->end()) {
                    missing = !it->second;
                    if (it->second) {
                        value = *it->second;
                    }
                    return !missing;
                }
            }
        }
        const leveldb::Status s =
            impl->db->Get(leveldb::ReadOptions(), leveldb::Slice(key.data(), key.size()), &value);
        missing = s.IsNotFound();
        return s.ok();
    }

    void LevelDb::Scan(std::string_view first, std::string_view end, const Visit& visit) const {
        if (!IsOpen()) {
            return;
        }
        Impl::Changes changes;
        {
            // Before the iterator: a commit that ends in between is then in both.
            std::lock_guard lock(impl->changesMutex);
            for (const Impl::Changes* from : {&impl->pending, &impl->committing}) {
                changes.insert(from->lower_bound(first), from->lower_bound(end));
            }
        }
        auto change = changes.begin();
        const auto visitChange = [&] {
            if (change->second) {
                visit(change->first, *change->second);
            }
            ++change;
        };
        const std::unique_ptr<leveldb::Iterator> stored(impl->db->NewIterator(leveldb::ReadOptions()));
        for (stored->Seek(leveldb::Slice(first.data(), first.size())); stored->Valid(); stored->Next()) {
            const std::string_view key(stored->key().data(), stored->key().size());
            if (key >= end) {
                break;
            }
            while (change != changes.end() && change->first < key) {
                visitChange();
            }
            if (change != changes.end() && change->first == key) {
                visitChange();
            } else {
                visit(key, {stored->value().data(), stored->value().size()});
            }
        }
        while (change != changes.end()) {
            visitChange();
        }
    }

    void LevelDb::Put(std::string_view key, std::string_view value) {
        if (IsOpen()) {
            std::lock_guard lock(impl->changesMutex);
            impl->pending.insert_or_assign(std::string(key), std::string(value));
        }
    }

    void LevelDb::Delete(std::string_view key) {
        if (IsOpen()) {
            std::lock_guard lock(impl->changesMutex);
            impl->pending.insert_or_assign(std::string(key), std::nullopt);
        }
    }

    bool LevelDb::Commit(std::string* error) {
        if (!IsOpen()) {
            return false;
        }
        std::lock_guard oneCommit(impl->commitMutex);
        {
            std::lock_guard lock(impl->changesMutex);
            impl->committing.swap(impl->pending);
        }
        if (impl->committing.empty()) {
            return true;
        }
        leveldb::WriteBatch batch;
        for (const auto& [key, value] : impl->committing) {
            if (value) {
                batch.Put(key, *value);
            } else {
                batch.Delete(key);
            }
        }
        const leveldb::Status status = impl->db->Write(leveldb::WriteOptions(), &batch);
        std::lock_guard lock(impl->changesMutex);
        if (!status.ok()) {
            impl->pending.merge(impl->committing);
            if (error) {
                *error = status.ToString();
            }
        }
        impl->committing.clear();
        return status.ok();
    }
#else
    struct LevelDb::Impl {};
    LevelDb::LevelDb() = default;
    LevelDb::~LevelDb() = default;
    bool LevelDb::Available() {
        return false;
    }
    bool LevelDb::Open(const std::string&, std::string& error) {
        error = "this build has no LevelDB support (PERLITE_LEVELDB=OFF)";
        return false;
    }
    void LevelDb::Close() {}
    bool LevelDb::IsOpen() const {
        return false;
    }
    bool LevelDb::Get(std::string_view, std::string&) const {
        return false;
    }
    bool LevelDb::Get(std::string_view, std::string&, bool& missing) const {
        missing = false;
        return false;
    }
    void LevelDb::Scan(std::string_view, std::string_view, const Visit&) const {}
    void LevelDb::Put(std::string_view, std::string_view) {}
    void LevelDb::Delete(std::string_view) {}
    bool LevelDb::Commit(std::string*) {
        return false;
    }
#endif
}
