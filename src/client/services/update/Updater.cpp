#include "util/TaskGroup.hpp"
#include "client/services/update/Updater.hpp"
#include "client/services/update/UpdatePackage.hpp"

#include "util/Log.hpp"
#include "util/Paths.hpp"
#include "util/Platform.hpp"
#include "util/Version.hpp"

#include <SDL3/SDL_misc.h>

#include <algorithm>
#include <cstdlib>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>
#include <thread>
#include <vector>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#else
#include "network/http/FastDownload.hpp"
#include "network/http/Http.hpp"
#include "util/JsonValue.hpp"
#include "util/ZipFile.hpp"
#endif

#if defined(_WIN32)
#include <windows.h>
#if !defined(PERLIN_UWP)
#include <shellapi.h>
#endif
#elif !defined(__EMSCRIPTEN__)
#include <sys/stat.h>
#if defined(__OpenBSD__) || defined(__NetBSD__)
#include <sys/utsname.h>
#endif
#include <unistd.h>
#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <jni.h>
#elif !defined(PERLIN_IOS)

#include <spawn.h>
extern char** environ;
#endif
#endif

#ifndef PERLIN_BUILD_COMMIT
#define PERLIN_BUILD_COMMIT ""
#endif
#ifndef PERLIN_UPDATE_REPO
#define PERLIN_UPDATE_REPO ""
#endif
#ifndef PERLIN_UPDATE_ASSET
#define PERLIN_UPDATE_ASSET ""
#endif

#ifndef PERLIN_UPDATE_CHANNEL
#define PERLIN_UPDATE_CHANNEL "nightly"
#endif
#ifndef PERLIN_UPDATE_RUN
#define PERLIN_UPDATE_RUN 0
#endif

namespace fs = std::filesystem;

#if defined(__EMSCRIPTEN__)

// clang-format off
EM_JS(void, perlin_js_check_version, (), {
    fetch("version.json", {cache: "no-store"})
        .then(function (r) { return r.ok ? r.json() : null; })
        .then(function (v) {
            if (!v || !v.commit) { _perlin_web_version(0); return; }
            var size = lengthBytesUTF8(v.commit) + 1;
            var ptr = _malloc(size);
            stringToUTF8(v.commit, ptr, size);
            _perlin_web_version(ptr);
            _free(ptr);
        })
        .catch(function () { _perlin_web_version(0); });
});
// clang-format on
// clang-format off
EM_JS(void, perlin_js_reload_fresh, (), {
    var reload = function () { location.reload(); };
    if (!self.caches) { reload(); return; }
    caches.keys()
        .then(function (keys) { var scope = new URL(".", location.href).href;
            return Promise.all(keys.filter(function (k) {
                return k.indexOf("perlin-static-") === 0 && k.endsWith(":" + scope);
            }).map(function (k) { return caches.delete(k); })); })
        .then(reload, reload);
});
// clang-format on

#endif

namespace perlin::update {
    namespace {
        constexpr std::string_view kCommit = PERLIN_BUILD_COMMIT;
        constexpr std::string_view kRepo = PERLIN_UPDATE_REPO;
        constexpr std::string_view kAsset = PERLIN_UPDATE_ASSET;
        constexpr std::string_view kStageDir = ".perlin-update";
        constexpr std::string_view kOldSuffix = ".perlin-old";

        enum class Kind { Desktop, Android, Ios, Xbox, Web };
        constexpr Kind kKind = [] {
#ifdef PERLIN_UWP
            return Kind::Xbox;
#endif
            switch (platform::kOs) {
            case platform::Os::Web:
                return Kind::Web;
            case platform::Os::Android:
                return Kind::Android;
            case platform::Os::Ios:
                return Kind::Ios;
            default:
                return Kind::Desktop;
            }
        }();

        constexpr int kAutomatic = 0, kNightly = -1, kStableChoice = -2, kPrevious = -3, kHistory = -4;
        struct Shared {
            std::mutex mutex;
            Status status;
            std::string downloadUrl, previousLabel;
            int previousRun = 0, targetRun = 0, skipThrough = 0;
            UpdateChoices history;
            bool historyVisible = false, historyLoading = false;
            std::string historyError;
            std::string digest;
            fs::path payload, marker;
            std::atomic<bool> restart{false};
            std::atomic<bool> started{false};
        };
        Shared& State_() {
            static Shared s;
            return s;
        }

