#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace perlin::server {

    class LevelDb {
    public:
        LevelDb();
        ~LevelDb();
        LevelDb(const LevelDb&) = delete;
        LevelDb& operator=(const LevelDb&) = delete;

        static bool Available();

        bool Open(const std::string& path, std::string& error);
        void Close();
        bool IsOpen() const;

        // The newest value, written to the disk or not. An absent key and a failed read both return false.
        bool Get(std::string_view key, std::string& value) const;
        bool Get(std::string_view key, std::string& value, bool& missing) const;
        // The newest values from `first` up to `end`, in the order of their keys.
        using Visit = std::function<void(std::string_view key, std::string_view value)>;
        void Scan(std::string_view first, std::string_view end, const Visit& visit) const;
        // Kept in memory until the next Commit.
        void Put(std::string_view key, std::string_view value);
        void Delete(std::string_view key);
        // Writes the changes at once; they are kept for the next Commit when that fails.
        bool Commit(std::string* error = nullptr);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
