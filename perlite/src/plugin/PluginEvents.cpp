#include "plugin/PluginEvents.hpp"

#include "util/Json.hpp"
#include "network/session/Session.hpp"
#include "plugin/ApiTypes.hpp"
#include "plugin/PluginHost.hpp"
#include "server/level/ActorWorlds.hpp"
#include "world/actor/component/Definition.hpp"
#include "world/actor/component/Dying.hpp"
#include "world/actor/component/Health.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cstdio>

namespace perlin::server {
    namespace {
        std::string ValueText(json::View v) {
            return v.isNumber() ? api::NumberText(v.number()) : v.text();
        }
    }

    PluginEvents::PluginEvents(PluginHost& host, const PlayerList& players, Dimensions& dimensions,
                               ActorWorlds& actors)
        : host(host), players(players), dimensions(dimensions), actors(actors) {}

    bool PluginEvents::Listens(abi::Event event) const {
        return host.AnyoneListens(event);
    }

    void PluginEvents::Joined(const Session& who) {
        host.Dispatch<abi::Event::PlayerJoin>({who.Id(), who.Name()});
    }

    void PluginEvents::Left(const Session& who) {
        host.Dispatch<abi::Event::PlayerQuit>({who.Id(), who.Name()});
    }

    bool PluginEvents::Chat(const Session& from, std::string& message) {
        if (host.Dispatch<abi::Event::PlayerChat>({from.Id(), from.Name(), message}))
            return true;
        if (auto text = host.AmendedText("message"))
            message = std::move(*text);
        return false;
    }

    void PluginEvents::Tick(uint64_t tick) {
        if (Listens(abi::Event::Tick))
            host.Dispatch<abi::Event::Tick>({.dt = 0.05f, .tick = tick});
    }

    bool PluginEvents::BlockBreak(const Session& by, const BlockPos& at, const std::string& block) {
        return Listens(abi::Event::BlockBreak) &&
               host.Dispatch<abi::Event::BlockBreak>({by.Id(), at.x, at.y, at.z, block});
    }

    bool PluginEvents::BlockPlace(const Session& by, const BlockPos& at, const std::string& item) {
        return Listens(abi::Event::BlockPlace) &&
               host.Dispatch<abi::Event::BlockPlace>({by.Id(), at.x, at.y, at.z, item});
    }

    void PluginEvents::BlockChanged(const BlockChange& change) {
        if (!Listens(abi::Event::BlockChanged))
            return;
        const auto& registry = BlockRegistry::Instance();
        host.Dispatch<abi::Event::BlockChanged>({.x = change.at.x,
                                                 .y = change.at.y,
                                                 .z = change.at.z,
                                                 .from = registry.Name(change.before),
                                                 .to = registry.Name(change.after)});
    }

    void PluginEvents::ChunkGenerated(int dimension, ChunkPos pos) {
        if (Listens(abi::Event::ChunkGenerated))
            host.Dispatch<abi::Event::ChunkGenerated>({static_cast<abi::Dimension>(dimension), pos.x, pos.z});
    }

    void PluginEvents::ModChannel(const Session& from, const std::string& channel, const std::string& body) {
        if (Listens(abi::Event::ModChannel))
            host.Dispatch<abi::Event::ModChannel>(
                {from.Id(), channel, std::vector<uint8_t>(body.begin(), body.end())});
    }

    void PluginEvents::ContentActors(uint64_t tick) {
        if (tick % 4 || !Listens(abi::Event::ContentActors))
            return;
        std::vector<abi::EventContentActors> batches;
        for (int d = 0; d < kDimensionCount; ++d) {
            for (const auto& mob : actors.In(d).All()) {
                if (mob.all_of<actor::Dying>() || mob.get<actor::Health>().current <= 0 ||
                    std::string_view(mob.get<actor::Definition>().def->id).starts_with("minecraft:"))
                    continue;
                if (batches.empty() || batches.back().actors.size() == 128)
                    batches.push_back({tick, {}});
                batches.back().actors.push_back(api::EntityOf(mob, d));
            }
        }
        for (const auto& batch : batches)
            host.Dispatch<abi::Event::ContentActors>(batch);
    }