        void Set(State state, std::string message, float progress = 0) {
            Shared& s = State_();
            std::lock_guard lock(s.mutex);
            s.status.state = state;
            s.status.message = std::move(message);
            s.status.progress = progress;
        }

        std::string Short(std::string_view sha) {
            return std::string(sha.substr(0, 7));
        }

        constexpr bool kStable = std::string_view(PERLIN_UPDATE_CHANNEL) == "stable";

        std::string ReleasePage(bool stable) {
            return "https://github.com/" + std::string(kRepo) +
                   (stable ? "/releases/latest" : "/releases/tag/nightly");
        }

        std::string AssetUrl(std::string_view tag, std::string_view asset) {
            return "https://github.com/" + std::string(kRepo) + "/releases/download/" + std::string(tag) +
                   "/" + std::string(asset);
        }

        std::string AppImagePath() {
#if defined(__linux__) && !defined(__ANDROID__)
            if (const char* p = std::getenv("APPIMAGE"); p && *p)
                return p;
#endif
            return {};
        }

        Package CurrentPackage() {
            if constexpr (kKind == Kind::Ios)
                return Package::Ipa;
            if constexpr (kKind == Kind::Xbox)
                return Package::Xbox;
            if constexpr (kKind == Kind::Android)
                return Package::Apk;
#if defined(_WIN32) && !defined(PERLIN_UWP)
            const fs::path exe = paths::ExeDir();
            std::error_code ec;
            if (fs::exists(exe / "package-managed.txt", ec))
                return Package::Msi;
            if (fs::exists(exe / "inno-installed.txt", ec) || fs::exists(exe / "unins000.dat", ec))
                return Package::Setup;
#elif defined(__linux__) && !defined(__ANDROID__)
            if (std::getenv("FLATPAK_ID") != nullptr)
                return Package::Flatpak;
            if (!AppImagePath().empty())
                return Package::AppImage;
            std::error_code ec;
            if (fs::exists(fs::path(paths::ExeDir()) / "package-managed.txt", ec))
                return Package::Deb;
#endif
            return Package::Archive;
        }

#if !defined(__EMSCRIPTEN__)

        fs::path FindInstallRoot() {
            fs::path exe = paths::ExeDir();
#if defined(__APPLE__)
            for (fs::path p = exe; p.has_parent_path() && p != p.parent_path(); p = p.parent_path())
                if (p.extension() == ".app")
                    return p.parent_path();
#endif
            return exe;
        }

        const fs::path& InstallRoot() {
            // /proc/self/exe follows the running binary into its backup directory.
            static const auto root = FindInstallRoot();
            return root;
        }

        fs::path StageRoot(Package package, bool stable) {
            if (package == Package::Archive)
                return InstallRoot() / std::string(kStageDir);
            if (package == Package::AppImage)
                return AppImagePath() + ".perlin-update";
            return fs::path(paths::DataDir()) / "update" / std::string(stable ? "stable" : "nightly");
        }

        std::string LatestCommit() {
            const http::Response r = http::Request(
                "api.github.com", 443, true, "GET", "/repos/" + std::string(kRepo) + "/git/ref/tags/nightly",
                {}, {}, {{"User-Agent", "Perlin-updater"}, {"Accept", "application/vnd.github+json"}}, 15);
            if (r.status != 200)
                return {};
            const size_t object = r.body.find("\"object\"");
            const size_t key = r.body.find("\"sha\"", object == std::string::npos ? 0 : object);
            if (key == std::string::npos)
                return {};
            const size_t open = r.body.find('"', r.body.find(':', key) + 1);
            const size_t close = r.body.find('"', open + 1);
            return open == std::string::npos || close == std::string::npos
                       ? std::string()
                       : r.body.substr(open + 1, close - open - 1);
        }

