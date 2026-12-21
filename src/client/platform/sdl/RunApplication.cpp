#include "client/platform/Startup.hpp"
#include "client/platform/sdl/AppPlatform_SDL.hpp"
#include "client/services/update/Updater.hpp"
#include "util/GamePerformance.hpp"
#include "util/TaskGroup.hpp"
#include "util/Log.hpp"

#include <SDL3/SDL_hints.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_OSX && !TARGET_OS_MACCATALYST
#include <Security/Security.h>
#endif
#endif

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
        if (!interactive) {
            // Keep the mixer running for captures without opening the user's speakers.
            if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE)) {
                Log("boot", "could not select silent audio for unattended launch");
                return 1;
            }
#if defined(__APPLE__) && TARGET_OS_OSX && !TARGET_OS_MACCATALYST
            // The login keychain ignores per-query authentication UI flags.
            // Require existing authorization for this process only.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            const OSStatus status = SecKeychainSetUserInteractionAllowed(false);
#pragma clang diagnostic pop
            if (status != errSecSuccess) {
                Log("boot", "could not disable keychain prompts for unattended launch ({})", status);
                return 1;
            }
#endif
        }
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
