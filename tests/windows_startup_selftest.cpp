#include "client/platform/sdl/StartupWindowPolicy.hpp"
#include "client/systems/renderer/gpu/device/StartupFrameRecovery.hpp"

#include <chrono>
#include <cstdio>

namespace {
    void CheckStartupWindow(const auto& check) {
        using namespace perlin::display;
        auto plan = PlanStartupWindow(false, false, false, true, {true, false, true});
        check(plan.show && !plan.restore && !plan.center, "explicit initial show");
        plan = PlanStartupWindow(false, false, false, true, {false, false, true});
        check(plan.show && !plan.restore, "recover hidden native HWND");
        plan = PlanStartupWindow(false, false, false, true, {true, true, false});
        check(plan.show && plan.restore && plan.center, "restore and recenter launcher-minimized window");
        plan = PlanStartupWindow(false, false, false, true, {true, false, false});
        check(plan.show && plan.center && !plan.restore, "recenter entirely offscreen window");
        plan = PlanStartupWindow(true, false, false, true, {false, true, false});
        check(!plan.show && !plan.restore && !plan.center, "explicit hidden launch remains hidden");
        plan = PlanStartupWindow(false, true, false, true, {false, true, false});
        check(!plan.show && !plan.restore && !plan.center, "headless never shows window");
        plan = PlanStartupWindow(false, false, true, false, {true, true, false});
        check(!plan.show && !plan.restore && !plan.center, "do not restore a user-minimized window");
        plan = PlanStartupWindow(false, false, false, false, {false, false, true});
        check(plan.show, "retry a window not shown on initial call");
        plan = PlanStartupWindow(false, false, true, false, {false, false, true});
        check(plan.show && !plan.restore, "recover a window hidden by renderer startup");
        plan = PlanStartupWindow(false, false, true, false, {true, false, true});
        check(!plan.show && !plan.restore && !plan.center, "do not raise a healthy window again");
    }

    void CheckFrameRecovery(const auto& check) {
        using namespace perlin::gpu;
        using namespace std::chrono_literals;
        using Recovery = StartupFrameRecovery;
        using Action = Recovery::Action;
        const auto start = Recovery::Clock::time_point{};
        Recovery recovery;
        check(recovery.Observe(false, true, start) == Action::FirstMiss, "first missed frame recorded");
        check(recovery.Observe(false, true, start + 1999ms) == Action::None, "no immediate recreate");
        check(recovery.Observe(false, true, start + 2s) == Action::Recreate, "first bounded retry");
        check(recovery.Observe(false, true, start + 7999ms) == Action::None, "retry backoff");
        check(recovery.Observe(false, true, start + 8s) == Action::Recreate, "second bounded retry");
        check(recovery.Observe(false, true, start + 14s) == Action::Report, "report persistent failure");
        check(recovery.Observe(false, true, start + 60s) == Action::None, "no unbounded recreations");
        check(recovery.Observe(true, true, start + 61s) == Action::None && recovery.Complete(),
              "stop recovery after submission");
        check(recovery.Observe(false, true, start + 90s) == Action::None, "normal loop unaffected");
        Recovery minimized;
        check(minimized.Observe(false, false, start) == Action::None, "no work while hidden or minimized");
        check(minimized.Observe(false, true, start + 10s) == Action::FirstMiss, "start on actual drawable");
        check(minimized.Observe(false, false, start + 11s) == Action::None, "pause on minimize");
        check(minimized.Observe(false, true, start + 40s) == Action::FirstMiss,
              "new observation interval after restore");
        check(minimized.Observe(false, true, start + 41s) == Action::None,
              "hidden time does not consume timeout");
        Recovery healthy;
        check(healthy.Observe(true, true, start) == Action::None && healthy.Complete(),
              "healthy startup does not retry");

        Recovery interrupted;
        check(interrupted.Observe(false, true, start) == Action::FirstMiss, "startup without a frame");
        check(interrupted.Observe(false, true, start + 2s) == Action::Recreate, "retry before hide");
        check(interrupted.Observe(false, false, start + 5s) == Action::None, "hide during backoff");
        check(interrupted.Observe(false, true, start + 30s) == Action::None, "restore keeps retry count");
        check(interrupted.Observe(false, true, start + 35999ms) == Action::None, "restart full backoff");
        check(interrupted.Observe(false, true, start + 36s) == Action::Recreate, "last retry after restore");
        check(interrupted.Observe(false, true, start + 42s) == Action::Report, "one failure after restore");
        check(interrupted.Observe(false, true, start + 48s) == Action::None, "no duplicate report");
    }
}

int main() {
    int checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };
    CheckStartupWindow(check);
    CheckFrameRecovery(check);
    std::printf("windows_startup_selftest: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