        bool Extract(const fs::path& zipPath, const fs::path& into) {
            mz_zip_archive zip{};
            FILE* file = nullptr;
            if (!OpenZipReader(zip, zipPath, file))
                return false;
            bool ok = true;
            const mz_uint count = mz_zip_reader_get_num_files(&zip);
            for (mz_uint i = 0; i < count && ok; i++) {
                mz_zip_archive_file_stat st;
                if (!mz_zip_reader_file_stat(&zip, i, &st))
                    continue;
                const std::string name = st.m_filename;
                if (name.starts_with("__MACOSX/") || name.contains(".."))
                    continue;
                const fs::path out = into / fs::path(name).relative_path();
                std::error_code ec;
                if (st.m_is_directory) {
                    fs::create_directories(out, ec);
                    continue;
                }
                fs::create_directories(out.parent_path(), ec);
                const uint32_t mode =
                    (st.m_version_made_by >> 8) == 3 ? (st.m_external_attr >> 16) & 0xFFFF : 0;
#if !defined(_WIN32)
                if ((mode & 0170000) == 0120000) {
                    size_t size = 0;
                    void* target = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
                    if (target) {
                        fs::create_symlink(std::string(static_cast<char*>(target), size), out, ec);
                        mz_free(target);
                    }
                    continue;
                }
#endif
                ok = mz_zip_reader_extract_to_file(&zip, i, out.string().c_str(), 0);
#if !defined(_WIN32)

                const bool executable = name.contains("/Contents/MacOS/") ||
                                        (!name.contains('/') && fs::path(name).extension().empty());
                if (ok && ((mode & 0777) || executable))
                    ::chmod(out.c_str(), (mode & 0777) ? (mode & 0777) : 0755);
#endif
            }
            mz_zip_reader_end(&zip);
            if (file)
                std::fclose(file);
            return ok;
        }

        bool FetchPackage(const std::string& url, const fs::path& path) {
            download::Progress progress;
            std::atomic<bool> done{false};
            std::thread watcher([&] {
                while (!done) {
                    const uint64_t total = progress.total.load();
                    Set(State::Downloading, "Downloading update...",
                        total ? static_cast<float>(progress.done.load()) / static_cast<float>(total) : 0.0f);
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                }
            });
            bool fetched = false;
            try {
                fetched = download::Fetch(url, path, &progress);
            } catch (...) {
                done = true;
                watcher.join();
                throw;
            }
            done = true;
            watcher.join();
            return fetched;
        }

        bool CompatibleArchive(const fs::path& files) {
#if defined(__OpenBSD__) || defined(__NetBSD__)
            utsname host{};
            if (uname(&host) != 0)
                return false;
            std::ifstream build(files / "BSD-BUILD.txt");
            std::string line, system, release, machine;
            std::getline(build, line);
            return (build >> system >> release >> machine) && system == host.sysname &&
                   release == host.release && machine == host.machine;
#else
            (void)files;
            return true;
#endif
        }

        std::string HistoryUrl() {
            return AssetUrl("nightly-history", "history.json");
        }

        bool LoadHistory(json::Value& history) {
            const auto response = http::GetUrl(HistoryUrl(), {{"User-Agent", "Perlin-updater"}}, 15);
            std::string error;
            return response.status == 200 && json::Value::Parse(response.body, history, error) &&
                   history.IsArray();
        }

        int RunOf(const json::Value& entry) {
            const auto* run = entry.Find("run");
            const double n = run && run->IsNumber() ? run->NumberOr() : 0;
            return n > 0 && n <= 2100000000 && static_cast<int>(n) == n ? static_cast<int>(n) : 0;
        }

