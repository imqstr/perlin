#include "client/systems/mods/ModManager.hpp"
#include "util/GamePerformance.hpp"

#include "../support/TempDirectory.hpp"
#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <miniz.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

namespace perlin::mods {
    namespace {
        namespace fs = std::filesystem;

        template <typename F> static bool WaitFor(F&& f, int ms = 8000) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
            while (std::chrono::steady_clock::now() < end) {
                ModManager::Instance().Update();
                if (f())
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            return f();
        }

        ModInfo Find(const std::string& name) {
            for (const ModInfo& info : ModManager::Instance().List())
                if (info.name == name)
                    return info;
            return {};
        }
    }

    TEST(ModManager, NoticesChangesToAModThatIsOff) {
        const perlin::test::TempDirectory temporary;
        const fs::path folder = temporary.Path() / "quiet";
        fs::create_directories(folder);
        const auto write = [&](const char* name, const char* text, int hoursAgo) {
            std::ofstream(folder / name, std::ios::binary) << text;
            fs::last_write_time(folder / name,
                                fs::file_time_type::clock::now() - std::chrono::hours(hoursAgo));
        };
        ModManager manager;
        manager.Start(temporary.Path().string());
        const auto scan = [&] {
            manager.SetDisabled({"quiet"}); // asks for a scan at once
            manager.Update();
            const auto list = manager.List();
            return list.empty() ? ModInfo{} : list.front();
        };
        write("quiet.wasm", "never loaded", 1);
        write("manifest.json", R"({"name":"First"})", 2);
        EXPECT_EQ(scan().displayName, "First");
        EXPECT_EQ(scan().state, "disabled");
        write("manifest.json", R"({"name":"Other"})", 3);
        EXPECT_EQ(scan().displayName, "Other");
        EXPECT_EQ(scan().iconPath, "");
        write("icon.png", "pixels", 4);
        EXPECT_EQ(scan().iconPath, (folder / "icon.png").string());
    }

    TEST(ModManager, LoadsReloadsAndStopsPlugins) {
        const perlin::test::TempDirectory temporary;
        const fs::path& dir = temporary.Path();
        const auto write = [&](const std::string& name, const std::vector<unsigned char>& data) {
            const fs::path folder = dir / fs::path(name).stem();
            fs::create_directories(folder);
            std::ofstream out(folder / name, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        };
        std::vector<std::string> names;
        std::vector<unsigned char> first;
#ifdef PERLIN_TEST_WASM32_ONLY
        const std::vector<std::string> plugins{"hello32", "loop_32"};
#else
        const std::vector<std::string> plugins{"hello64", "hello32", "loop_64", "loop_32"};
#endif
        for (const std::string& name : plugins) {
            std::ifstream in(perlin::test::testData("mods/data/plugins/" + name + ".wasm"), std::ios::binary);
            std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), {});
            EXPECT_FALSE(bytes.empty());
            write(name + ".wasm", bytes);
            names.push_back(name);
            if (first.empty())
                first = bytes;
        }
        {
            std::vector<unsigned char> broken = first;
            broken.resize(20);
            write("broken.wasm", broken);
        }

        auto& mm = ModManager::Instance();
        mm.Register(abi::Op::LocalMessage, [](CallContext&, abi::Reader&, abi::Writer&) {
            return abi::Status::Ok;
        });
        {
            mz_zip_archive zip{};
            EXPECT_TRUE(mz_zip_writer_init_file(&zip, (dir / "zipped.zip").string().c_str(), 0));
            const std::string manifest = "{\"name\":\"Zipped Mod\",\"main\":\"code/main.wasm\"}";
            EXPECT_TRUE(mz_zip_writer_add_mem(&zip, "zipped_mod/manifest.json", manifest.data(),
                                              manifest.size(), MZ_DEFAULT_COMPRESSION));
            EXPECT_TRUE(mz_zip_writer_add_mem(&zip, "zipped_mod/code/main.wasm", first.data(), first.size(),
                                              MZ_DEFAULT_COMPRESSION));
            EXPECT_TRUE(mz_zip_writer_finalize_archive(&zip));
            mz_zip_writer_end(&zip);
        }
        mm.Start(dir.string());
        EXPECT_TRUE(WaitFor([&] {
            return Find("zipped").state == "running";
        }));
        EXPECT_EQ(Find("zipped").displayName, "Zipped Mod");

        for (const std::string& name : names) {
            EXPECT_TRUE(WaitFor([&] {
                return Find(name).state == "running";
            })) << name
                << ": " << Find(name).state << " " << Find(name).error;
        }
        EXPECT_TRUE(WaitFor([&] {
            return Find("broken").state == "error";
        }));

