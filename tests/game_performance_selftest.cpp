#include "util/GamePerformance.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace perlin::performance;

TEST(GamePerformance, SessionFollowsTheFocus) {
    EXPECT_EQ(ParseMode(""), Mode::Auto) << "safe default for unset and unknown modes";
    EXPECT_EQ(ParseMode("auto"), Mode::Auto);
    EXPECT_EQ(ParseMode("typo"), Mode::Auto);
    EXPECT_EQ(ParseMode("off"), Mode::Off) << "explicit mode selection";
    EXPECT_EQ(ParseMode("0"), Mode::Off);
    EXPECT_EQ(ParseMode("high"), Mode::High);
    for (auto mode : {Mode::Auto, Mode::High, Mode::Off}) {
        FocusPolicy policy{mode, false};
        const bool enabled = mode != Mode::Off;
        EXPECT_FALSE(policy.Update(false)) << "initial background is a no-op";
        EXPECT_EQ(policy.Update(true), enabled) << "focus activates enabled policy";
        EXPECT_EQ(policy.active, enabled);
        EXPECT_FALSE(policy.Update(true)) << "repeated focus is a no-op";
        EXPECT_EQ(policy.Update(false), enabled) << "focus loss releases policy";
        EXPECT_FALSE(policy.active);
        EXPECT_FALSE(policy.Update(false)) << "repeated focus loss is a no-op";
        EXPECT_EQ(policy.Update(true), enabled) << "focus can be reacquired";
    }
#ifdef _WIN32
    const DWORD originalProcess = GetPriorityClass(GetCurrentProcess());
    const int originalInput = GetThreadPriority(GetCurrentThread());
#endif
    const bool enabled = RequestedMode() != Mode::Off;
    EXPECT_FALSE(ForegroundActive()) << "inactive before session";
    {
        Session session(false);
        EXPECT_FALSE(ForegroundActive()) << "hidden session leaves OS policy alone";
        SetForeground(true);
        EXPECT_EQ(ForegroundActive(), enabled) << "session activates on focus";
        std::atomic<int> stage{0};
        std::atomic<bool> renderOk{true};
        std::thread render([&] {
#ifdef _WIN32
            const int original = GetThreadPriority(GetCurrentThread());
#endif
            {
                CriticalThreadScope scope;
                if (ForegroundActive() != enabled)
                    renderOk = false;
                stage.store(1, std::memory_order_release);
                while (stage.load(std::memory_order_acquire) != 2)
                    std::this_thread::yield();
                SyncCriticalThread();
                if (ForegroundActive())
                    renderOk = false;
#ifdef _WIN32
                if (GetThreadPriority(GetCurrentThread()) != original)
                    renderOk = false;
#endif
            }
        });
        while (stage.load(std::memory_order_acquire) != 1)
            std::this_thread::yield();
        SetForeground(false);
        stage.store(2, std::memory_order_release);
        render.join();
        EXPECT_TRUE(renderOk) << "render thread sees focus loss and restores priority";
        EXPECT_FALSE(ForegroundActive()) << "session releases on focus loss";
#ifdef _WIN32
        EXPECT_EQ(GetPriorityClass(GetCurrentProcess()), originalProcess)
            << "original process class restored";
        EXPECT_EQ(GetThreadPriority(GetCurrentThread()), originalInput)
            << "original input thread priority restored";
#endif
        SetForeground(true);
        EXPECT_EQ(ForegroundActive(), enabled) << "session reactivates";
        const auto before = std::chrono::steady_clock::now();
        const auto deadline = before + std::chrono::milliseconds(2);
        if (TryWaitUntil(deadline))
            EXPECT_GE(std::chrono::steady_clock::now(), deadline - std::chrono::microseconds(100))
                << "OS timer reaches deadline";
        const double cpuBefore = CurrentThreadCpuMilliseconds();
        const auto finish = std::chrono::steady_clock::now() + std::chrono::milliseconds(10);
        while (std::chrono::steady_clock::now() < finish) {}
        const double cpuAfter = CurrentThreadCpuMilliseconds();
        EXPECT_GE(cpuAfter, cpuBefore) << "thread CPU time is monotonic";
    }
    EXPECT_FALSE(ForegroundActive()) << "session destructor releases foreground boost";
#ifdef _WIN32
    EXPECT_EQ(GetPriorityClass(GetCurrentProcess()), originalProcess) << "process class restored on exit";
    EXPECT_EQ(GetThreadPriority(GetCurrentThread()), originalInput) << "input priority restored on exit";
#endif
}
