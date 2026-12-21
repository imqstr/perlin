#include "client/platform/Startup.hpp"
#include "client/platform/sdl/AppPlatform_SDL.hpp"
#include "client/services/update/Updater.hpp"
#include "util/GamePerformance.hpp"
#include "util/TaskGroup.hpp"
#include "util/Log.hpp"

#include <cstdio>
#include <utility>

namespace perlin::platform {
    int RunApplication(LaunchArgs args, ApplicationFactory factory) {
#ifdef __EMSCRIPTEN__
        // Browser callbacks keep the platform alive after the entry point returns.
        auto* platform = new AppPlatform_SDL(std::move(args), std::move(factory));
        return platform->Initialize() ? 0 : 1;
#else
        const bool headless = args.headless;
        const bool interactive = !args.headless && !args.hidden;
        performance::Session performanceSession(!args.hidden);
        AppPlatform_SDL platform(std::move(args), std::move(factory));
        if (interactive && update::RecoverySuggested() &&
            platform.ConfirmDialog(
                "Perlin recovery",
                "Three launches did not finish starting. Restore the previous installation and restart?")) {
            ProcessTasks().Shutdown();
            return update::RecoverPrevious() ? 0 : 1;
        }
        std::printf("[boot] starting the window and renderer\n");
        BootMark("starting the window and renderer");
        if (!platform.Initialize()) {
            BootMark("startup failed");
            std::printf("[boot] startup failed\n");
            return 1;
        }
        BootMark("running");

        Log("boot", "entering the window event loop");
        platform.Run();
        Log("boot", "window event loop stopped (exit code {})", platform.exitCode.load());
        platform.Shutdown();
        Log("boot", "window and renderer shut down");
        perlin::ProcessTasks().Shutdown();
        update::StartupComplete();
        if (!headless)
            perlin::update::OnExit();
        return platform.exitCode.load();
#endif
    }
}