        void Work(int choice) {
            const bool manual = choice != kAutomatic;
            const bool stable = choice == kStableChoice || (!manual && kStable);
            const bool archived = choice > 0;
            const Package package = CurrentPackage();
            const std::string asset = PackageAsset(package, kAsset);
            json::Value document;
            const json::Value* selected = &document;
            if (archived) {
                if (!LoadHistory(document)) {
                    Set(State::Failed, "Could not load nightly history");
                    return;
                }
                selected = nullptr;
                for (const auto& item : document.ArrayOrEmpty())
                    if (RunOf(item) == choice)
                        selected = &item;
                if (!selected) {
                    Set(State::Failed, "Nightly has expired");
                    return;
                }
            } else {
                const auto response = http::GetUrl(stable ? ReleasePage(true) + "/download/downloads.json"
                                                          : AssetUrl("nightly", "downloads.json"),
                                                   {{"User-Agent", "Perlin-updater"}}, 15);
                std::string error;
                if (response.status != 200 || !json::Value::Parse(response.body, document, error)) {
                    Set(State::Failed, "Could not check for updates");
                    return;
                }
            }
            const auto& downloads = *selected;
            const auto* commit = downloads.Find("commit");
            const auto* files = downloads.Find("files");
            const auto* release = downloads.Find("tag");
            if (!commit || !commit->IsString() || !IsReleaseCommit(commit->StringOrEmpty()) || !files ||
                !files->IsArray() || !release || !release->IsString() ||
                !IsReleaseTag(release->StringOrEmpty()) ||
                (release->StringOrEmpty() == "nightly") == stable) {
                Set(State::Failed, "Release metadata is invalid");
                return;
            }
            const std::string& sha = commit->StringOrEmpty();
            const int sequence = RunOf(downloads);
            if (!sequence) {
                Set(State::Failed, "Invalid release build number");
                return;
            }
            if (sequence == PERLIN_UPDATE_RUN ||
                (!manual && (AlreadyInstalled(false, sha == kCommit, sequence, PERLIN_UPDATE_RUN) ||
                             sequence <= State_().skipThrough))) {
                Set(State::UpToDate, manual ? "Already installed" : "Up to date");
                return;
            }
            if (!stable && !archived && sha != LatestCommit()) {
                Set(State::Failed, "Nightly release is still publishing");
                return;
            }
            const auto found = std::ranges::find_if(files->ArrayOrEmpty(), [&](const json::Value& file) {
                const auto* name = file.Find("name");
                return name && name->IsString() && name->StringOrEmpty() == asset;
            });
            if (found == files->ArrayOrEmpty().end()) {
                Set(State::UpToDate, "No new package for this installation");
                return;
            }
            const auto* digest = found->Find("sha256");
            if (!digest || !digest->IsString() || digest->StringOrEmpty().size() != 64) {
                Set(State::Failed, "Update checksum is missing");
                return;
            }
            const auto url = archived ? AssetUrl("nightly-history", std::to_string(sequence) + "-" + asset)
                                      : AssetUrl(release->StringOrEmpty(), asset);
            {
                auto& shared = State_();
                std::lock_guard lock(shared.mutex);
                shared.downloadUrl = url;
                shared.targetRun = sequence;
                shared.digest = digest->StringOrEmpty();
                shared.status.latest = Short(sha);
            }
            if (manual && sequence < PERLIN_UPDATE_RUN && UsesInstaller(package)) {
                Set(State::Available, "Older build - open download (OS restrictions apply)");
                return;
            }
            if (package == Package::Ipa || package == Package::Xbox) {
                Set(State::Available, package == Package::Ipa
                                          ? "Update available - open release"
                                          : "Update available - install in Xbox Device Portal");
                return;
            }

            const fs::path dir =
                StageRoot(package, stable) / (std::to_string(sequence) + "-" + sha + "-" + asset);
            const fs::path archive = dir / asset;
            std::error_code ec;
            fs::create_directories(dir, ec);
            if (ec) {
                Set(State::Available, "Update " + Short(sha) + " available (this folder is read-only)");
                return;
            }
            if (!VerifyPackage(archive, digest->StringOrEmpty())) {
                fs::remove(archive, ec);
                if (!FetchPackage(url, archive)) {
                    Set(State::Failed, "Update download failed");
                    return;
                }
                if (!VerifyPackage(archive, digest->StringOrEmpty())) {
                    fs::remove(archive, ec);
                    Set(State::Failed, "Update checksum mismatch");
                    return;
                }
            }

            fs::path payload = archive;
            if (package == Package::Archive) {
                payload = dir / "files";
                fs::remove_all(payload, ec);
                if (ec || !Extract(archive, payload)) {
                    Set(State::Failed, "Update package is damaged");
                    return;
                }
                if (!CompatibleArchive(payload)) {
                    Set(State::Available, "New archive targets a different BSD release");
                    return;
                }
            }
#if defined(__linux__) && !defined(__ANDROID__)
            if (package == Package::AppImage && ::chmod(payload.c_str(), 0755) != 0) {
                Set(State::Failed, "Could not make the AppImage executable");
                return;
            }
#endif
            State_().payload = std::move(payload);
            if (manual)
                Set(State::Ready,
                    std::string(UsesInstaller(package) ? "Install " : "Restart to install ") +
                        (stable ? release->StringOrEmpty() : "nightly #" + std::to_string(sequence)));
            else
                Set(State::Ready, UsesInstaller(package) ? "Install update" : "Restart to update");
        }

