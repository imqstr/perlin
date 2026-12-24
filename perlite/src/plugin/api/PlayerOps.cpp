#include "plugin/api/Ops.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/access/AccessControl.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/Presence.hpp"

#include <algorithm>
#include <cmath>
#include <perlin/peer_api.hpp>

namespace perlin::server::api {
    using abi::Op;

    namespace {
        DamageCause CauseOf(abi::DamageCause c) {
            const int v = static_cast<int>(c);
            if (v < 0 || v > static_cast<int>(DamageCause::Kill))
                return DamageCause::Generic;
            return static_cast<DamageCause>(v);
        }

        std::string UuidText(const std::array<uint8_t, 16>& b) {
            static const char* hex = "0123456789abcdef";
            std::string out;
            for (size_t i = 0; i < b.size(); i++) {
                if (i == 4 || i == 6 || i == 8 || i == 10)
                    out.push_back('-');
                out.push_back(hex[b[i] >> 4]);
                out.push_back(hex[b[i] & 15]);
            }
            return out;
        }
    }

    void AddPlayerOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions, Presence& presence,
                      AccessControl& access) {
        ops.Handle<Op::OnlinePlayers>([&](PluginCall&) -> Result<abi::OnlinePlayerList> {
            abi::OnlinePlayerList list;
            for (Session* s : players.InGame())
                list.players.push_back({s->Id(), s->Name(), s->X(), s->Y() - 1.62, s->Z()});
            return list;
        });
        ops.Handle<Op::PlayerInfo>(
            [&](PluginCall&, const abi::PlayerInfoRequest& r) -> Result<abi::PlayerDetails> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                abi::PlayerDetails d;
                d.id = s->Id();
                d.name = s->Name();
                d.xuid = s->Xuid();
                d.uuid = UuidText(s->UuidBytes());
                d.dimension = static_cast<abi::Dimension>(s->DimensionId());
                d.x = s->X();
                d.y = s->Y() - 1.62;
                d.z = s->Z();
                d.yaw = s->Yaw();
                d.pitch = s->Pitch();
                d.gameMode = static_cast<abi::GameMode>(s->GameMode());
                d.health = s->Health();
                d.maxHealth = s->MaxHealth();
                d.absorption = s->Absorption();
                d.food = s->Food();
                d.saturation = s->Saturation();
                d.xpLevel = s->XpLevel();
                d.xpProgress = s->XpProgress();
                d.onGround = s->OnGround();
                d.sneaking = s->Sneaking();
                d.sprinting = s->Sprinting();
                d.dead = s->Dead();
                d.isOperator = s->Operator();
                for (const auto& [id, e] : s->Get<player::Effects>().active)
                    d.effects.push_back(
                        {static_cast<abi::EffectId>(id), e.amplifier, e.ticks, e.ambient, e.particles});
                return d;
            });
        ops.Handle<Op::PlayerByName>([&](PluginCall&, const abi::PlayerByNameRequest& r) -> Result<uint64_t> {
            Session* s = players.FindByName(r.name);
            if (!s || !s->InGame())
                return Fail(Status::NotFound);
            return s->Id();
        });
        ops.Handle<Op::Kick>([&](PluginCall&, const abi::PlayerText& m) -> Result<void> {
            Session* s = players.Find(m.player);
            if (!s)
                return Fail(Status::NotFound);
            s->Kick(m.text);
            return {};
        });
        ops.Handle<Op::Teleport>([&](PluginCall&, const abi::ServerTeleport& t) -> Result<void> {
            Session* s = players.InWorld(t.player);
            if (!s)
                return Fail(Status::NotFound);
            s->Teleport(t.x, t.y + 1.62, t.z);
            return {};
        });
        ops.Handle<Op::PlayerTransferDimension>(
            [&](PluginCall&, const abi::PlayerTransferDimensionRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                if (!dimensions.Valid(static_cast<int>(r.dimension)))
                    return Fail(Status::BadArguments);
                presence.Move(*s, static_cast<int>(r.dimension), r.x, r.y + 1.62, r.z);
                return {};
            });
        ops.Handle<Op::PlayerTransfer>([&](PluginCall&, const abi::PlayerTransferRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            if (r.host.empty() || r.port == 0)
                return Fail(Status::BadArguments);
            s->Transfer(r.host, r.port);
            return {};
        });
        ops.Handle<Op::PlayerSetVelocity>(
            [&](PluginCall&, const abi::PlayerSetVelocityRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                s->SetVelocity(r.x, r.y, r.z);
                return {};
            });
        ops.Handle<Op::PlayerSetSpawn>([&](PluginCall&, const abi::PlayerSetSpawnRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            s->SetSpawnPoint(r.x, r.y, r.z);
            return {};
        });
        ops.Handle<Op::PlayerSetGameMode>(
            [&](PluginCall&, const abi::PlayerSetGameModeRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                const int mode = static_cast<int>(r.mode);
                if (mode != 0 && mode != 1 && mode != 2 && mode != 6)
                    return Fail(Status::BadArguments);
                s->SetGameMode(mode);
                return {};
            });
        ops.Handle<Op::PlayerSetOperator>(
            [&](PluginCall&, const abi::PlayerSetOperatorRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                Log("perlite", "{}", access.SetOperator(s->Name(), r.isOperator));
                return {};
            });
        ops.Handle<Op::PlayerSetHealth>(
            [&](PluginCall&, const abi::PlayerSetHealthRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                if (!std::isfinite(r.health))
                    return Fail(Status::BadArguments);
                s->SetHealth(r.health);
                return {};
            });
        ops.Handle<Op::PlayerDamage>([&](PluginCall&, const abi::PlayerDamageRequest& r) -> Result<bool> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            if (!std::isfinite(r.amount) || r.amount <= 0)
                return Fail(Status::BadArguments);
            return s->Damage(r.amount, CauseOf(r.cause), s->X(), s->Z(), "plugin", nullptr,
                             r.knockback ? 0.4f : 0.0f);
        });
        ops.Handle<Op::PlayerKill>([&](PluginCall&, const abi::PlayerKillRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            s->Kill();
            return {};
        });
        ops.Handle<Op::PlayerSetFood>([&](PluginCall&, const abi::PlayerSetFoodRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            s->SetFood(r.food, r.saturation);
            return {};
        });
        ops.Handle<Op::PlayerAddExperience>(
            [&](PluginCall&, const abi::PlayerAddExperienceRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                if (r.points)
                    s->AddExperience(r.points);
                if (r.levels)
                    s->AddLevels(r.levels);
                return {};
            });
        ops.Handle<Op::PlayerEffectAdd>(
            [&](PluginCall&, const abi::PlayerEffectAddRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                const int id = static_cast<int>(r.effect);
                if (id <= 0 || id > 63 || r.ticks <= 0)
                    return Fail(Status::BadArguments);
                s->AddEffect(id, std::clamp(r.amplifier, 0, 255), r.ticks, r.particles);
                return {};
            });
        ops.Handle<Op::PlayerEffectRemove>(
            [&](PluginCall&, const abi::PlayerEffectRemoveRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                if (r.effect == 0)
                    s->ClearEffects();
                else if (!s->RemoveEffect(r.effect))
                    return Fail(Status::NotFound);
                return {};
            });
        ops.Handle<Op::ServerClientApiGet>(
            [&](PluginCall&, const abi::ServerClientApiGetRequest& r) -> Result<abi::RemoteApiInfo> {
                auto* player = players.Find(r.player);
                if (!player || !player->InGame())
                    return Fail(Status::NotFound);
                abi::RemoteApiInfo out;
                out.revision = player->contentClientRevision;
                out.negotiated = out.revision >= 8;
                out.features = ::perlin::peer_api::Features(out.revision);
                return out;
            });
    }
}
