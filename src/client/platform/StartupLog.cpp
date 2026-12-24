#include "client/platform/Startup.hpp"
#include "client/systems/diagnostics/report/CrashMarker.hpp"
#include "util/FileIo.hpp"
#include "util/GraphicsDebugger.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <SDL3/SDL_log.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <random>
#include <string_view>
#include <thread>

#if defined(__ANDROID__)
#include <android/log.h>
#endif
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <poll.h>
#include <unistd.h>
#endif

namespace perlin::platform {
    void BootMark(const char* what) {
        const std::string dir = perlin::paths::DataDir();
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (FILE* f = std::fopen((dir + "/boot.log").c_str(), "ab")) {
            const std::time_t now = std::time(nullptr);
            char stamp[64];
            std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
            std::fprintf(f, "%s %s%s\n", stamp, what,
                         perlin::gfxdebug::Attached() ? " (graphics debugger attached)" : "");
            std::fclose(f);
        }
    }

    namespace {
#if !defined(PERLIN_UWP) && !defined(__NetBSD__) && !defined(__OpenBSD__)
        struct BootMarker {
            BootMarker();
        };

        BootMarker::BootMarker() {
            BootMark("process started");
        }

        BootMarker bootMarker;
#endif

#if defined(__ANDROID__)
        // Everything the game prints also goes to logcat (stdout is /dev/null in an Android app), one entry per
        // line so `adb logcat -s Perlin` reads like perlin.log. Crashes and warnings get their logcat priority.
        class LogcatTee {
        public:
            void Feed(const char* data, size_t size);

        private:
            static constexpr size_t kMaxPendingBytes = 3800;
            static int Priority(std::string_view line);
            static void Emit(std::string_view line);
            std::string pending;
        };

        void LogcatTee::Feed(const char* data, size_t size) {
            pending.append(data, size);
            size_t start = 0;
            for (size_t newline = pending.find('\n'); newline != std::string::npos;
                 newline = pending.find('\n', start)) {
                Emit(std::string_view(pending).substr(start, newline - start));
                start = newline + 1;
            }
            pending.erase(0, start);
            // A runaway line without a newline is flushed in logcat-sized pieces.
            while (pending.size() > kMaxPendingBytes) {
                Emit(std::string_view(pending).substr(0, kMaxPendingBytes));
                pending.erase(0, kMaxPendingBytes);
            }
        }

        int LogcatTee::Priority(std::string_view line) {
            if (line.starts_with("[crash]"))
                return ANDROID_LOG_FATAL;
            if (line.find("error") != std::string_view::npos || line.find("failed") != std::string_view::npos)
                return ANDROID_LOG_ERROR;
            if (line.find("warning") != std::string_view::npos ||
                line.find("could not") != std::string_view::npos)
                return ANDROID_LOG_WARN;
            return ANDROID_LOG_INFO;
        }

        void LogcatTee::Emit(std::string_view line) {
            if (!line.empty() && line.back() == '\r')
                line.remove_suffix(1);
            if (line.empty())
                return;
            const std::string text(line);
            __android_log_write(Priority(line), "Perlin", text.c_str());
        }
#endif

#ifndef __EMSCRIPTEN__
        // A line that repeats for hours must not fill the disk. Past this size only the few lines about speed
        // go on. A crash is written by its handler and always gets in.
        constexpr size_t kMostLogBytes = 16u << 20;

        void WriteLimitedLine(LogLevel level, std::string_view tag, std::string_view text) {
            static std::atomic<size_t> written{0};
            const size_t size = tag.size() + text.size() + 4;
            const size_t before = written.fetch_add(size, std::memory_order_relaxed);
            if (before < kMostLogBytes || tag == "perf")
                WriteLogLine(level, tag, text);
            if (before < kMostLogBytes && before + size >= kMostLogBytes)
                WriteLogLine(LogLevel::Warn, "log", "the log is full, only the lines about speed follow");
        }

        // Preserve the crash log across the next launch.
        void KeepPreviousLog(const std::string& path) {
            std::error_code ec;
            if (!std::filesystem::exists(path, ec))
                return;
            const std::filesystem::path current(path);
            const std::filesystem::path previous =
                current.parent_path() / (current.stem().string() + ".prev" + current.extension().string());
            std::filesystem::remove(previous, ec);
            std::filesystem::rename(current, previous, ec);
        }