    bool PluginEvents::ItemUse(Session& who, const ItemStack& item, bool offhand, bool onBlock, int x, int y,
                               int z, int face) {
        if (item.Empty() || !Listens(abi::Event::ItemUse))
            return false;
        return host.Dispatch<abi::Event::ItemUse>({who.Id(),
                                                   api::ItemOf(item),
                                                   offhand,
                                                   onBlock,
                                                   {static_cast<abi::Dimension>(who.DimensionId()), x, y, z},
                                                   onBlock ? face : -1});
    }

    bool PluginEvents::PreLogin(Session& who, std::string& reason) {
        if (!Listens(abi::Event::PreLogin))
            return false;
        const bool cancelled = host.Dispatch<abi::Event::PreLogin>({who.Name(), who.Xuid(), who.Address()});
        if (cancelled)
            reason = host.AmendedText("reason").value_or("");
        return cancelled;
    }

    bool PluginEvents::PlayerDamage(Session& who, float& amount, DamageCause cause, Session* attacker,
                                    const std::string& source) {
        if (!Listens(abi::Event::PlayerDamage))
            return false;
        abi::EventServerDamage e;
        e.player = who.Id();
        e.amount = amount;
        e.cause = static_cast<abi::DamageCause>(static_cast<int>(cause));
        e.attacker = attacker ? attacker->Id() : 0;
        e.attackerType = attacker ? "minecraft:player" : source;
        if (host.Dispatch<abi::Event::PlayerDamage>(e))
            return true;
        if (const auto v = host.AmendedNumber("amount"))
            amount = static_cast<float>(*v);
        return false;
    }

    void PluginEvents::PlayerDeath(Session& who, DamageCause cause, const std::string& source) {
        if (!Listens(abi::Event::PlayerDeath))
            return;
        Session* killer = source.empty() ? nullptr : players.FindByName(source);
        host.Dispatch<abi::Event::PlayerDeath>({who.Id(),
                                                static_cast<abi::DamageCause>(static_cast<int>(cause)),
                                                killer ? killer->Id() : 0, source});
    }

    void PluginEvents::PlayerRespawn(Session& who) {
        if (Listens(abi::Event::PlayerRespawn))
            host.Dispatch<abi::Event::PlayerRespawn>({who.Id(), who.Name()});
    }

    bool PluginEvents::PlayerUse(Session& who, int x, int y, int z, int face) {
        if (!Listens(abi::Event::PlayerUseBlock))
            return false;
        abi::EventPlayerUse e;
        e.player = who.Id();
        e.x = x;
        e.y = y;
        e.z = z;
        e.face = static_cast<abi::Face>(std::clamp(face, 0, 5));
        e.block = BlockRegistry::Instance().Name(dimensions.BlockAt({who.DimensionId(), x, y, z}));
        e.item = api::ItemOf(who.Inventory().Held()).name;
        return host.Dispatch<abi::Event::PlayerUseBlock>(e);
    }

    bool PluginEvents::PlayerAttack(Session& who, uint64_t target, float& damage) {
        if (!Listens(abi::Event::PlayerAttack))
            return false;
        std::string type;
        if (players.Find(target))
            type = "minecraft:player";
        else if (const auto mob = actors.Find(target))
            type = api::EntityOf(mob).type;
        if (host.Dispatch<abi::Event::PlayerAttack>({who.Id(), target, type, damage}))
            return true;
        if (const auto v = host.AmendedNumber("damage"))
            damage = static_cast<float>(*v);
        return false;
    }

    bool PluginEvents::EntityDamage(uint64_t id, const char* type, float& amount, Session* attacker) {
        if (!Listens(abi::Event::EntityDamage))
            return false;
        abi::EventEntityDamage e;
        e.entity = id;
        e.type = type;
        e.amount = amount;
        e.cause = attacker ? abi::DamageCause::Player : abi::DamageCause::Generic;
        e.attacker = attacker ? attacker->Id() : 0;
        if (host.Dispatch<abi::Event::EntityDamage>(e))
            return true;
        if (const auto v = host.AmendedNumber("amount"))
            amount = static_cast<float>(*v);
        return false;
    }

    void PluginEvents::EntityDeath(uint64_t id, const char* type, double x, double y, double z,
                                   Session* killer) {
        if (Listens(abi::Event::EntityDeath))
            host.Dispatch<abi::Event::EntityDeath>({id, type, x, y, z, killer ? killer->Id() : 0});
    }