        fs::path BackupDir(int run) {
            const auto image = AppImagePath();
            const auto base =
                image.empty() ? InstallRoot() / ".perlin-rollback" : fs::path(image + ".rollback");
            return base / std::to_string(run);
        }

        fs::path PrimaryName() {
            if (!AppImagePath().empty())
                return "image";
#if defined(__APPLE__)
            for (fs::path p = paths::ExeDir(); p.has_parent_path() && p != p.parent_path();
                 p = p.parent_path())
                if (p.extension() == ".app")
                    return p.filename();
#endif
            return fs::path(paths::ExePath()).filename();
        }

        bool Install(const fs::path& staged, int targetRun) {
            if (targetRun <= 0 || targetRun == PERLIN_UPDATE_RUN)
                return false;
            const auto backup = BackupDir(targetRun);
            const auto files = backup / "files";
            std::error_code ec;
            if (fs::exists(backup, ec)) {
                if (!fs::is_regular_file(backup / "previous", ec))
                    return false;
                fs::remove_all(backup, ec);
                if (ec)
                    return false;
            }
            if (!fs::create_directories(backup, ec))
                return false;
            // Do not immediately reinstall a build the player just rolled back from.
            const int skip =
                targetRun < PERLIN_UPDATE_RUN ? std::max(State_().skipThrough, PERLIN_UPDATE_RUN) : 0;
            std::ofstream meta(backup / "previous");
            meta << PERLIN_UPDATE_RUN << ' ' << skip << '\n' << kVersion << ' ' << BuildLabel() << '\n';
            meta.close();
            if (!meta)
                return false;
            if (const std::string image = AppImagePath(); !image.empty()) {
                if (!fs::create_directory(files, ec))
                    return false;
                fs::create_hard_link(image, files / "image", ec);
                if (ec && !fs::copy_file(image, files / "image", ec))
                    return false;
                fs::rename(staged, image, ec);
                if (ec)
                    return false;
                fs::remove_all(StageRoot(Package::AppImage, kStable), ec);
            } else {
                if (!SwapPackage(InstallRoot(), staged, files, PrimaryName()))
                    return false;
                fs::remove_all(StageRoot(Package::Archive, kStable), ec);
            }
            if (State_().previousRun)
                fs::remove_all(BackupDir(PERLIN_UPDATE_RUN), ec);
            Log("update", "installed build {} and retained build {}", targetRun, PERLIN_UPDATE_RUN);
            return true;
        }

        void Relaunch() {
            const fs::path root = InstallRoot();
#if defined(__linux__) && !defined(__ANDROID__)
            if (const std::string image = AppImagePath(); !image.empty()) {
                char* argv[] = {const_cast<char*>(image.c_str()), nullptr};
                pid_t pid = 0;
                posix_spawn(&pid, image.c_str(), nullptr, nullptr, argv, environ);
                return;
            }
#endif
#if defined(__ANDROID__) || defined(PERLIN_IOS)
            (void)root;
#elif defined(PERLIN_UWP)
            (void)root;
#elif defined(_WIN32)
            wchar_t path[MAX_PATH * 4] = {};
            if (!GetModuleFileNameW(nullptr, path, MAX_PATH * 4))
                return;
            const fs::path exe = root / fs::path(path).filename();
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            std::wstring line = L"\"" + exe.wstring() + L"\"";
            if (CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(),
                               &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
#elif defined(__APPLE__)
            fs::path app;
            for (fs::path p = paths::ExeDir(); p.has_parent_path() && p != p.parent_path();
                 p = p.parent_path())
                if (p.extension() == ".app")
                    app = root / p.filename();
            if (app.empty())
                return;
            const std::string target = app.string();
            char* argv[] = {const_cast<char*>("open"), const_cast<char*>("-n"),
                            const_cast<char*>(target.c_str()), nullptr};
            pid_t pid = 0;
            posix_spawn(&pid, "/usr/bin/open", nullptr, nullptr, argv, environ);
#else

            std::string self = fs::path(paths::ExePath()).filename().string();
            if (self.ends_with(kOldSuffix))
                self.resize(self.size() - kOldSuffix.size());
            if (self.empty())
                self = "Perlin";
            const std::string target = (root / self).string();
            char* argv[] = {const_cast<char*>(target.c_str()), nullptr};
            pid_t pid = 0;
            posix_spawn(&pid, target.c_str(), nullptr, nullptr, argv, environ);
#endif
        }

#if defined(__ANDROID__)

        bool InstallApk(const fs::path& apk) {
            auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
            auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
            if (!env || !activity)
                return false;
            jclass cls = env->GetObjectClass(activity);
            jmethodID method = env->GetMethodID(cls, "installApk", "(Ljava/lang/String;)Z");
            bool ok = false;
            if (method) {
                jstring path = env->NewStringUTF(apk.string().c_str());
                ok = env->CallBooleanMethod(activity, method, path);
                env->DeleteLocalRef(path);
            }
            if (env->ExceptionCheck())
                env->ExceptionClear();
            env->DeleteLocalRef(cls);
            env->DeleteLocalRef(activity);
            return ok;
        }
#endif
#endif

    }

