#ifdef NDEBUG
#undef NDEBUG
#endif
#include "util/PackPath.hpp"
#include <cassert>
#include <chrono>
#include <fstream>

int main() {
    namespace fs = std::filesystem;
    using namespace perlin::paths;
    const auto root =
        fs::temp_directory_path() /
        ("perlin-path-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(root);
    const auto filename = fs::path(u8"\u00a7a Winter \u96ea \U0001f332.mcpack");
    const auto name = PackName(filename);
    assert(PackPath(name) == filename);
    std::ofstream(root / filename) << "ok";
    std::string error;
    int opens = 0;
    const auto load = [&](const fs::path& path) {
        ++opens;
        return fs::is_regular_file(path);
    };
    assert(!TryPack(root.string(), std::string("bad\0pack", 8), error, load));
    assert(!error.empty() && opens == 0);
    // Reproduce a conversion failure thrown inside pack discovery.
    assert(!TryPack(root.string(), name, error, [](const fs::path&) -> bool {
        throw std::system_error(std::make_error_code(std::errc::illegal_byte_sequence));
    }));
    assert(TryPack(root.string(), name, error, load) && opens == 1);
    fs::remove_all(root);
}
