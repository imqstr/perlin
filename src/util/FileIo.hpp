#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <istream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::file {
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
            std::ifstream input(path, std::ios::binary);
            if (!input)
                return false;
            ReadRest(input, out);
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
