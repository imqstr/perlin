#include "ScreenshotGallery.hpp"
#include "util/PackPath.hpp"
#include "util/Strings.hpp"
#include "util/FileIo.hpp"
#include "util/FileTime.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <sstream>

namespace perlin::screen::screenshots {
    namespace {
        std::string Day(fs::file_time_type time) {
            const auto stamp = std::chrono::system_clock::to_time_t(ToSystemTime(time));
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &stamp);
#else
            localtime_r(&stamp, &local);
#endif
            char date[32]{};
            std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
            return date;
        }
    }

    bool Catalog::Supported(const fs::path& path) {
        const auto ext = str::Lower(paths::PackName(path.extension()));
        return ext == ".bmp" || ext == ".png" || ext == ".jpg" || ext == ".jpeg";
    }

    void Catalog::Scan(const fs::path& path) {
        directory = path;
        shots.clear();
        favorites.clear();
        std::error_code ec;
        fs::create_directories(path, ec);
        std::istringstream input(file::Read(path / ".perlin-favorites"));
        for (std::string line; std::getline(input, line);)
            favorites.insert(line);
        for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code error;
            if (!Supported(it->path()) || !fs::is_regular_file(it->symlink_status(error)))
                continue;
            const auto modified = it->last_write_time(error);
            const auto name = paths::PackName(it->path().filename());
            if (!error && name.find_first_of("\r\n") == std::string::npos)
                shots.push_back({name, Day(modified), modified});
        }
        if (ec)
            message = "Cannot read screenshots folder";
        std::ranges::sort(shots, [](const Shot& a, const Shot& b) {
            return a.modified == b.modified ? a.name < b.name : a.modified > b.modified;
        });
        Filter();
    }

    void Catalog::Filter() {
        preview = -1;
        row = 0;
        filtered.clear();
        const auto needle = str::Lower(search);
        for (int i = 0; i < static_cast<int>(shots.size()); ++i) {
            const auto& shot = shots[i];
            if ((!onlyFavorites || favorites.contains(shot.name)) &&
                (needle.empty() || str::Lower(shot.name).contains(needle) || shot.day.contains(needle)))
                filtered.push_back(i);
        }
        if (oldest)
            std::ranges::reverse(filtered);
    }

    void Catalog::Toggle(int index) {
        const auto& name = shots.at(index).name;
        if (!favorites.erase(name))
            favorites.insert(name);
        std::string list;
        for (const auto& entry : favorites)
            list += entry + "\n";
        if (!file::Write(directory / ".perlin-favorites", list))
            message = "Could not save favorites";
        if (onlyFavorites && preview < 0) {
            const int previous = row;
            Filter();
            row = previous;
        }
    }

    void Catalog::Step(int direction) {
        if (preview < 0 || filtered.empty())
            return;
        const int count = static_cast<int>(filtered.size());
        preview = (preview + direction + count) % count;
    }

    bool Catalog::Back() {
        if (preview >= 0) {
            preview = -1;
            if (onlyFavorites) {
                const int previous = row;
                Filter();
                row = previous;
            }
        } else if (focus || !search.empty()) {
            focus = false;
            search.clear();
            Filter();
        } else
            return false;
        return true;
    }

    bool Catalog::Import(const fs::path& path) {
        std::error_code ec;
        if (directory.empty() || !Supported(path) || !fs::is_regular_file(path, ec))
            return false;
        auto target = directory / path.filename();
        if (fs::equivalent(path, target, ec))
            return true;
        for (int i = 1; i < 10000; ++i) {
            if (fs::copy_file(path, target, fs::copy_options::none, ec))
                return true;
            if (ec != std::errc::file_exists)
                break;
            target = directory / path.stem();
            target += "_" + std::to_string(i);
            target += path.extension();
        }
        return false;
    }
}