        std::string NewRunId() {
            std::random_device random;
            char id[17];
            std::snprintf(id, sizeof(id), "%08x%08x", random(), random());
            return id;
        }

        void StartLogCapture(const std::string& path, LogOutput& output) {
            KeepPreviousLog(path);
            if (!file::Write(path, crash::LogOpening(output.run)))
                return;
            // The crash handler writes to the same file, so everybody has to append.
            FILE* log = std::fopen(path.c_str(), "ab");
            if (!log)
                return;
            std::fflush(stdout);
            std::fflush(stderr);
#ifdef _WIN32
            std::fclose(log);
            if (!std::freopen(path.c_str(), "ab", stdout) || !std::freopen(path.c_str(), "ab", stderr))
                return;
            setvbuf(stdout, nullptr, _IONBF, 0);
            setvbuf(stderr, nullptr, _IONBF, 0);
            std::ios::sync_with_stdio(true);
#else
            const int savedStdout = dup(STDOUT_FILENO);
            output.file = fileno(log);
            output.terminal = savedStdout;
            int fds[2];
            if (pipe(fds) != 0)
                return;
            output.pending = fds[0];
            static std::atomic_flag writing;
            output.writing = &writing;
            dup2(fds[1], STDOUT_FILENO);
            dup2(fds[1], STDERR_FILENO);
            close(fds[1]);
            setvbuf(stdout, nullptr, _IONBF, 0);
            setvbuf(stderr, nullptr, _IONBF, 0);
            std::thread([log, savedStdout, readFd = fds[0]] {
#if defined(__ANDROID__)
                LogcatTee logcat;
#endif
                char buffer[8192];
                // Libraries print past the limit for lines of the game.
                size_t room = 4 * kMostLogBytes;
                for (;;) {
                    writing.clear();
                    pollfd ready{.fd = readFd, .events = POLLIN, .revents = 0};
                    poll(&ready, 1, -1);
                    writing.test_and_set();
                    const ssize_t count = read(readFd, buffer, sizeof(buffer));
                    if (count <= 0)
                        break;
                    const size_t size = static_cast<size_t>(count);
                    if (size <= room) {
                        std::fwrite(buffer, 1, size, log);
                        std::fflush(log);
                        room -= size;
                    }
#if defined(__ANDROID__)
                    logcat.Feed(buffer, size);
#else
                    if (savedStdout >= 0)
                        (void)!write(savedStdout, buffer, size);
#endif
                }
            }).detach();
            std::atexit([] {
                std::fflush(stdout);
                // Give the detached reader time to drain the pipe before process exit.
                constexpr auto drainDelay = std::chrono::milliseconds(80);
                std::this_thread::sleep_for(drainDelay);
            });
#endif
        }
#endif

        const char* SdlLogArea(int category) {
            switch (category) {
            case SDL_LOG_CATEGORY_AUDIO:
                return "sdl-audio";
            case SDL_LOG_CATEGORY_VIDEO:
                return "sdl-video";
            case SDL_LOG_CATEGORY_RENDER:
                return "sdl-render";
            case SDL_LOG_CATEGORY_INPUT:
                return "sdl-input";
            case SDL_LOG_CATEGORY_SYSTEM:
                return "sdl-system";
            default:
                return "sdl";
            }
        }

        void SdlLogToPerlin(void*, int category, SDL_LogPriority priority, const char* message) {
            const char* area = SdlLogArea(category);
            const LogLevel level = priority >= SDL_LOG_PRIORITY_ERROR  ? LogLevel::Error
                                   : priority == SDL_LOG_PRIORITY_WARN ? LogLevel::Warn
                                                                       : LogLevel::Info;
            LogAt(level, area, "{}", message ? message : "");
        }
    }

    LogOutput StartLogging(const std::string& dataDir) {
        LogOutput output;
#ifndef __EMSCRIPTEN__
        logSink = WriteLimitedLine;
        output.run = NewRunId();
        StartLogCapture(dataDir + "/perlin.log", output);
#else
        (void)dataDir;
#endif
        SDL_SetLogOutputFunction(SdlLogToPerlin, nullptr);
        return output;
    }
}