    bool PluginEvents::EntitySpawn(const std::string& type, uint64_t id, double x, double y, double z,
                                   bool natural) {
        if (!Listens(abi::Event::EntitySpawn))
            return false;
        return host.Dispatch<abi::Event::EntitySpawn>({id, type, x, y, z, natural});
    }

    bool PluginEvents::ItemConsume(Session& who, const std::string& item) {
        if (!Listens(abi::Event::ItemConsume))
            return false;
        return host.Dispatch<abi::Event::ItemConsume>({who.Id(), item, 1});
    }

    void PluginEvents::GameModeChange(Session& who, int from, int to) {
        if (Listens(abi::Event::GameModeChange))
            host.Dispatch<abi::Event::GameModeChange>(
                {who.Id(), static_cast<abi::GameMode>(from), static_cast<abi::GameMode>(to)});
    }

    void PluginEvents::FormShown(const Session& to, uint32_t form, abi::FormKind kind) {
        if (forms.size() > 4096)
            forms.clear();
        forms[{to.Id(), form}] = kind;
    }

    void PluginEvents::FormResponse(Session& who, uint32_t form, const std::string& data) {
        const auto shown = forms.extract({who.Id(), form});
        if (shown.empty())
            return;
        const abi::FormKind kind = shown.mapped();
        if (!Listens(abi::Event::FormResponse))
            return;
        abi::EventFormResponse e;
        e.player = who.Id();
        e.form = form;
        const auto answer = json::Document::Parse(data);
        const json::View v = json::Root(answer);
        e.closed = v.isNull();
        if (!e.closed) {
            if (kind == abi::FormKind::Message)
                e.button = v.isBool() ? (v.boolean() ? 0 : 1) : -1;
            else if (kind == abi::FormKind::Menu)
                e.button = v.isNumber() ? static_cast<int32_t>(v.number()) : -1;
            else if (v.isArray())
                for (json::View item : v.items())
                    e.values.push_back(ValueText(item));
        }
        host.Dispatch<abi::Event::FormResponse>(e);
    }

    void PluginEvents::PlayerMove(Session& who) {
        if (!Listens(abi::Event::PlayerMove))
            return;
        host.Dispatch<abi::Event::PlayerMove>({who.Id(), static_cast<abi::Dimension>(who.DimensionId()),
                                               who.X(), who.Y() - 1.62, who.Z(), who.Yaw(), who.Pitch(),
                                               who.OnGround()});
    }

    bool PluginEvents::Explosion(double x, double y, double z, float& power, uint64_t source) {
        if (!Listens(abi::Event::Explosion))
            return false;
        std::string type;
        if (const auto mob = actors.Find(source))
            type = api::EntityOf(mob).type;
        if (host.Dispatch<abi::Event::Explosion>({x, y, z, power, source, type}))
            return true;
        if (const auto v = host.AmendedNumber("power"))
            power = static_cast<float>(*v);
        return false;
    }

    bool PluginEvents::ItemDrop(Session& who, const ItemStack& stack) {
        if (!Listens(abi::Event::ItemDrop))
            return false;
        const abi::ServerItem item = api::ItemOf(stack);
        return host.Dispatch<abi::Event::ItemDrop>({who.Id(), item.name, item.count});
    }

    bool PluginEvents::ItemPickup(Session& who, const ItemStack& stack) {
        if (!Listens(abi::Event::ItemPickup))
            return false;
        const abi::ServerItem item = api::ItemOf(stack);
        return host.Dispatch<abi::Event::ItemPickup>({who.Id(), item.name, item.count});
    }

    bool PluginEvents::ContainerOpen(Session& who, int x, int y, int z, const std::string& block) {
        if (!Listens(abi::Event::ContainerOpen))
            return false;
        return host.Dispatch<abi::Event::ContainerOpen>({who.Id(), x, y, z, block});
    }

    void PluginEvents::DimensionChange(Session& who, int from, int to) {
        if (Listens(abi::Event::DimensionChange))
            host.Dispatch<abi::Event::DimensionChange>(
                {who.Id(), static_cast<abi::Dimension>(from), static_cast<abi::Dimension>(to)});
    }

    bool PluginEvents::ServerCommand(Session* from, std::string& line) {
        if (!Listens(abi::Event::ServerCommand))
            return false;
        if (host.Dispatch<abi::Event::ServerCommand>({from ? from->Id() : 0, line}))
            return true;
        if (const auto v = host.AmendedText("line"); v && !v->empty())
            line = *v;
        return false;
    }
}
