#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "util/Log.hpp"
#include "util/Platform.hpp"

#include <algorithm>
#include <utility>

namespace perlin {
    void ClientApplication::applyRenderSettings() {
        const replay::RenderPlan& plan = args.renderPlan;
        if (plan.shader)
            options.savedShaderPack = std::exchange(options.shaderPack, *plan.shader);
        if (plan.renderDistance)
            options.savedSceneDistance = std::exchange(
                options.renderDistance, std::min(*plan.renderDistance, platform::RenderDistanceLimit(128)));
    }

    void ClientApplication::restoreRenderSettings() {
        if (args.renderPlan.renderDistance)
            options.renderDistance = std::exchange(options.savedSceneDistance, 0);
        if (options.savedShaderPack) {
            options.shaderPack = *std::exchange(options.savedShaderPack, std::nullopt);
            packManager.ApplyShaderPack();
        }
    }

    bool ClientApplication::stopBatch(int code, const std::string& message) {
        Log("batch", "{}", message);
        platform->exitCode = code;
        platform->isRunning = false;
        return false;
    }

    bool ClientApplication::pumpBatch() {
        constexpr auto shaderTimeout = std::chrono::minutes(10);
        using Phase = Batch::Phase;
        if (batch.phase == Phase::Start) {
            batch.start = Clock::now();
            batch.phase = Phase::Done;
            if (!args.replayPath.empty()) {
                std::string error;
                if (!replayStudio.OpenAutomationReplay(args.replayPath, error))
                    return stopBatch(1, error);
                replayStudio.PublishAutomation();
                if (args.exportRequested)
                    batch.phase = Phase::Shaders;
            }
        }
        const auto elapsed = Clock::now() - batch.start;
        if (args.headlessTimeout > 0 &&
            std::chrono::duration<double>(elapsed).count() >= args.headlessTimeout)
            return stopBatch(124, "Headless timeout expired");
        if (batch.phase == Phase::Shaders) {
            using packs::PackManager;
            const auto shaders = packManager.ShaderPackState();
            if (shaders == PackManager::ShaderState::Loading)
                return elapsed < shaderTimeout || stopBatch(1, "The shader pack did not finish loading");
            if (shaders == PackManager::ShaderState::Failed && args.renderPlan.shader)
                return stopBatch(1, "Cannot use the shader pack \"" + options.shaderPack + "\" " +
                                        renderer->JavaShaderPackError());
            batch.phase = Phase::Exports;
        }
        return batch.phase != Phase::Exports || pumpExports();
    }

    bool ClientApplication::pumpExports() {
        const replay::RenderPlan& plan = args.renderPlan;
        const size_t total = std::max<size_t>(1, plan.shots.size());
        const auto failed = [this](const std::string& error) {
            Log("batch", "Export {} failed: {}", batch.started, error);
            ++batch.failed;
        };
        if (batch.started > 0) {
            const auto state = replayStudio.AutomationState();
            switch (state.exportState) {
            case abi::ReplayExportState::Succeeded:
                Log("batch", "Export complete: {}", state.exportPath);
                break;
            case abi::ReplayExportState::Failed:
                failed(state.exportError);
                break;
            case abi::ReplayExportState::Cancelled:
                return stopBatch(1, "Export cancelled");
            default:
                return true;
            }
        }
        // A shot that fails does not cost the others.
        while (batch.started < total) {
            std::string error;
            const bool running = plan.shots.empty()
                                     ? replayStudio.StartAutomationExport(plan.output, false, error)
                                     : replayStudio.StartShot(plan.shots[batch.started], plan.output, error);
            ++batch.started;
            if (running) {
                replayStudio.PublishAutomation();
                return true;
            }
            failed(error);
        }
        const std::string summary =
            std::to_string(total - batch.failed) + " of " + std::to_string(total) + " exports complete";
        if (batch.failed > 0 || !args.keepRunning)
            return stopBatch(batch.failed > 0 ? 1 : 0, summary);
        Log("batch", "{}", summary);
        replayStudio.FinishShots();
        restoreRenderSettings();
        batch.phase = Batch::Phase::Done;
        return true;
    }
}
