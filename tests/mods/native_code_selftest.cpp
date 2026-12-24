#include "client/systems/mods/NativeCode.hpp"

#include "../support/TempDirectory.hpp"
#include "../support/TestData.hpp"
#include "host/PluginCore.hpp"
#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

namespace perlin::mods {
    namespace {
        namespace fs = std::filesystem;

        std::vector<uint8_t> readFile(const fs::path& path) {
            std::ifstream in(path, std::ios::binary);
            return {std::istreambuf_iterator<char>(in), {}};
        }

        std::vector<uint8_t> testMod(const std::string& name) {
            return readFile(perlin::test::testData("mods/data/plugins/" + name + ".wasm"));
        }

        WasmInstance::Resolver quietGame() {
            return StandardImports(
                [](uint32_t, std::span<const uint8_t>, uint8_t*, uint32_t, std::string&) {
                    return 0;
                },
                [](const std::string&) {});
        }

        class NativeCode : public testing::Test {
        protected:
            void SetUp() override {
                SetNativeCodeFolder(folder.Path() / "code");
            }
            void TearDown() override {
                SetNativeCodeFolder({});
            }

            std::vector<fs::path> kept() const {
                std::vector<fs::path> files;
                for (const auto& entry : fs::directory_iterator(folder.Path() / "code")) {
                    files.push_back(entry.path());
                }
                return files;
            }

            perlin::test::TempDirectory folder;
        };
    }

    TEST_F(NativeCode, IsReadBackOnlyWhenItIsIntact) {
        const std::vector<uint8_t> wasm{1, 2, 3}, other{1, 2, 4}, code{9, 8, 7, 6};
        EXPECT_FALSE(KeptNativeCode(wasm));
        KeepNativeCode(wasm, code);
        EXPECT_EQ(KeptNativeCode(wasm), code);
        EXPECT_FALSE(KeptNativeCode(other)) << "each module has its own code";

        ASSERT_EQ(kept().size(), 1u);
        std::fstream(kept().front(), std::ios::binary | std::ios::in | std::ios::out)
            .seekp(-1, std::ios::end)
            .put('x');
        EXPECT_FALSE(KeptNativeCode(wasm)) << "damaged code is never run";
        fs::resize_file(kept().front(), 8);
        EXPECT_FALSE(KeptNativeCode(wasm));
    }

    TEST_F(NativeCode, OnlyTheLastModulesAreKept) {
        for (uint8_t i = 0; i < 40; ++i) {
            KeepNativeCode(std::vector<uint8_t>{i}, std::vector<uint8_t>{i});
        }
        EXPECT_EQ(kept().size(), 16u);
    }

#ifndef PERLIN_TEST_WASM32_ONLY
    TEST_F(NativeCode, AModRunsTheSameFromKeptCode) {
        for (const std::string name : {"hello32", "hello64"}) {
            const auto wasm = testMod(name);
            ASSERT_FALSE(wasm.empty());
            uint32_t revision = 0;
            for (int start = 0; start < 2; ++start) {
                WasmInstance instance;
                std::string error;
                ASSERT_TRUE(instance.Load(wasm.data(), wasm.size(), quietGame(), error)) << error;
                EXPECT_EQ(instance.Is64(), name == "hello64");
                EXPECT_TRUE(ProbeExports(instance).event);
                EXPECT_FALSE(instance.Call("no such function", {}, nullptr, error));
                EXPECT_TRUE(KeptNativeCode(wasm));
                if (start == 0) {
                    revision = ReadApiRevision(instance);
                } else {
                    EXPECT_EQ(ReadApiRevision(instance), revision);
                }
            }
        }
    }

    TEST_F(NativeCode, CodeOfAnotherEngineIsMadeAgain) {
        const auto wasm = testMod("hello32");
        const std::vector<uint8_t> foreign(4096, 0x5a);
        KeepNativeCode(wasm, foreign);
        WasmInstance instance;
        std::string error;
        EXPECT_TRUE(instance.Load(wasm.data(), wasm.size(), quietGame(), error)) << error;
        EXPECT_NE(KeptNativeCode(wasm), foreign);
    }

    // (module (memory (export "memory") 1)
    //   (func $deep (export "deep") (result i32) (i32.add (call $deep) (i32.const 1)))
    //   (func (export "outside") (result i32) (i32.load (i32.const -4)))
    //   (func (export "inside") (result i32) (i32.load (i32.const 8))))
    constexpr uint8_t kFaultyMod[] = {
        0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7f, 0x03,
        0x04, 0x03, 0x00, 0x00, 0x00, 0x05, 0x03, 0x01, 0x00, 0x01, 0x07, 0x24, 0x04, 0x06, 0x6d, 0x65,
        0x6d, 0x6f, 0x72, 0x79, 0x02, 0x00, 0x04, 0x64, 0x65, 0x65, 0x70, 0x00, 0x00, 0x07, 0x6f, 0x75,
        0x74, 0x73, 0x69, 0x64, 0x65, 0x00, 0x01, 0x06, 0x69, 0x6e, 0x73, 0x69, 0x64, 0x65, 0x00, 0x02,
        0x0a, 0x19, 0x03, 0x07, 0x00, 0x10, 0x00, 0x41, 0x01, 0x6a, 0x0b, 0x07, 0x00, 0x41, 0x7c, 0x28,
        0x02, 0x00, 0x0b, 0x07, 0x00, 0x41, 0x08, 0x28, 0x02, 0x00, 0x0b};

    TEST_F(NativeCode, AFaultStopsTheModAndNotTheGame) {
        std::thread([] {
            WasmInstance instance;
            std::string error;
            ASSERT_TRUE(instance.Load(kFaultyMod, sizeof(kFaultyMod), quietGame(), error)) << error;
            uint64_t value = 1;
            EXPECT_TRUE(instance.Call("inside", {}, &value, error)) << error;
            EXPECT_EQ(value, 0u);
            EXPECT_FALSE(instance.Call("outside", {}, &value, error));
            EXPECT_TRUE(error.contains("out of bounds")) << error;
            EXPECT_FALSE(instance.Call("deep", {}, &value, error));
            EXPECT_TRUE(error.contains("stack")) << error;
            EXPECT_TRUE(instance.Call("inside", {}, &value, error)) << error;
        }).join();
    }

    TEST_F(NativeCode, AnEndlessModIsInterrupted) {
        const auto wasm = testMod("loop_32");
        WasmInstance instance;
        std::string error;
        ASSERT_TRUE(instance.Load(wasm.data(), wasm.size(), quietGame(), error)) << error;
        std::thread stop([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            instance.Interrupt();
        });
        const GuestExports exports = ProbeExports(instance);
        uint32_t flags = 0;
        bool finished = true;
        for (int tick = 0; tick < 3 && finished; ++tick) {
            finished =
                CallEvent(instance, exports, static_cast<uint32_t>(abi::Event::Tick), {}, flags, error);
        }
        stop.join();
        EXPECT_FALSE(finished);
        EXPECT_TRUE(error.ends_with("interrupted")) << error;
    }
#endif
}
