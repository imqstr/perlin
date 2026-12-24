#include "plugin/api/Ops.hpp"

#include "network/session/Session.hpp"
#include "server/Config.hpp"
#include "server/TickRate.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/level/WorldSpawn.hpp"
#include "server/player/PlayerList.hpp"
#include "util/Strings.hpp"

namespace perlin::server::api {
    using abi::Op;

    void AddWorldOps(Ops& ops, ServerConfig& config, const PlayerList& players, Dimensions& dimensions,
                     GameRules& rules, WorldClock& clock, Weather& weather, WorldSpawn& spawn,
                     const TickRate& rate) {
        ops.Handle<Op::ServerInfo>([&](PluginCall&) -> Result<abi::ServerStatus> {
            return abi::ServerStatus{config.name, static_cast<uint32_t>(players.InGame().size()),
                                     config.maxPlayers, clock.tick,
                                     dimensions.World(kOverworld).BackendName()};
        });
        ops.Handle<Op::ServerTickMetricsGet>([&](PluginCall&) -> Result<abi::ServerTickMetrics> {
            abi::ServerTickMetrics info;
            const TickRate::Timings timings = rate.Measure();
            info.targetTicksPerSecond = rate.Target();
            info.frozen = rate.Frozen();
            info.samples = static_cast<uint32_t>(timings.samples);
            info.averageMs = timings.average;
            info.p50Ms = timings.p50;
            info.p95Ms = timings.p95;
            info.p99Ms = timings.p99;
            return info;
        });
        ops.Handle<Op::MotdSet>([&](PluginCall&, const abi::MotdSetRequest& r) -> Result<void> {
            if (r.motd.empty() || r.motd.size() > 256)
                return Fail(Status::BadArguments);
            config.motd = r.motd;
            config.name = r.motd;
            return {};
        });
        ops.Handle<Op::TimeGet>([&](PluginCall&) -> Result<abi::TimeGetResponse> {
            return abi::TimeGetResponse{clock.dayTime, clock.dayTime / WorldClock::kDay,
                                        static_cast<int32_t>(clock.TimeOfDay())};
        });
        ops.Handle<Op::TimeSet>([&](PluginCall&, const abi::TimeSetRequest& r) -> Result<void> {
            clock.SetDayTime(r.time, players);
            return {};
        });
        ops.Handle<Op::WeatherSet>([&](PluginCall&, const abi::WeatherSetRequest& r) -> Result<void> {
            const int k = static_cast<int>(r.weather);
            if (k < 0 || k > 2)
                return Fail(Status::BadArguments);
            weather.Set(static_cast<Weather::Kind>(k), r.ticks > 0 ? r.ticks : 6000);
            return {};
        });
        ops.Handle<Op::GameRuleGet>([&](PluginCall&, const abi::GameRuleGetRequest& r) -> Result<int32_t> {
            const auto* rule = rules.Find(str::Lower(r.name));
            if (!rule)
                return Fail(Status::NotFound);
            return rule->value;
        });
        ops.Handle<Op::GameRuleSet>([&](PluginCall&, const abi::GameRuleSetRequest& r) -> Result<void> {
            if (!rules.Set(str::Lower(r.name), r.value))
                return Fail(Status::NotFound);
            return {};
        });
        ops.Handle<Op::DifficultySet>([&](PluginCall&, const abi::DifficultySetRequest& r) -> Result<void> {
            const int d = static_cast<int>(r.difficulty);
            if (d < 0 || d > 3)
                return Fail(Status::BadArguments);
            config.difficulty = d;
            for (Session* s : players.InGame())
                s->SendDifficulty(d);
            return {};
        });
        ops.Handle<Op::WorldSpawnGet>([&](PluginCall&) -> Result<abi::BlockCoord> {
            return abi::BlockCoord{spawn.x, spawn.y, spawn.z};
        });
        ops.Handle<Op::WorldSpawnSet>([&](PluginCall&, const abi::BlockCoord& at) -> Result<void> {
            spawn.Set(at.x, at.y, at.z);
            return {};
        });
    }
}
