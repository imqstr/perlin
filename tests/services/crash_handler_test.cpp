#include "../support/TempDirectory.hpp"
#include "client/platform/LaunchArgs.hpp"
#include "client/platform/Startup.hpp"
#include "client/platform/crash/CrashHandler.hpp"
#include "client/platform/crash/FaultArm64.hpp"
#include "client/platform/crash/ProcMaps.hpp"
#include "client/services/reports/Reports.hpp"
#include "client/systems/diagnostics/report/CrashReport.hpp"
#include "util/EnvVar.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <process.h>
#else
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace {
    using namespace perlin;
    using namespace std::chrono_literals;
    using testing::HasSubstr;
    using testing::Not;
    namespace fs = std::filesystem;

    TEST(CrashRuns, OnlyAPlayedRunLeavesAMarker) {
        EXPECT_TRUE(IsPlayed({}));
        EXPECT_TRUE(IsPlayed({.server = "play.example.net"}));
        EXPECT_FALSE(IsPlayed({.hidden = true}));
        EXPECT_FALSE(IsPlayed({.headless = true}));
        EXPECT_FALSE(IsPlayed({.exportRequested = true}));
        EXPECT_FALSE(IsPlayed({.preview = true}));
        EXPECT_FALSE(IsPlayed({.controlPort = 19140}));
        EXPECT_FALSE(IsPlayed({.benchmarkSeconds = 60}));
    }

    TEST(CrashFrames, ReadTheMappingsOfLinux) {
        using platform::proc::ReadMapping;
        const auto library =
            ReadMapping("7f12a0000000-7f12a0002000 r-xp 00001000 fd:01 1234      /usr/lib/lib one.so");
        ASSERT_TRUE(library);
        EXPECT_EQ(library->start, 0x7f12a0000000u);
        EXPECT_EQ(library->end, 0x7f12a0002000u);
        EXPECT_EQ(library->offset, 0x1000u);
        EXPECT_EQ(library->path, "/usr/lib/lib one.so");
        const auto nameless = ReadMapping("7f12a0002000-7f12a0003000 rw-p 00000000 00:00 0 ");
        ASSERT_TRUE(nameless);
        EXPECT_EQ(nameless->path, "");
        EXPECT_FALSE(ReadMapping("not a mapping"));
        EXPECT_FALSE(ReadMapping("7f12a0002000-"));
    }

    TEST(CrashFrames, AModuleStartsAtItsFirstMapping) {
        platform::proc::ModuleStart module;
        module.Follow({0x1000, 0x2000, 0, "/bin/a"});
        module.Follow({0x2000, 0x3000, 0x1000, "/bin/a"});
        EXPECT_EQ(module.start, 0x1000u);
        module.Follow({0x3000, 0x4000, 0, ""});
        module.Follow({0x4000, 0x5000, 0x2000, "/bin/a"});
        EXPECT_EQ(module.start, 0x1000u);
        module.Follow({0x9000, 0xa000, 0, "/bin/b"});
        EXPECT_EQ(module.start, 0x9000u);
    }

    TEST(CrashFrames, KnowADebuggerOnLinux) {
        EXPECT_TRUE(platform::proc::HasTracer("Name:\tPerlin\nTracerPid:\t4711\nUid:\t0\n"));
        EXPECT_FALSE(platform::proc::HasTracer("Name:\tPerlin\nTracerPid:\t0\nUid:\t0\n"));
        EXPECT_FALSE(platform::proc::HasTracer(""));
    }

    TEST(CrashFrames, AFaultIsProvenByItsInstruction) {
        using platform::arm64::Touches;
        std::array<uint64_t, 32> registers{};
        registers[1] = 0x10;
        registers[2] = 0x8000'0000;
        registers[3] = 3;
        EXPECT_TRUE(Touches(0xf9400420, registers, 0x18));         // ldr x0, [x1, #8]
        EXPECT_FALSE(Touches(0xf9400440, registers, 0x18));        // ldr x0, [x2, #8]
        EXPECT_TRUE(Touches(0xf8637840, registers, 0x8000'0018));  // ldr x0, [x2, x3, lsl #3]
        EXPECT_FALSE(Touches(0xf8637840, registers, 0x8000'0003)); // the same at another address
        EXPECT_TRUE(Touches(0xa9400041, registers, 0x8000'0008));  // ldp x1, x0, [x2]
        EXPECT_FALSE(Touches(0x8b030040, registers, 0x8000'0003)); // add x0, x2, x3
        EXPECT_FALSE(Touches(0xd503201f, registers, 0));           // nop
        EXPECT_TRUE(platform::arm64::EndsProgram(0x3c));           // brk
        EXPECT_FALSE(platform::arm64::EndsProgram(0x15));          // a system call
        EXPECT_FALSE(platform::arm64::EndsProgram(0x24));          // a page fault can be repaired
    }

    void StartGame(const std::string& directory, bool armed) {
        if constexpr (platform::kDetectsCrashes) {
            platform::InstallCrashHandler(directory, platform::StartLogging(directory));
            if (armed)
                platform::ArmCrashMarker();
        }
        Log("report", "{}", report::SystemLine({.version = "1.2.3", .place = "menu"}));
    }

    // The next start of the game.
    crash::Decision StartAgain(const fs::path& data) {
        fs::rename(data / "perlin.log", data / "perlin.prev.log");
        return services::PickUpCrash(data, true, 1'800'000'000);
    }

#if defined(__GNUC__)
    [[gnu::noinline]]
#endif
    void ReadNothing() {
        volatile int* volatile nothing = nullptr;
        [[maybe_unused]] const int value = *nothing;
    }

    constexpr const char* kChildDirectory = "PERLIN_TEST_CRASH_DIRECTORY";
    constexpr const char* kChildEnd = "PERLIN_TEST_CRASH_END";

    // The tests below start this in a process of its own, which has its own load addresses.
    TEST(CrashedProgramChild, DISABLED_Run) {
        const char* directory = std::getenv(kChildDirectory);
        const char* end = std::getenv(kChildEnd);
        if (!directory || !end)
            GTEST_SKIP();
#ifdef _WIN32
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
        StartGame(directory, true);
        const std::string how = end;
        if (how == "fault")
            ReadNothing();
        if (how == "terminate")
            std::terminate();
        if (how == "abort")
            std::abort();
        if (how == "handled") {
            try {
                throw std::runtime_error("handled");
            } catch (const std::exception&) {}
        }
        std::_Exit(0);
    }

    crash::Decision RunProgram(const fs::path& data, const char* end) {
        env::Set(kChildDirectory, data.string());
        env::Set(kChildEnd, end);
        std::string program = paths::ExePath();
        std::vector<std::string> arguments{program, "--gtest_filter=CrashedProgramChild.DISABLED_Run",
                                           "--gtest_also_run_disabled_tests", "--gtest_catch_exceptions=0"};
        std::vector<char*> pointers;
        for (std::string& argument : arguments)
            pointers.push_back(argument.data());
        pointers.push_back(nullptr);
#ifdef _WIN32
        _spawnv(_P_WAIT, program.c_str(), pointers.data());
#else
        pid_t child = 0;
        int status = 0;
        EXPECT_EQ(posix_spawn(&child, program.c_str(), nullptr, nullptr, pointers.data(), environ), 0);
        EXPECT_EQ(waitpid(child, &status, 0), child);
#endif
        return StartAgain(data);
    }

    struct CrashedProgram : testing::Test {
        test::TempDirectory data;

        void SetUp() override {
            if (!platform::kDetectsCrashes)
                GTEST_SKIP() << "this system has no crash handler";
        }
    };

    TEST_F(CrashedProgram, IsNoticedAtTheNextStart) {
        for (const char* end : {"fault", "terminate", "abort"})
            EXPECT_TRUE(RunProgram(data.Path(), end).crashed) << end << "\n"
                                                              << file::Read(data.Path() / "perlin.prev.log");
    }

    TEST_F(CrashedProgram, IsNotTakenForOneThatEndsByItself) {
        for (const char* end : {"handled", "return"})
            EXPECT_FALSE(RunProgram(data.Path(), end).crashed) << end;
    }

    TEST_F(CrashedProgram, HasTheSameSignatureAtEveryLoadAddress) {
        const crash::Decision first = RunProgram(data.Path(), "fault");
        ASSERT_EQ(first.outgoing.size(), 1u);
        EXPECT_THAT(first.outgoing[0].signature, Not(HasSubstr("?+0x0")));
        // The history of the first run holds the same crash.
        const crash::Decision second = RunProgram(data.Path(), "fault");
        EXPECT_TRUE(second.crashed);
        EXPECT_EQ(second.outgoing.size(), 0u);
        fs::remove(data.Path() / "crash-reports.json");
        const crash::Decision third = RunProgram(data.Path(), "fault");
        ASSERT_EQ(third.outgoing.size(), 1u);
        EXPECT_EQ(third.outgoing[0].signature, first.outgoing[0].signature);
        EXPECT_NE(third.outgoing[0].report.previousLog, first.outgoing[0].report.previousLog);
    }

#if !defined(_WIN32)
    // Runs the start of the game in a child process and lets it end in some way.
    struct CrashedProcess : testing::Test {
        test::TempDirectory data;
        int status = 0;

        void SetUp() override {
            if (!platform::kDetectsCrashes)
                GTEST_SKIP() << "this system has no crash handler";
        }

        pid_t StartChild(const std::function<void()>& play, bool armed = true) const {
            const pid_t child = fork();
            if (child != 0)
                return child;
            StartGame(data.Path().string(), armed);
            play();
            std::_Exit(0);
        }

        void WaitFor(pid_t child) {
            ASSERT_GT(child, 0);
            ASSERT_EQ(waitpid(child, &status, 0), child);
        }

        void Play(const std::function<void()>& play, bool armed = true) {
            WaitFor(StartChild(play, armed));
        }

        // Only the child that this test has started gets the signal.
        void Interrupt(int signal, const std::function<void()>& play) {
            const fs::path ready = data.Path() / "ready";
            const pid_t child = StartChild([&] {
                file::Write(ready, "x");
                play();
            });
            ASSERT_GT(child, 0);
            for (int i = 0; i < 500 && !fs::exists(ready); ++i)
                std::this_thread::sleep_for(10ms);
            ASSERT_TRUE(fs::exists(ready));
            std::this_thread::sleep_for(50ms);
            ASSERT_EQ(kill(child, signal), 0);
            WaitFor(child);
        }

        bool HasMarker() const {
            return fs::exists(data.Path() / crash::kMarkerFile);
        }

        std::string LogText() const {
            return file::Read(data.Path() / "perlin.log");
        }

        crash::Decision NextStart() const {
            return StartAgain(data.Path());
        }

        void ExpectCrash(int signal, const std::string& title) {
            EXPECT_TRUE(WIFSIGNALED(status));
            EXPECT_EQ(WTERMSIG(status), signal);
            EXPECT_TRUE(HasMarker());
            const crash::Decision decision = NextStart();
            EXPECT_TRUE(decision.crashed) << file::Read(data.Path() / "perlin.prev.log");
            ASSERT_EQ(decision.outgoing.size(), 1u);
            EXPECT_THAT(decision.outgoing[0].report.text.title, HasSubstr(title));
            EXPECT_THAT(decision.outgoing[0].report.previousLog, HasSubstr("[crash] #0 "));
        }

        void ExpectNoCrash() {
            EXPECT_FALSE(HasMarker());
            EXPECT_FALSE(NextStart().crashed);
        }
    };

    [[gnu::noinline]] void WriteTo(uintptr_t address) {
        *reinterpret_cast<volatile int*>(address) = 1;
    }

    TEST_F(CrashedProcess, ReadingNothingIsACrash) {
        Play(ReadNothing);
        ExpectCrash(SIGSEGV, "SIGSEGV in ");
    }

    TEST_F(CrashedProcess, WritingToAFreedPlaceIsACrash) {
        Play([] {
            WriteTo(0x123456789000);
        });
        ExpectCrash(SIGSEGV, "SIGSEGV in ");
    }

    TEST_F(CrashedProcess, CallingNothingIsACrash) {
        Play([] {
            void (*volatile nothing)() = nullptr;
            nothing();
        });
        ExpectCrash(SIGSEGV, "SIGSEGV in ");
    }

    TEST_F(CrashedProcess, ATrapIsACrash) {
        Play([] {
            __builtin_trap();
        });
        EXPECT_TRUE(WIFSIGNALED(status));
        EXPECT_TRUE(WTERMSIG(status) == SIGILL || WTERMSIG(status) == SIGTRAP);
        EXPECT_TRUE(NextStart().crashed);
    }

    TEST_F(CrashedProcess, AbortIsACrash) {
        Play([] {
            std::abort();
        });
        ExpectCrash(SIGABRT, "SIGABRT in ");
    }

    TEST_F(CrashedProcess, AnExceptionThatNobodyCatchesIsACrash) {
        Play([] {
            std::thread([] {
                throw std::runtime_error("nobody catches this");
            }).join();
        });
        ExpectCrash(SIGABRT, "SIGABRT in ");
        EXPECT_THAT(file::Read(data.Path() / "perlin.prev.log"), HasSubstr("nobody catches this"));
    }

    TEST_F(CrashedProcess, ACrashInAnotherThreadCounts) {
        Play([] {
            std::thread(ReadNothing).join();
        });
        ExpectCrash(SIGSEGV, "SIGSEGV in ");
    }

    TEST_F(CrashedProcess, TheLogKeepsWhatWasPrintedLast) {
        for (int i = 0; i < 20; ++i) {
            Play([] {
                for (int line = 0; line < 200; ++line)
                    Log("test", "line {}", line);
                ReadNothing();
            });
            const std::string log = LogText();
            EXPECT_LT(log.find("[test] line 199\n"), log.find("[crash] SIGSEGV")) << i;
        }
    }

    TEST_F(CrashedProcess, AnExceptionThatIsHandledIsNoCrash) {
        Play([] {
            try {
                throw std::runtime_error("handled");
            } catch (const std::exception&) {}
        });
        EXPECT_TRUE(WIFEXITED(status));
        ExpectNoCrash();
    }

    TEST_F(CrashedProcess, ClosingTheGameIsNoCrash) {
        Play([] {});
        EXPECT_TRUE(WIFEXITED(status));
        ExpectNoCrash();
    }

    TEST_F(CrashedProcess, AnErrorCodeIsNoCrash) {
        Play([] {
            std::_Exit(3);
        });
        EXPECT_TRUE(WIFEXITED(status));
        ExpectNoCrash();
    }

    // Force quit, the task manager, the end of the memory, logging out, closing the terminal.
    TEST_F(CrashedProcess, BeingEndedIsNoCrash) {
        for (const int signal : {SIGKILL, SIGTERM, SIGHUP, SIGQUIT, SIGINT}) {
            Interrupt(signal, [] {
                std::this_thread::sleep_for(10s);
            });
            EXPECT_TRUE(WIFSIGNALED(status));
            EXPECT_EQ(WTERMSIG(status), signal);
            ExpectNoCrash();
            fs::remove(data.Path() / "ready");
        }
    }

    TEST_F(CrashedProcess, AFatalSignalFromOutsideIsNoCrash) {
        for (const int signal : {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) {
            Interrupt(signal, [] {
                std::this_thread::sleep_for(10s);
            });
            EXPECT_TRUE(WIFSIGNALED(status));
            EXPECT_EQ(WTERMSIG(status), signal);
            EXPECT_THAT(LogText(), HasSubstr("from outside"));
            ExpectNoCrash();
            fs::remove(data.Path() / "ready");
        }
    }

    // A busy process has a real page fault behind it when the signal arrives.
    TEST_F(CrashedProcess, ASignalFromOutsideIsNoCrashWhileTheGameWorks) {
        for (int i = 0; i < 20; ++i) {
            Interrupt(i % 2 ? SIGBUS : SIGSEGV, [] {
                const auto end = std::chrono::steady_clock::now() + 10s;
                while (std::chrono::steady_clock::now() < end)
                    std::vector<char>(1 << 20, 'x').swap(*std::make_unique<std::vector<char>>());
            });
            EXPECT_TRUE(WIFSIGNALED(status));
            ExpectNoCrash();
            fs::remove(data.Path() / "ready");
        }
    }

    TEST_F(CrashedProcess, ARunThatIsNotPlayedLeavesATraceButNoMarker) {
        Play(ReadNothing, false);
        EXPECT_TRUE(WIFSIGNALED(status));
        EXPECT_THAT(LogText(), HasSubstr("[crash] SIGSEGV in run "));
        ExpectNoCrash();
    }

    TEST_F(CrashedProcess, ABenchmarkInsideAPlayedRunLeavesNoMarker) {
        Play([] {
            if constexpr (platform::kDetectsCrashes)
                platform::DisarmCrashMarker();
            ReadNothing();
        });
        EXPECT_TRUE(WIFSIGNALED(status));
        ExpectNoCrash();
    }
#endif
}