    bool Supported() {
        if constexpr (kKind == Kind::Web)
            return !kCommit.empty();
        // Initial OpenBSD/NetBSD packages are release-specific. Do not silently
        // replace a user's binary with one built against a newer BSD release.
        if (std::getenv("SNAP") || (kKind == Kind::Desktop && paths::ExeDir().empty()))
            return false;
        return !kCommit.empty() && !kRepo.empty() && !PackageAsset(CurrentPackage(), kAsset).empty();
    }

    int BuildNumber() {
        return PERLIN_UPDATE_RUN;
    }

    std::string BuildLabel() {
        if (kCommit.empty())
            return "dev build";
        return (kStable ? "stable " : "nightly ") + Short(kCommit);
    }

    bool RecoverySuggested() {
#if !defined(__EMSCRIPTEN__)
        if (kKind != Kind::Desktop || !Supported() || std::getenv("PERLIN_NO_UPDATE") ||
            PERLIN_UPDATE_RUN <= 0)
            return false;
        const Package package = CurrentPackage();
        if (package != Package::Archive && package != Package::AppImage)
            return false;
        auto& shared = State_();
        const auto backup = BackupDir(PERLIN_UPDATE_RUN);
        std::error_code ec;
        int previous = 0, skip = 0;
        std::ifstream meta(backup / "previous");
        if (!(meta >> previous >> skip) || previous <= 0 || previous == PERLIN_UPDATE_RUN ||
            !fs::exists(backup / "files" / PrimaryName(), ec))
            return false;
        shared.previousRun = previous;
        shared.skipThrough = skip;
        std::getline(meta >> std::ws, shared.previousLabel);
        shared.marker = backup / "starting";
        int attempts = 0;
        std::ifstream(shared.marker) >> attempts;
        attempts = std::clamp(attempts, 0, 3);
        std::ofstream(shared.marker) << attempts + 1;
        return attempts >= 3;
#else
        return false;
#endif
    }

    void StartupComplete() {
        auto& marker = State_().marker;
        if (!marker.empty()) {
            std::error_code ec;
            fs::remove(marker, ec);
            marker.clear();
        }
    }

    bool RecoverPrevious() {
#if !defined(__EMSCRIPTEN__)
        const int run = State_().previousRun;
        if (run <= 0)
            return false;
        auto files = BackupDir(PERLIN_UPDATE_RUN) / "files";
        if (!AppImagePath().empty())
            files /= "image";
        if (!Install(files, run)) {
            Log("update", "could not restore the previous build");
            return false;
        }
        Relaunch();
        return true;
#else
        return false;
#endif
    }

#if !defined(__EMSCRIPTEN__)
    static void BeginCheck(int choice) {
        auto& shared = State_();
        {
            std::lock_guard lock(shared.mutex);
            const auto& status = shared.status;
            if (status.state == State::Checking || status.state == State::Downloading || shared.restart)
                return;
            shared.downloadUrl.clear();
            if (choice == kPrevious && shared.previousRun > 0) {
                shared.targetRun = kPrevious;
                shared.status = {State::Ready, 0, {}, "Restart to restore " + shared.previousLabel, true};
                return;
            }
            shared.status = {State::Checking, 0, {}, "Checking for updates...", choice != kAutomatic};
        }
        ProcessTasks().Run([choice] {
            try {
                Work(choice);
            } catch (const std::exception& e) {
                Set(State::Failed, std::string("Update failed: ") + e.what());
            }
        });
    }
#endif

