#include "client/systems/diagnostics/BenchmarkDriver.hpp"

namespace perlin::bench {
    namespace {
        constexpr int kSpectatorMode = 6;

        void AppendCommands(const std::string& list, std::vector<std::string>& commands) {
            for (size_t start = 0; start < list.size();) {
                const size_t end = list.find(';', start);
                const std::string command =
                    list.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (!command.empty())
                    commands.push_back(command);
                if (end == std::string::npos)
                    break;
                start = end + 1;
            }
        }
    }

    Driver::Action Driver::Step(const Observation& observation) {
        Action action;
        const double frameSeconds =
            lastFrame.time_since_epoch().count() == 0
                ? 0.0
                : std::chrono::duration<double>(observation.frameStart - lastFrame).count();
        lastFrame = observation.frameStart;
        if (run.Current() == Phase::Done)
            return action;
        if (!joinIssued) {
            joinIssued = true;
            if (environment.worldOnlyMode) {
                action.join = JoinRequest{run.Config().seed, *environment.worldOnlyMode};
                worldOnly = true;
                return action;
            }
            action.join = JoinRequest{run.Config().seed, kSpectatorMode};
            return action;
        }
        if (worldOnly) {
            if (observation.worldLive && observation.worldReady && observation.hasSession) {
                AppendCommands(environment.commands, action.commands);
                worldOnly = false;
                action.ended = true;
            }
            return action;
        }
        if (!run.HasSpawn()) {
            if (observation.worldLive && observation.worldReady) {
                run.Spawned(observation.x, observation.y, observation.z);
                action.status = "Benchmark: warming up";
            }
            return action;
        }
        if (!observation.liveExists) {
            action.log = "stopped: the world closed";
            action.status = "Benchmark stopped: the world closed.";
            action.ended = true;
            return action;
        }
        const Phase before = run.Current();
        action.pose =
            run.Frame(frameSeconds, observation.generatedFrames, observation.previousFrameSubmitted);
        if (!setupSent && action.pose) {
            setupSent = true;
            AppendCommands(run.Config().commands, action.commands);
        }
        if (before != run.Current() && run.Current() == Phase::Recording)
            action.status = "Benchmark: recording";
        if (run.Current() == Phase::Done)
            action.finished = true;
        return action;
    }
}
