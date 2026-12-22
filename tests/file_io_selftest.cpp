#include "util/FileIo.hpp"

#include <cstdio>
#include <filesystem>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

namespace {
    class NonSeekableBuffer final : public std::streambuf {
    public:
        explicit NonSeekableBuffer(std::string& bytes) {
            setg(bytes.data(), bytes.data(), bytes.data() + bytes.size());
        }
    };

    bool CheckStreams() {
        std::string payload("a\0b\xff", 4);
        std::istringstream seekable("skip" + payload);
        seekable.seekg(4);
        std::string text = "previous value";
        perlin::file::ReadRest(seekable, text);
        if (text != payload)
            return false;
        perlin::file::ReadRest(seekable, text);
        if (!text.empty())
            return false;

        NonSeekableBuffer buffer(payload);
        std::istream stream(&buffer);
        std::vector<uint8_t> bytes;
        perlin::file::ReadRest(stream, bytes);
        return bytes == std::vector<uint8_t>{'a', 0, 'b', 255};
    }

    bool CheckFiles() {
        namespace fs = std::filesystem;
        const fs::path source = __FILE__;
        std::string text;
        std::vector<uint8_t> bytes;
        if (!perlin::file::Read(source, text) || text.empty() || !perlin::file::ReadBytes(source, bytes))
            return false;
        if (std::vector<uint8_t>(text.begin(), text.end()) != bytes)
            return false;
        for (const auto& invalid : {source.parent_path(), source / "missing"}) {
            text = "unchanged";
            bytes = {1, 2};
            if (perlin::file::Read(invalid, text) || text != "unchanged" ||
                perlin::file::ReadBytes(invalid, bytes) || bytes != std::vector<uint8_t>{1, 2})
                return false;
        }
        return true;
    }
}

int main() {
    if (!CheckStreams() || !CheckFiles()) {
        std::fputs("file and stream read contract failed\n", stderr);
        return 1;
    }
}