    UpdateChoices Choices() {
        if (std::getenv("PERLIN_NO_UPDATE"))
            return {};
        auto& shared = State_();
        std::lock_guard lock(shared.mutex);
        UpdateChoices rows{{0, "Installed: " + std::string(kVersion) + " " + BuildLabel() + " (#" +
                                   std::to_string(PERLIN_UPDATE_RUN) + ")"}};
        const auto& status = shared.status;
        if (status.state == State::Checking || status.state == State::Downloading) {
            rows.emplace_back(0, status.state == State::Checking
                                     ? status.message
                                     : status.message + " " +
                                           std::to_string(static_cast<int>(status.progress * 100)) + "%");
            return rows;
        }
        if (status.manual) {
            if (status.state == State::Ready || status.state == State::Available)
                rows.emplace_back(0, "Title screen: " + status.message);
            else if (!status.message.empty())
                rows.emplace_back(0, status.message);
        }
        if (shared.previousRun > 0)
            rows.emplace_back(kPrevious, "Restore previous: " + shared.previousLabel);
        if (!kStable)
            rows.emplace_back(kStableChoice, "Return to stable");
        rows.emplace_back(kNightly, "Download latest nightly");
#ifdef __EMSCRIPTEN__
        rows.emplace_back(kHistory, "Nightly history");
#else
        if (shared.historyLoading)
            rows.emplace_back(0, "Loading nightly history...");
        else if (!shared.historyError.empty())
            rows.emplace_back(kHistory, shared.historyError);
        else {
            rows.emplace_back(kHistory, shared.historyVisible ? "Hide nightly history" : "Nightly history");
            if (shared.historyVisible)
                rows.insert(rows.end(), shared.history.begin(), shared.history.end());
        }
#endif
        return rows;
    }

    void Select(int choice) {
        if (!choice || !Supported() || std::getenv("PERLIN_NO_UPDATE"))
            return;
#ifdef __EMSCRIPTEN__
        SDL_OpenURL((choice == kHistory
                         ? "https://github.com/" + std::string(kRepo) + "/releases/tag/nightly-history"
                         : ReleasePage(choice == kStableChoice))
                        .c_str());
#else
        if (choice != kHistory) {
            BeginCheck(choice);
            return;
        }
        auto& shared = State_();
        {
            std::lock_guard lock(shared.mutex);
            if (shared.historyLoading)
                return;
            if (shared.historyVisible) {
                shared.historyVisible = false;
                return;
            }
            shared.historyLoading = true;
        }
        ProcessTasks().Run([] {
            UpdateChoices rows;
            try {
                json::Value history;
                const auto asset = PackageAsset(CurrentPackage(), kAsset);
                if (LoadHistory(history)) {
                    for (const auto& entry : history.ArrayOrEmpty()) {
                        const int run = RunOf(entry);
                        const auto* commit = entry.Find("commit");
                        const auto* files = entry.Find("files");
                        if (!run || !commit || !IsReleaseCommit(commit->StringOrEmpty()) || !files ||
                            !files->IsArray())
                            continue;
                        const bool available =
                            std::ranges::any_of(files->ArrayOrEmpty(), [&](const json::Value& f) {
                                const auto* name = f.Find("name");
                                return name && name->StringOrEmpty() == asset;
                            });
                        if (!available)
                            continue;
                        const bool current = run == PERLIN_UPDATE_RUN;
                        rows.emplace_back(current ? 0 : run, "Nightly #" + std::to_string(run) + " - " +
                                                                 Short(commit->StringOrEmpty()) +
                                                                 (current ? " (installed)" : ""));
                        if (rows.size() == 10)
                            break;
                    }
                }
            } catch (const std::exception& e) {
                Log("update", "nightly history unavailable: {}", e.what());
            }
            auto& state = State_();
            std::lock_guard lock(state.mutex);
            state.historyLoading = false;
            state.historyVisible = !rows.empty();
            state.historyError = rows.empty() ? "History unavailable - retry" : "";
            state.history = std::move(rows);
        });
#endif
    }

