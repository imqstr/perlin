#include "network/nethernet/ServerIdentity.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using perlin::server::nethernet::ServerIdentity;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " << #c << '\n';                                     \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)
int main() {
    auto dir =
        fs::temp_directory_path() /
        ("perlite-identity-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    std::string note;
    const auto path = dir / "nethernet-identity.pem";
    std::array<std::string, 12> keys;
    std::array<uint64_t, 12> ids{};
    std::array<bool, 12> ok{};
    std::array<std::thread, 12> workers;
    for (size_t i = 0; i < workers.size(); ++i)
        workers[i] = std::thread([&, i] {
            ServerIdentity s;
            std::string n;
            ok[i] = s.LoadOrCreate(path.string(), n);
            keys[i] = s.Fingerprint();
            ids[i] = s.NetworkId();
        });
    for (auto& t : workers)
        t.join();
    for (size_t i = 0; i < keys.size(); ++i) {
        CHECK(ok[i]);
        CHECK(keys[i] == keys[0]);
        CHECK(ids[i] == ids[0]);
    }
    CHECK(!keys[0].empty());
    CHECK(ids[0] != 0);
    ServerIdentity a;
    CHECK(a.LoadOrCreate(path.string(), note));
    CHECK(a.Fingerprint() == keys[0]);
    CHECK(a.NetworkId() == ids[0]);
    CHECK(!a.Token().empty());
    CHECK(!a.SignDetached("test").empty());
#ifndef _WIN32
    CHECK((fs::status(path).permissions() & (fs::perms::group_all | fs::perms::others_all)) ==
          fs::perms::none);
#endif
    for (const auto& f : fs::directory_iterator(dir))
        CHECK(f.path() == path);
    const auto corrupt = dir / "bad.pem";
    {
        std::ofstream f(corrupt);
        f << "not a private key";
    }
    CHECK(!a.LoadOrCreate(corrupt.string(), note));
    {
        std::ifstream f(corrupt);
        std::string text;
        std::getline(f, text);
        CHECK(text == "not a private key");
    }
    const auto folder = dir / "directory.pem";
    fs::create_directory(folder);
    CHECK(!a.LoadOrCreate(folder.string(), note));
    CHECK(fs::is_directory(folder));
    CHECK(!a.LoadOrCreate((corrupt / "identity.pem").string(), note));
#ifndef _WIN32
    const auto link = dir / "symlink.pem";
    fs::create_symlink(path, link);
    CHECK(!a.LoadOrCreate(link.string(), note));
    CHECK(fs::is_symlink(link));
#endif
    fs::remove_all(dir);
    std::cout << "Identity: " << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