        mm.Dispatch(abi::Event::Connected);
        for (int t = 0; t < 4; t++)
            mm.Dispatch(abi::Event::Tick, 300.0);
        for (const std::string& name : names) {
            const ModInfo info = Find(name);
            const bool spins = name.starts_with("loop_");
            EXPECT_EQ(info.state, (spins ? "unresponsive" : "running")) << name << " " << info.error;
        }

        const std::string reloaded = names.front();
        if (!reloaded.starts_with("loop_")) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1100));
            std::vector<unsigned char> grown = first;
            const unsigned char section[] = {0, 5, 4, 'p', 'a', 'd', '!'};
            grown.insert(grown.end(), std::begin(section), std::end(section));
            write(reloaded + ".wasm", grown);
            EXPECT_TRUE(WaitFor([&] {
                return Find(reloaded).loads == 2;
            }));
            EXPECT_EQ(Find(reloaded).state, "running");

            mm.SetDisabled({reloaded});
            EXPECT_TRUE(WaitFor([&] {
                return Find(reloaded).state == "disabled";
            }));
            mm.SetDisabled({});
            EXPECT_TRUE(WaitFor([&] {
                return Find(reloaded).state == "running";
            }));

            fs::remove_all(dir / reloaded);
            EXPECT_TRUE(WaitFor([&] {
                return Find(reloaded).name.empty();
            }));
        }

        {
            const fs::path other = fs::temp_directory_path() / "perlin_mod_selftest_second";
            fs::remove_all(other);
            fs::create_directories(other);
            std::ofstream(other / "second.wasm", std::ios::binary | std::ios::trunc)
                .write(reinterpret_cast<const char*>(first.data()),
                       static_cast<std::streamsize>(first.size()));
            ModManager independent;
            independent.Start(other.string());
            const auto running = [&] {
                for (const ModInfo& info : independent.List())
                    if (info.name == "second")
                        return info.state == "running";
                return false;
            };
            bool up = false;
            for (int i = 0; i < 400 && !up; i++) {
                independent.Update();
                up = running();
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            EXPECT_TRUE(up);
            EXPECT_TRUE(Find("second").name.empty());

            const auto install = [&](const char* id, const char* manifest) {
                const auto root = other / id;
                fs::create_directories(root);
                std::ofstream(root / "mod.wasm", std::ios::binary)
                    .write(reinterpret_cast<const char*>(first.data()),
                           static_cast<std::streamsize>(first.size()));
                std::ofstream(root / "manifest.json") << manifest;
            };
            const auto info = [&](const char* id) {
                for (const auto& entry : independent.List())
                    if (entry.name == id)
                        return entry;
                return ModInfo{};
            };
            const auto settle = [&] {
                const auto loading = [&] {
                    return std::ranges::any_of(independent.List(), [](const ModInfo& entry) {
                        return entry.state == "loading";
                    });
                };
                independent.Update();
                for (int i = 0; i < 400 && loading(); i++) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    independent.Update();
                }
            };
            install("a_consumer", R"({"main":"mod.wasm","dependencies":{"z_library":">=1.2"}})");
            independent.SetDisabled({});
            settle();
            EXPECT_EQ(info("a_consumer").error, "dependency: missing z_library");
            EXPECT_EQ(info("a_consumer").loads, 0);
            install("z_library", R"({"main":"mod.wasm","version":"1.0"})");
            independent.ReloadAll();
            settle();
            EXPECT_EQ(info("a_consumer").error, "dependency: requires z_library >=1.2");
            install("z_library", R"({"main":"mod.wasm","version":"1.2.3"})");
            independent.ReloadAll();
            settle();
            EXPECT_EQ(info("z_library").state, "running");
            EXPECT_EQ(info("a_consumer").state, "running");
            EXPECT_EQ(info("a_consumer").loads, 1);
            independent.SetDisabled({"z_library"});
            settle();
            EXPECT_EQ(info("a_consumer").error, "dependency: missing z_library");
            independent.SetDisabled({});
            settle();
            EXPECT_EQ(info("a_consumer").state, "running");
            EXPECT_EQ(info("a_consumer").loads, 2);

            // Waiting does not count against the budget of an event, computing does.
            std::atomic<bool> compute{false};
            independent.Register(abi::Op::LocalMessage, [&](CallContext&, abi::Reader&, abi::Writer&) {
                if (!compute) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                    return abi::Status::Ok;
                }
                const double start = perlin::performance::CurrentThreadCpuMilliseconds();
                while (perlin::performance::CurrentThreadCpuMilliseconds() - start < 200.0) {}
                return abi::Status::Ok;
            });
            independent.Dispatch(abi::Event::Connected, 100.0);
            EXPECT_EQ(info("second").state, "running");
            compute = true;
            independent.Dispatch(abi::Event::Connected, 100.0);
            EXPECT_EQ(info("second").state, "unresponsive");

            independent.Stop();
            fs::remove_all(other);
        }

        mm.Stop();
    }
}
