#include "client/platform/crash/CrashHandler.hpp"
#include "client/platform/crash/Frames.hpp"

#if defined(PERLIN_CRASH_SIGNALS)
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <string_view>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace perlin::platform {
    namespace {
        constexpr std::array kSignals{SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGTRAP};
        constexpr size_t kTraceFrames = 64;
        constexpr unsigned kHandlerSeconds = 10;
        constexpr uintptr_t kFarthestSymbol = 0x10000;

        std::array<char, 64> runId;
        std::array<char, 1024> markerPath, earlyCrashPath;
        LogOutput logOutput;
        time_t startSeconds = 0;
        volatile std::sig_atomic_t armed = 0;

        std::array<struct sigaction, NSIG> previousActions;
        std::atomic_flag handling = ATOMIC_FLAG_INIT;
        pthread_t crashedThread;
        std::array<uintptr_t, kTraceFrames> addresses;
        std::array<crash::Frame, kTraceFrames> frames;
        crash::FixedText text, marker;

        std::string_view SignalName(int signal) {
            switch (signal) {
            case SIGSEGV:
                return "SIGSEGV";
            case SIGABRT:
                return "SIGABRT";
            case SIGBUS:
                return "SIGBUS";
            case SIGFPE:
                return "SIGFPE";
            case SIGILL:
                return "SIGILL";
            case SIGTRAP:
                return "SIGTRAP";
            default:
                return "signal";
            }
        }

        time_t MonotonicSeconds() {
            timespec now{};
            clock_gettime(CLOCK_MONOTONIC, &now);
            return now.tv_sec;
        }

        bool WriteAll(int file, std::string_view bytes) {
            while (file >= 0 && !bytes.empty()) {
                const ssize_t written = write(file, bytes.data(), bytes.size());
                if (written < 0 && errno == EINTR)
                    continue;
                if (written <= 0)
                    return false;
                bytes.remove_prefix(static_cast<size_t>(written));
            }
            return bytes.empty();
        }

        void PrintText() {
            WriteAll(logOutput.file, text.View());
            WriteAll(logOutput.terminal, text.View());
            text.Clear();
        }

        // The thread that writes the log still runs. The last lines are the ones that matter.
        void LetLogCatchUp() {
            constexpr timespec nap{.tv_sec = 0, .tv_nsec = 2'000'000};
            for (int i = 0; i < 100; ++i) {
                pollfd pending{.fd = logOutput.pending, .events = POLLIN, .revents = 0};
                if (poll(&pending, 1, 0) <= 0 && !(logOutput.writing && logOutput.writing->test()))
                    break;
                nanosleep(&nap, nullptr);
            }
        }

        void LeaveMarker(std::string_view reason, size_t count) {
            const int file = open(markerPath.data(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
            if (file < 0)
                return;
            crash::PutMarker(marker, runId.data(), reason, {frames.data(), count});
            WriteAll(file, marker.View());
            marker.Clear();
            close(file);
        }

#if defined(__GLIBC__)
        void CountEarlyCrash() {
            constexpr time_t earlySeconds = 120;
            if (MonotonicSeconds() - startSeconds >= earlySeconds)
                return;
            const int file = open(earlyCrashPath.data(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
            WriteAll(file, "x");
            if (file >= 0)
                close(file);
        }
#endif

        void PrintNames(size_t count) {
            for (size_t i = 0; i < count; ++i) {
                // A return address belongs to the call before it.
                const uintptr_t inside = i == 0 ? addresses[i] : addresses[i] - 1;
                const Symbol symbol = FindSymbol(inside);
                if (!symbol.name || symbol.offset >= kFarthestSymbol)
                    continue;
                crash::PutName(text, i, symbol.name, symbol.offset);
                PrintText();
            }
        }

        void ReportCrash(int signal, const siginfo_t& info, const void* context) {
            static crash::FixedText details;
            const std::string_view reason = SignalName(signal);
            const size_t count = Unwind(context, addresses.data(), addresses.size());
            Locate(addresses.data(), count, frames.data());

            std::array<char, 32> thread{};
            const size_t threadName = ThreadName(thread.data(), thread.size());
            details.Put(" (code ").Number(info.si_code).Put(", address ");
            details.Hex(reinterpret_cast<uintptr_t>(info.si_addr)).Put(", thread \"");
            details.Put({thread.data(), threadName}).Put("\")");
            crash::PutTrace(text, runId.data(), reason, details.View(), {frames.data(), count});
            WriteAll(logOutput.file, text.View());
            if (armed && !BeingDebugged())
                LeaveMarker(reason, count);
            WriteAll(logOutput.terminal, text.View());
            text.Clear();
#if defined(__GLIBC__)
            CountEarlyCrash();
#endif
            PrintNames(count);
#if defined(__ANDROID__)
            __android_log_print(ANDROID_LOG_FATAL, "Perlin", "native crash (%s), the stack is in perlin.log",
                                reason.data());
#endif
        }

        void ReportForeignSignal(int signal, const siginfo_t& info) {
            text.Put("\n[perlin] ended by ").Put(SignalName(signal)).Put(" from outside (process ");
            text.Number(info.si_pid).Put(")\n");
            PrintText();
        }

        void HandleSignal(int signal, siginfo_t* info, void* context) {
            bool repeats = false;
            if (handling.test_and_set()) {
                // Another thread writes the trace, and the process ends when it is done.
                while (!pthread_equal(crashedThread, pthread_self()))
                    pause();
            } else {
                crashedThread = pthread_self();
                alarm(kHandlerSeconds);
                LetLogCatchUp();
                if (RaisedByThisProcess(signal, *info, context)) {
                    ReportCrash(signal, *info, context);
                    repeats = signal != SIGABRT && signal != SIGTRAP && info->si_code > 0;
                } else {
                    ReportForeignSignal(signal, *info);
                }
                alarm(0);
            }
            sigaction(signal, &previousActions[static_cast<size_t>(signal)], nullptr);
            // A fault repeats by itself, with its own address for the crash report of the system.
            if (!repeats)
                raise(signal);
        }

        template <size_t N> void Store(std::array<char, N>& out, const std::string& value) {
            std::snprintf(out.data(), out.size(), "%s", value.c_str());
        }

        void HandleSignals() {
            struct sigaction action{};
            action.sa_sigaction = HandleSignal;
            action.sa_flags = SA_SIGINFO | SA_ONSTACK;
            sigemptyset(&action.sa_mask);
            for (const int signal : kSignals)
                sigaction(signal, &action, &previousActions[static_cast<size_t>(signal)]);
        }
    }

    void InstallCrashHandler(const std::string& dataDir, const LogOutput& log) {
        Store(runId, log.run);
        Store(markerPath, dataDir + "/" + crash::kMarkerFile);
        Store(earlyCrashPath, dataDir + "/gpu-early-crash");
        logOutput = log;
        startSeconds = MonotonicSeconds();
        PrepareFrames();
        HandleSignals();
    }

    void ArmCrashMarker() {
        armed = 1;
    }

    void DisarmCrashMarker() {
        armed = 0;
    }

#if defined(__ANDROID__)
    void ForgetSurvivedCrash() {
        static bool seen = false;
        if (!handling.test())
            return;
        if (!std::exchange(seen, true))
            return;
        seen = false;
        unlink(markerPath.data());
        std::printf("[perlin] the game went on after the last [crash]\n");
        HandleSignals();
        handling.clear();
    }
#endif
}
#endif
