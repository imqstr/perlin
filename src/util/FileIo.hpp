#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <istream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::file {
    inline FILE* OpenToRead(const std::filesystem::path& path) {
#ifdef _WIN32
        return _wfopen(path.c_str(), L"rb");
#else
        return std::fopen(path.c_str(), "rb");
#endif
    }

    template <class Container> inline void ReadRest(std::istream& in, Container& out) {
        const std::istream::pos_type start = in.tellg();
        if (start != std::istream::pos_type(-1) && in.seekg(0, std::ios::end)) {
            const std::istream::pos_type end = in.tellg();
            if (end != std::istream::pos_type(-1) && end >= start && in.seekg(start)) {
                const size_t remaining = static_cast<size_t>(end - start);
                out.resize(remaining);
                if (remaining != 0) {
                    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(remaining));
                    out.resize(static_cast<size_t>(in.gcount()));
                }
                return;
            }
        }
        in.clear();
        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    namespace detail {
        template <class Container> bool ReadFileContents(const std::filesystem::path& path, Container& out) {
            std::error_code error;
            if (std::filesystem::is_directory(path, error))
                return false;
            const std::unique_ptr<FILE, int (*)(FILE*)> input(OpenToRead(path), &std::fclose);
            if (!input)
                return false;
            std::setvbuf(input.get(), nullptr, _IONBF, 0);
            const long size = std::fseek(input.get(), 0, SEEK_END) == 0 ? std::ftell(input.get()) : -1;
            std::rewind(input.get());
            if (size >= 0) {
                out.resize(static_cast<size_t>(size));
                out.resize(std::fread(out.data(), 1, out.size(), input.get()));
                return true;
            }
            out.clear();
            char piece[4096];
            while (const size_t read = std::fread(piece, 1, sizeof(piece), input.get()))
                out.insert(out.end(), piece, piece + read);
            return true;
        }
    }

    inline bool Read(const std::filesystem::path& path, std::string& out) {
        return detail::ReadFileContents(path, out);
    }

    inline std::string Read(const std::filesystem::path& path) {
        std::string out;
        Read(path, out);
        return out;
    }

    inline bool ReadBytes(const std::filesystem::path& path, std::vector<uint8_t>& out) {
        return detail::ReadFileContents(path, out);
    }

    inline bool Write(const std::filesystem::path& path, std::string_view data) {
        std::error_code ec;
        if (path.has_parent_path())
            std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        return static_cast<bool>(out);
    }
}
