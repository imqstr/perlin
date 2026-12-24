#include "util/FileIo.hpp"

#include <gtest/gtest.h>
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

    TEST(FileIo, Streams) {
        std::string payload("a\0b\xff", 4);
        std::istringstream seekable("skip" + payload);
        seekable.seekg(4);
        std::string text = "previous value";
        perlin::file::ReadRest(seekable, text);
        EXPECT_EQ(text, payload);
        perlin::file::ReadRest(seekable, text);
        EXPECT_TRUE(text.empty());

        NonSeekableBuffer buffer(payload);
        std::istream stream(&buffer);
        std::vector<uint8_t> bytes;
        perlin::file::ReadRest(stream, bytes);
        EXPECT_EQ(bytes, (std::vector<uint8_t>{'a', 0, 'b', 255}));
    }

    TEST(FileIo, Files) {
        namespace fs = std::filesystem;
        const fs::path source = __FILE__;
        std::string text;
        std::vector<uint8_t> bytes;
        EXPECT_TRUE(perlin::file::Read(source, text));
        EXPECT_FALSE(text.empty());
        EXPECT_TRUE(perlin::file::ReadBytes(source, bytes));
        EXPECT_EQ(std::vector<uint8_t>(text.begin(), text.end()), bytes);
        for (const auto& invalid : {source.parent_path(), source / "missing"}) {
            text = "unchanged";
            bytes = {1, 2};
            ASSERT_FALSE(perlin::file::Read(invalid, text));
            ASSERT_EQ(text, "unchanged");
            ASSERT_FALSE(perlin::file::ReadBytes(invalid, bytes));
            ASSERT_EQ(bytes, (std::vector<uint8_t>{1, 2}));
        }
    }
}