    void Start(bool enabled) {
        if (!Supported() || !enabled) {
            Set(State::Disabled, Supported() ? "Auto update is off" : "");
            return;
        }
        if (State_().started.exchange(true))
            return;
#if defined(__EMSCRIPTEN__)
        Set(State::Checking, "Checking for updates...");
        perlin_js_check_version();
#else
        BeginCheck(kAutomatic);
#endif
    }

    Status Current() {
        Shared& s = State_();
        std::lock_guard lock(s.mutex);
        return s.status;
    }

    bool InstallPending() {
#if defined(__ANDROID__)
        auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        if (!env)
            return false;
        auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!activity)
            return false;
        jclass cls = env->GetObjectClass(activity);
        jmethodID method = cls ? env->GetMethodID(cls, "updatePending", "()Z") : nullptr;
        bool pending = method && env->CallBooleanMethod(activity, method);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            pending = false;
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return pending;
#else
        return false;
#endif
    }

    bool Act() {
        const Status status = Current();
#if defined(__EMSCRIPTEN__)
        if (status.state == State::Available)
            perlin_js_reload_fresh();
#else
        if (status.state == State::Available) {
            const auto& shared = State_();
            SDL_OpenURL((shared.downloadUrl.empty() ? ReleasePage(kStable) : shared.downloadUrl).c_str());
            return false;
        }
        if (status.state != State::Ready)
            return false;
        const Package package = CurrentPackage();
        const auto& shared = State_();
        if (UsesInstaller(package)) {
            if (!VerifyPackage(shared.payload, shared.digest)) {
                Set(State::Failed, "Update checksum mismatch");
                return false;
            }
#if defined(__ANDROID__)
            if (InstallApk(shared.payload))
                return false;
#elif defined(_WIN32) && !defined(PERLIN_UWP)
            if (package == Package::Msi || package == Package::Setup) {
                const auto executable = shared.payload.wstring();
                if (package == Package::Setup) {
                    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", executable.c_str(),
                                                                L"/NORESTART", nullptr, SW_SHOWNORMAL)) > 32)
                        return true;
                } else {
                    wchar_t system[MAX_PATH]{};
                    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
                    if (length && length < MAX_PATH) {
                        const auto installer = fs::path(system) / "msiexec.exe";
                        const auto parameters = L"/i \"" + executable + L"\" /norestart";
                        if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"runas", installer.c_str(),
                                                                    parameters.c_str(), nullptr,
                                                                    SW_SHOWNORMAL)) > 32)
                            return true;
                    }
                }
                Set(State::Ready, "Installer could not start - retry update");
                return false;
            }
#else
            const std::string url = LocalFileUrl(shared.payload);
            if (!url.empty() && SDL_OpenURL(url.c_str()))
                return false;
#endif
            SDL_OpenURL(shared.downloadUrl.c_str());
            return false;
        }
        State_().restart = true;
        return true;
#endif
        return false;
    }

    void OnExit() {
#if !defined(__EMSCRIPTEN__)
        const Package package = CurrentPackage();
        const Status status = Current();
        if ((package != Package::Archive && package != Package::AppImage) || status.state != State::Ready ||
            (status.manual && !State_().restart))
            return;
        if (State_().targetRun == kPrevious) {
            RecoverPrevious();
            return;
        }
        if (package == Package::AppImage && !VerifyPackage(State_().payload, State_().digest))
            return;
        if (Install(State_().payload, State_().targetRun) && State_().restart)
            Relaunch();
#endif
    }
}

#if defined(__EMSCRIPTEN__)
extern "C" EMSCRIPTEN_KEEPALIVE void perlin_web_version(const char* commit) {
    using namespace perlin::update;
    const std::string latest = commit ? commit : "";
    if (!IsReleaseCommit(latest))
        Set(State::Failed, "Could not check the hosted version");
    else if (latest == kCommit)
        Set(State::UpToDate, "Up to date");
    else
        Set(State::Available, "A newer version is live - click to reload");
}
#endif
