#include "client/systems/multiplayer/java/GameSession.hpp"

#include "network/http/Http.hpp"
#include "util/FileIo.hpp"

#include <filesystem>
#include <map>
#include <thread>

namespace perlin {
    namespace {
        namespace fs = std::filesystem;
        namespace modern = java::v763;

        void TrimPackCache(const fs::path& current) {
            std::error_code ec;
            std::multimap<fs::file_time_type, fs::path> files;
            fs::directory_iterator it(current.parent_path(), ec);
            while (!ec && it != fs::directory_iterator{}) {
                if (it->path() != current && it->is_regular_file(ec))
                    files.emplace(it->last_write_time(ec), it->path());
                it.increment(ec);
            }

            while (files.size() >= 10) {
                fs::remove(files.begin()->second, ec);
                files.erase(files.begin());
            }
        }

        bool FetchServerPack(const std::string& url, const std::string& username, const std::string& uuid,
                             const fs::path& path, const std::string& hash, const std::atomic<bool>& cancel) {
            modern::PackUrl target;
            if (cancel || !modern::ParsePackUrl(url, target))
                return false;

            std::error_code ec;
            if (fs::file_size(path, ec) <= modern::kPackLimit && !ec &&
                modern::ValidatePack(file::Read(path), hash))
                return true;

            const std::map<std::string, std::string> headers = {
                {"X-Minecraft-Username", username}, {"X-Minecraft-UUID", uuid},
                {"X-Minecraft-Version", "1.20.1"},  {"X-Minecraft-Version-ID", "1.20.1"},
                {"X-Minecraft-Pack-Format", "15"},  {"User-Agent", "Minecraft Java/1.20.1"},
            };

            const auto response =
                http::Request(target.host, target.port, target.tls, "GET", target.path, {}, {}, headers, 60);
            if (cancel || response.status < 200 || response.status >= 300 ||
                !modern::ValidatePack(response.body, hash))
                return false;

            if (cancel || !file::Write(path, response.body))
                return false;

            TrimPackCache(path);
            return true;
        }
    }

    bool java::Screens::CanFetchPack1201(const std::string& url, const std::string& hash) {
        CancelPack();
        modern::PackUrl target;
        if (modern::ParsePackUrl(url, target))
            return true;

        SendPackStatus(hash, modern::PackStatus::Failed);
        return false;
    }

    void java::Screens::DownloadPack1201(const std::string& url, const std::string& hash) {
        auto job = std::make_shared<PackJob>();
        job->hash = hash;
        job->path = (fs::path(PackDir()) / "763" / modern::PackDigest(url)).string();
        packJob = job;

        auto uuid = game.javaPlay.Transport() ? game.javaPlay.Transport()->UUID() : std::string();
        std::erase(uuid, '-');
        std::thread(Fetch1201Pack, job, url, game.Connection().playerName, std::move(uuid)).detach();
    }

    void java::Screens::Fetch1201Pack(std::shared_ptr<PackJob> job, std::string url, std::string username,
                                      std::string uuid) {
        job->valid = FetchServerPack(url, username, uuid, job->path, job->hash, job->cancel);
        job->done = true;
    }
}
