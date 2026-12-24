#include "server/Server.hpp"
#include "plugin/ActorApiPolicy.hpp"
#include "plugin/WorldApiPolicy.hpp"
#include "world/crafting/Recipes.hpp"
#include "world/actor/combat/Blasts.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobRegistry.hpp"

#include "util/Json.hpp"
#include "util/Log.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/loot/Loot.hpp"
#include "util/Strings.hpp"
#include "util/JsonText.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <utility>

namespace perlin::server {
    namespace {
        using abi::Status;
        template <class T> using Result = abi::host::Result<T>;

        std::unexpected<Status> Fail(Status s) {
            return std::unexpected(s);
        }

        std::string FullName(const std::string& n) {
            return !n.contains(':') ? "minecraft:" + n : n;
        }

        std::string Num(double v) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.6g", v);
            return buf;
        }

        std::string Str(const std::string& s) {
            return "\"" + perlin::json::Escape(s) + "\"";
        }

        std::string StateText(const StateValue& v) {
            if (const bool* b = std::get_if<bool>(&v))
                return *b ? "true" : "false";
            if (const int32_t* i = std::get_if<int32_t>(&v))
                return std::to_string(*i);
            return std::get<std::string>(v);
        }

        StateValue ParseState(const std::string& s) {
            if (s == "true")
                return true;
            if (s == "false")
                return false;
            int32_t n = 0;
            const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
            if (ec == std::errc() && end == s.data() + s.size() && !s.empty())
                return n;
            return s;
        }

        Session::DamageCause CauseOf(abi::DamageCause c) {
            const int v = static_cast<int>(c);
            if (v < 0 || v > static_cast<int>(Session::DamageCause::Kill))
                return Session::DamageCause::Generic;
            return static_cast<Session::DamageCause>(v);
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

        abi::ServerItem ItemOf(const ItemStack& s) {
            abi::ServerItem out;
            if (s.Empty())
                return out;
            const CatalogItem* item = BlockCatalog::Instance().ItemById(s.networkId);
            out.name = item ? item->name : std::string();
            out.count = s.count;
            out.damage = s.damage;
            return out;
        }

        std::optional<ItemStack> StackOf(const abi::ServerItem& item) {
            if (item.name.empty() || item.count == 0)
                return ItemStack{};
            const CatalogItem* c = BlockCatalog::Instance().ItemByName(FullName(item.name));
            if (!c)
                return std::nullopt;
            ItemStack s;
            s.networkId = c->networkId;
            s.count = static_cast<uint16_t>(std::min<uint32_t>(item.count, 255));
            s.damage = static_cast<uint16_t>(std::min<uint32_t>(item.damage, 65535));
            return s;
        }

        abi::ServerEntity EntityOf(const entt::handle& actor, int dimension = kOverworld) {
            const auto& at = actor.get<actor::Position>();
            const auto& health = actor.get<actor::Health>();
            abi::ServerEntity e;
            e.id = actor.get<actor::ActorId>().value;
            e.type = actor.get<actor::Definition>().def->id;
            e.dimension = static_cast<abi::Dimension>(dimension);
            e.x = at.x;
            e.y = at.y;
            e.z = at.z;
            e.yaw = actor.get<actor::Rotation>().yaw;
            e.health = health.current;
            e.maxHealth = health.max;
            e.baby = actor.all_of<actor::Baby>();
            return e;
        }

        bool LiveMob(const entt::handle& actor) {
            return actor && actor.all_of<actor::Creature>() && !actor.all_of<actor::Dying>() &&
                   actor.get<actor::Health>().current > 0;
        }

        // A mob that plugins may lead and change; the dragon only follows its fight.
        bool Controllable(const entt::handle& actor) {
            return actor && actor.all_of<actor::Creature>() && !actor.any_of<actor::Dying, actor::Dragon>();
        }

        std::string FormJson(const abi::Form& f) {
            std::string j;
            if (f.kind == abi::FormKind::Message) {
                const std::string b1 = !f.buttons.empty() ? f.buttons[0].text : "gui.yes";
                const std::string b2 = f.buttons.size() > 1 ? f.buttons[1].text : "gui.no";
                return "{\"type\":\"modal\",\"title\":" + Str(f.title) + ",\"content\":" + Str(f.body) +
                       ",\"button1\":" + Str(b1) + ",\"button2\":" + Str(b2) + "}";
            }
            if (f.kind == abi::FormKind::Menu) {
                j = "{\"type\":\"form\",\"title\":" + Str(f.title) + ",\"content\":" + Str(f.body) +
                    ",\"buttons\":[";
                for (size_t i = 0; i < f.buttons.size(); i++) {
                    const abi::FormButton& b = f.buttons[i];
                    j += (i ? ",{" : "{") + std::string("\"text\":") + Str(b.text);
                    if (!b.image.empty()) {
                        const bool url = b.image.starts_with("http://") || b.image.starts_with("https://");
                        j += ",\"image\":{\"type\":" + Str(url ? "url" : "path") +
                             ",\"data\":" + Str(b.image) + "}";
                    }
                    j += "}";
                }
                return j + "]}";
            }
            j = "{\"type\":\"custom_form\",\"title\":" + Str(f.title) + ",\"content\":[";
            for (size_t i = 0; i < f.controls.size(); i++) {
                const abi::FormControl& c = f.controls[i];
                std::string e = "{\"text\":" + Str(c.text);
                const auto options = [&] {
                    std::string o = "[";
                    for (size_t k = 0; k < c.options.size(); k++)
                        o += (k ? "," : "") + Str(c.options[k]);
                    return o + "]";
                };
                switch (c.kind) {
                case abi::FormElement::Label:
                    e += ",\"type\":\"label\"";
                    break;
                case abi::FormElement::Header:
                    e += ",\"type\":\"header\"";
                    break;
                case abi::FormElement::Divider:
                    e += ",\"type\":\"divider\"";
                    break;
                case abi::FormElement::Toggle:
                    e += ",\"type\":\"toggle\",\"default\":" +
                         std::string(c.defaultText == "true" ? "true" : "false");
                    break;
                case abi::FormElement::Slider:
                    e += ",\"type\":\"slider\",\"min\":" + Num(c.min) + ",\"max\":" + Num(c.max) +
                         ",\"step\":" + Num(c.step) + ",\"default\":" + Num(c.defaultNumber);
                    break;
                case abi::FormElement::StepSlider:
                    e += ",\"type\":\"step_slider\",\"steps\":" + options() +
                         ",\"default\":" + std::to_string(static_cast<int>(c.defaultNumber));
                    break;
                case abi::FormElement::Dropdown:
                    e += ",\"type\":\"dropdown\",\"options\":" + options() +
                         ",\"default\":" + std::to_string(static_cast<int>(c.defaultNumber));
                    break;
                case abi::FormElement::Input:
                    e += ",\"type\":\"input\",\"placeholder\":" + Str(c.placeholder) +
                         ",\"default\":" + Str(c.defaultText);
                    break;
                }
                j += (i ? "," : "") + e + "}";
            }
            return j + "]}";
        }

        std::string ValueText(json::View v) {
            return v.isNumber() ? Num(v.number()) : v.text();
        }
    }

    void Server::RegisterCommand(const std::string& plugin, const std::string& name,
                                 const std::string& description) {
        CommandDef d;
        d.name = str::Lower(name);
        d.description = description;
        d.plugin = plugin;
        commands[d.name] = std::move(d);
    }

    void Server::UnregisterCommand(const std::string& plugin, const std::string& name) {
        const auto it = commands.find(str::Lower(name));
        if (it != commands.end() && it->second.plugin == plugin)
            commands.erase(it);
    }

    Result<void> Server::OpBroadcast(PluginCall&, const abi::TextMessage& m) {
        Broadcast(m.text);
        return {};
    }
    Result<void> Server::OpPlayerMessage(PluginCall&, const abi::PlayerText& m) {
        if (!Message(m.player, m.text))
            return Fail(Status::NotFound);
        return {};
    }
    Result<void> Server::OpKick(PluginCall&, const abi::PlayerText& m) {
        if (!Kick(m.player, m.text))
            return Fail(Status::NotFound);
        return {};
    }
    Result<abi::OnlinePlayerList> Server::OpOnlinePlayers(PluginCall&) {
        abi::OnlinePlayerList list;
        for (Session* s : InGamePlayers())
            list.players.push_back({s->Id(), s->Name(), s->X(), s->Y() - 1.62, s->Z()});
        return list;
    }
    Result<void> Server::OpTeleport(PluginCall&, const abi::ServerTeleport& t) {
        if (!Teleport(t.player, t.x, t.y, t.z))
            return Fail(Status::NotFound);
        return {};
    }
    Result<void> Server::OpSetBlock(PluginCall&, const abi::BlockWrite& b) {
        if (const Status s = SetBlock(b.x, b.y, b.z, b.block); s != Status::Ok)
            return Fail(s);
        return {};
    }
    Result<abi::TextMessage> Server::OpBlockName(PluginCall&, const abi::BlockCoord& at) {
        abi::TextMessage name;
        if (const Status s = GetBlock(at.x, at.y, at.z, name.text); s != Status::Ok)
            return Fail(s);
        return name;
    }
    Result<abi::ServerStatus> Server::OpServerInfo(PluginCall&) {
        return abi::ServerStatus{config.name, static_cast<uint32_t>(InGamePlayers().size()),
                                 config.maxPlayers, tick, chunks ? chunks->BackendName() : ""};
    }
    Result<abi::ServerTickMetrics> Server::OpServerTickMetricsGet(PluginCall&) {
        abi::ServerTickMetrics info;
        info.targetTicksPerSecond = tickRateTarget;
        info.frozen = frozen;
        std::vector<double> sorted(tickMillis.begin(), tickMillis.end());
        info.samples = static_cast<uint32_t>(sorted.size());
        if (!sorted.empty()) {
            std::ranges::sort(sorted);
            for (double v : sorted)
                info.averageMs += v;
            info.averageMs /= sorted.size();
            const auto pct = [&](double p) {
                return sorted[std::min(sorted.size() - 1, static_cast<size_t>(p * sorted.size()))];
            };
            info.p50Ms = pct(.50);
            info.p95Ms = pct(.95);
            info.p99Ms = pct(.99);
        }
        return info;
    }
    Result<abi::GiveItemResult> Server::OpGiveItem(PluginCall&, const abi::GiveItemRequest& r) {
        if (r.count == 0 || r.count > 4096)
            return Fail(Status::BadArguments);
        const auto left = GiveItem(r.player, r.item, static_cast<int>(r.count));
        if (!left)
            return Fail(left.error());
        return abi::GiveItemResult{static_cast<uint32_t>(*left)};
    }

#define PERLIN_PLAYER(id)                                                                                    \
    Session* s = FindSession(id);                                                                            \
    if (!s || !s->InGame())                                                                                  \
        return Fail(Status::NotFound);

    Result<abi::PlayerDetails> Server::OpPlayerInfo(PluginCall&, const abi::PlayerInfoRequest& r) {
        PERLIN_PLAYER(r.player)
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
        for (const Session::EffectState& e : s->Effects())
            d.effects.push_back(
                {static_cast<abi::EffectId>(e.id), e.amplifier, e.ticks, e.ambient, e.particles});
        return d;
    }
    Result<void> Server::OpPlayerSetGameMode(PluginCall&, const abi::PlayerSetGameModeRequest& r) {
        PERLIN_PLAYER(r.player)
        const int mode = static_cast<int>(r.mode);
        if (mode != 0 && mode != 1 && mode != 2 && mode != 6)
            return Fail(Status::BadArguments);
        s->SetGameMode(mode);
        return {};
    }
    Result<void> Server::OpPlayerSetHealth(PluginCall&, const abi::PlayerSetHealthRequest& r) {
        PERLIN_PLAYER(r.player)
        if (!std::isfinite(r.health))
            return Fail(Status::BadArguments);
        s->SetHealth(r.health);
        return {};
    }
    Result<bool> Server::OpPlayerDamage(PluginCall&, const abi::PlayerDamageRequest& r) {
        PERLIN_PLAYER(r.player)
        if (!std::isfinite(r.amount) || r.amount <= 0)
            return Fail(Status::BadArguments);
        return s->Damage(r.amount, CauseOf(r.cause), s->X(), s->Z(), "plugin", nullptr,
                         r.knockback ? 0.4f : 0.0f);
    }
    Result<void> Server::OpPlayerKill(PluginCall&, const abi::PlayerKillRequest& r) {
        PERLIN_PLAYER(r.player)
        s->Kill();
        return {};
    }
    Result<void> Server::OpPlayerSetFood(PluginCall&, const abi::PlayerSetFoodRequest& r) {
        PERLIN_PLAYER(r.player)
        s->SetFood(r.food, r.saturation);
        return {};
    }
    Result<void> Server::OpPlayerAddExperience(PluginCall&, const abi::PlayerAddExperienceRequest& r) {
        PERLIN_PLAYER(r.player)
        if (r.points)
            s->AddExperience(r.points);
        if (r.levels)
            s->AddLevels(r.levels);
        return {};
    }
    Result<void> Server::OpPlayerEffectAdd(PluginCall&, const abi::PlayerEffectAddRequest& r) {
        PERLIN_PLAYER(r.player)
        const int id = static_cast<int>(r.effect);
        if (id <= 0 || id > 63 || r.ticks <= 0)
            return Fail(Status::BadArguments);
        s->AddEffect(id, std::clamp(r.amplifier, 0, 255), r.ticks, r.particles);
        return {};
    }
    Result<void> Server::OpPlayerEffectRemove(PluginCall&, const abi::PlayerEffectRemoveRequest& r) {
        PERLIN_PLAYER(r.player)
        if (r.effect == 0)
            s->ClearEffects();
        else if (!s->RemoveEffect(r.effect))
            return Fail(Status::NotFound);
        return {};
    }
    Result<abi::ServerInventory> Server::OpPlayerInventory(PluginCall&,
                                                           const abi::PlayerInventoryRequest& r) {
        PERLIN_PLAYER(r.player)
        abi::ServerInventory out;
        const PlayerInventory& inv = s->Inventory();
        for (const ItemStack& i : inv.main)
            out.main.push_back(ItemOf(i));
        for (const ItemStack& i : inv.armor)
            out.armor.push_back(ItemOf(i));
        out.offhand = ItemOf(inv.offhand);
        out.selected = inv.selected;
        return out;
    }
    void Server::DispatchContentActors(uint64_t currentTick) {
        if (currentTick % 4 || !plugins->AnyoneListens(abi::Event::ContentActors))
            return;
        std::vector<abi::EventContentActors> batches;
        for (int d = 0; d < kDimensionCount; ++d) {
            for (const auto& actor : MobsIn(d).All()) {
                if (actor.all_of<actor::Dying>() || actor.get<actor::Health>().current <= 0 ||
                    std::string_view(actor.get<actor::Definition>().def->id).starts_with("minecraft:"))
                    continue;
                if (batches.empty() || batches.back().actors.size() == 128)
                    batches.push_back({currentTick, {}});
                batches.back().actors.push_back(EntityOf(actor, d));
            }
        }
        for (const auto& batch : batches)
            plugins->Dispatch<abi::Event::ContentActors>(batch);
    }

    bool Server::HookItemUse(Session& who, const ItemStack& item, bool offhand, bool onBlock, int x, int y,
                             int z, int face) {
        if (item.Empty() || !plugins->AnyoneListens(abi::Event::ItemUse))
            return false;
        return plugins->Dispatch<abi::Event::ItemUse>(
            {who.Id(),
             ItemOf(item),
             offhand,
             onBlock,
             {static_cast<abi::Dimension>(who.DimensionId()), x, y, z},
             onBlock ? face : -1});
    }

    Result<abi::MachineState> Server::OpMachineRead(PluginCall& c, const abi::MachinePosition& r) {
        auto* machine = OwnedMachine(c, r);
        if (!machine)
            return Fail(Status::NotFound);
        abi::MachineState state;
        state.block = BlockRegistry::Instance().Name(BlockAt(machine->dimension, r.x, r.y, r.z));
        state.data = machine->modData;
        for (const auto& slot : machine->slots)
            state.slots.push_back(ItemOf(slot));
        return state;
    }

    Result<void> Server::OpMachineWrite(PluginCall& c, const abi::MachineWriteRequest& r) {
        if (r.data.size() > 4096 || r.slot < -1)
            return Fail(Status::BadArguments);
        auto* machine = OwnedMachine(c, r.position);
        if (!machine)
            return Fail(Status::NotFound);
        if (r.slot >= 0) {
            if (static_cast<size_t>(r.slot) >= machine->slots.size() || r.item.damage > 65535 ||
                (r.item.count != 0 && r.item.name.empty()))
                return Fail(Status::BadArguments);
            auto stack = StackOf(r.item);
            if (!stack || r.item.count > static_cast<uint32_t>(MaxStack(stack->networkId)))
                return Fail(Status::BadArguments);
            machine->slots[r.slot] = std::move(*stack);
        }
        machine->modData = r.data;
        if (r.slot >= 0)
            PushContainer(*machine, true);
        return {};
    }

    Result<void> Server::OpPlayerSetSlot(PluginCall&, const abi::PlayerSetSlotRequest& r) {
        PERLIN_PLAYER(r.player)
        const auto stack = StackOf(r.item);
        if (!stack)
            return Fail(Status::BadArguments);
        PlayerInventory& inv = s->Inventory();
        ItemStack* slot = nullptr;
        if (r.container == 0 && r.slot >= 0 && r.slot < PlayerInventory::kMainSlots)
            slot = &inv.main[static_cast<size_t>(r.slot)];
        else if (r.container == 1 && r.slot >= 0 && r.slot < 4)
            slot = &inv.armor[static_cast<size_t>(r.slot)];
        else if (r.container == 2)
            slot = &inv.offhand;
        if (!slot)
            return Fail(Status::BadArguments);
        *slot = *stack;
        if (!slot->Empty())
            slot->stackId = inv.NewStackId();
        s->SendInventory();
        if (r.container != 0)
            BroadcastArmor(*s);
        return {};
    }
    Result<void> Server::OpPlayerClearInventory(PluginCall&, const abi::PlayerClearInventoryRequest& r) {
        PERLIN_PLAYER(r.player)
        PlayerInventory& inv = s->Inventory();
        inv.main.fill({});
        inv.armor.fill({});
        inv.offhand = {};
        inv.cursor = {};
        s->SendInventory();
        BroadcastArmor(*s);
        return {};
    }
    Result<void> Server::OpPlayerSetVelocity(PluginCall&, const abi::PlayerSetVelocityRequest& r) {
        PERLIN_PLAYER(r.player)
        s->SetVelocity(r.x, r.y, r.z);
        return {};
    }
    Result<void> Server::OpPlayerTransferDimension(PluginCall&,
                                                   const abi::PlayerTransferDimensionRequest& r) {
        PERLIN_PLAYER(r.player)
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        ChangeDimension(*s, static_cast<int>(r.dimension), r.x, r.y + 1.62, r.z);
        return {};
    }
    Result<void> Server::OpPlayerTitle(PluginCall&, const abi::PlayerTitleRequest& r) {
        PERLIN_PLAYER(r.player)
        s->SendTitle(5, "", r.fadeIn, r.stay, r.fadeOut);
        if (!r.subtitle.empty())
            s->SendTitle(3, r.subtitle, r.fadeIn, r.stay, r.fadeOut);
        s->SendTitle(r.title.empty() ? 0 : 2, r.title, r.fadeIn, r.stay, r.fadeOut);
        return {};
    }
    Result<void> Server::OpPlayerActionBar(PluginCall&, const abi::PlayerActionBarRequest& r) {
        PERLIN_PLAYER(r.player)
        s->SendActionBar(r.text);
        return {};
    }
    Result<void> Server::OpPlayerSound(PluginCall&, const abi::PlayerSoundRequest& r) {
        if (r.sound.empty())
            return Fail(Status::BadArguments);
        if (r.player == 0) {
            for (Session* s : InGamePlayers())
                s->PlaySoundTo(r.sound, r.x, r.y, r.z, r.volume, r.pitch);
            return {};
        }
        PERLIN_PLAYER(r.player)
        s->PlaySoundTo(r.sound, r.x, r.y, r.z, r.volume, r.pitch);
        return {};
    }
    Result<void> Server::OpPlayerTransfer(PluginCall&, const abi::PlayerTransferRequest& r) {
        PERLIN_PLAYER(r.player)
        if (r.host.empty() || r.port == 0)
            return Fail(Status::BadArguments);
        s->Transfer(r.host, r.port);
        return {};
    }
    Result<void> Server::OpPlayerSetOperator(PluginCall&, const abi::PlayerSetOperatorRequest& r) {
        PERLIN_PLAYER(r.player)
        Log("perlite", "{}", SetOperator(s->Name(), r.isOperator));
        return {};
    }
    Result<uint32_t> Server::OpPlayerForm(PluginCall&, const abi::PlayerFormRequest& r) {
        PERLIN_PLAYER(r.player)
        if (r.form.buttons.size() > 256 || r.form.controls.size() > 256)
            return Fail(Status::BadArguments);
        const uint32_t id = s->ShowForm(FormJson(r.form));
        if (formKinds.size() > 4096)
            formKinds.clear();
        formKinds[{s->Id(), id}] = r.form.kind;
        return id;
    }
    Result<void> Server::OpPlayerRunCommand(PluginCall&, const abi::PlayerRunCommandRequest& r) {
        PERLIN_PLAYER(r.player)
        RunCommand(s, r.line);
        return {};
    }
    Result<void> Server::OpPlayerSetSpawn(PluginCall&, const abi::PlayerSetSpawnRequest& r) {
        PERLIN_PLAYER(r.player)
        s->SetSpawnPoint(r.x, r.y, r.z);
        return {};
    }
    Result<uint64_t> Server::OpPlayerByName(PluginCall&, const abi::PlayerByNameRequest& r) {
        Session* s = FindByName(r.name);
        if (!s || !s->InGame())
            return Fail(Status::NotFound);
        return s->Id();
    }

#undef PERLIN_PLAYER

    Result<abi::BlockInfo> Server::OpBlockState(PluginCall&, const abi::BlockStateRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        ChunkManager& w = World(static_cast<int>(r.dimension));
        abi::BlockInfo info;
        if (!w.Peek({r.x >> 4, r.z >> 4}))
            return info;
        const uint16_t id = w.GetBlock(r.x, r.y, r.z);
        info.loaded = true;
        info.name = BlockRegistry::Instance().Name(id);
        info.runtimeId = static_cast<uint32_t>(BlockRegistry::Instance().Hash(id));
        for (const auto& [k, v] : BlockRegistry::Instance().States(id))
            info.states.emplace_back(k, StateText(v));
        info.liquid = BlockLiquid(id) ? 1u : 0u;
        return info;
    }
    Result<void> Server::OpBlockStateSet(PluginCall&, const abi::BlockStateSetRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        const DimensionRange range = RangeOf(dim);
        if (r.y < range.minY || r.y > range.MaxY())
            return Fail(Status::BadArguments);
        if (!World(dim).Peek({r.x >> 4, r.z >> 4}))
            return Fail(Status::Unavailable);
        const std::string name = FullName(r.name);
        uint16_t block = BlockRegistry::kAir;
        if (name != "minecraft:air") {
            if (r.states.empty()) {
                if (!BlockCatalog::Instance().Knows(name))
                    return Fail(Status::BadArguments);
                block = BlockCatalog::Instance().DefaultBlock(name);
            } else {
                StateList states;
                for (const auto& [k, v] : r.states)
                    states.emplace_back(k, ParseState(v));
                std::ranges::sort(states, [](const auto& a, const auto& b) {
                    return a.first < b.first;
                });
                const int32_t hash = BlockNetworkHash(name, states);
                if (!BlockCatalog::Instance().KnownHash(hash))
                    return Fail(Status::BadArguments);
                block = BlockCatalog::Instance().RegistryId(hash);
            }
        }
        ApplyBlock(dim, r.x, r.y, r.z, block);
        return {};
    }
    Result<uint32_t> Server::OpFill(PluginCall&, const abi::FillRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        const DimensionRange range = RangeOf(dim);
        const int x0 = std::min(r.x0, r.x1), x1 = std::max(r.x0, r.x1);
        const int y0 = std::max(std::min(r.y0, r.y1), range.minY),
                  y1 = std::min(std::max(r.y0, r.y1), range.MaxY());
        const int z0 = std::min(r.z0, r.z1), z1 = std::max(r.z0, r.z1);
        if (!worldapi::Cell(x0, y0, z0, range.minY, range.MaxY()) ||
            !worldapi::Cell(x1, y1, z1, range.minY, range.MaxY()))
            return Fail(Status::BadArguments);
        const int64_t volume = (int64_t{x1} - x0 + 1) * (int64_t{y1} - y0 + 1) * (int64_t{z1} - z0 + 1);
        if (volume <= 0 || volume > (1 << 20))
            return Fail(Status::BadArguments);
        const std::string name = FullName(r.block);
        if (name != "minecraft:air" && !BlockCatalog::Instance().Knows(name))
            return Fail(Status::BadArguments);
        const uint16_t block =
            name == "minecraft:air" ? BlockRegistry::kAir : BlockCatalog::Instance().DefaultBlock(name);
        ChunkManager& w = World(dim);
        uint32_t changed = 0;
        for (int x = x0; x <= x1; x++)
            for (int z = z0; z <= z1; z++) {
                if (!w.Peek({x >> 4, z >> 4}))
                    continue;
                for (int y = y0; y <= y1; y++)
                    if (w.GetBlock(x, y, z) != block) {
                        ApplyBlock(dim, x, y, z, block);
                        changed++;
                    }
            }
        return changed;
    }
    Result<abi::ServerRegionSnapshot> Server::OpServerRegionRead(PluginCall&,
                                                                 const abi::ServerRegionSpec& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        const auto range = RangeOf(dim);
        if (!worldapi::Region(r.x, r.y, r.z, r.width, r.height, r.depth, range.minY, range.MaxY()))
            return Fail(Status::BadArguments);
        auto* world = LoadedWorld(dim);
        if (!world)
            return Fail(Status::Unavailable);
        for (int x = r.x >> 4; x <= (r.x + int(r.width) - 1) >> 4; ++x)
            for (int z = r.z >> 4; z <= (r.z + int(r.depth) - 1) >> 4; ++z)
                if (!world->Peek({x, z}))
                    return Fail(Status::Unavailable);
        abi::ServerRegionSnapshot out;
        out.region = r;
        out.indices.reserve(size_t(r.width) * r.height * r.depth);
        std::map<uint16_t, uint16_t> palette;
        auto& registry = BlockRegistry::Instance();
        for (uint32_t y = 0; y < r.height; ++y)
            for (uint32_t z = 0; z < r.depth; ++z)
                for (uint32_t x = 0; x < r.width; ++x) {
                    auto id = world->GetBlock(r.x + int(x), r.y + int(y), r.z + int(z));
                    auto [it, inserted] = palette.try_emplace(id, static_cast<uint16_t>(out.palette.size()));
                    if (inserted) {
                        abi::BlockInfo info;
                        info.loaded = true;
                        info.name = registry.Name(id);
                        info.runtimeId = static_cast<uint32_t>(registry.Hash(id));
                        info.liquid = BlockLiquid(id) ? 1u : 0u;
                        for (const auto& [key, v] : registry.States(id))
                            info.states.emplace_back(key, StateText(v));
                        out.palette.push_back(std::move(info));
                    }
                    out.indices.push_back(it->second);
                }
        return out;
    }
    Result<uint32_t> Server::OpServerBlocksApply(PluginCall&, const abi::ServerBlocksApplyRequest& r) {
        if (!ValidDimension(r.dimension) || r.edits.size() > 1024)
            return Fail(Status::BadArguments);
        if (r.edits.empty())
            return 0u;
        const int dim = static_cast<int>(r.dimension);
        const auto range = RangeOf(dim);
        auto* world = LoadedWorld(dim);
        if (!world)
            return Fail(Status::Unavailable);
        std::set<std::tuple<int, int, int>> coords;
        std::vector<uint16_t> blocks;
        blocks.reserve(r.edits.size());
        auto& catalog = BlockCatalog::Instance();
        auto& registry = BlockRegistry::Instance();
        for (const auto& e : r.edits) {
            if (!worldapi::Cell(e.x, e.y, e.z, range.minY, range.MaxY()) ||
                !coords.emplace(e.x, e.y, e.z).second || e.name.empty() || e.name.size() > 160 ||
                !actorapi::Name(e.name) || e.states.size() > 64)
                return Fail(Status::BadArguments);
            if (!world->Peek({e.x >> 4, e.z >> 4}))
                return Fail(Status::Unavailable);
            if (e.compare && uint32_t(registry.Hash(world->GetBlock(e.x, e.y, e.z))) != e.expectedHash)
                return Fail(Status::Failed);
            const auto name = FullName(e.name);
            uint16_t block = BlockRegistry::kAir;
            if (e.states.empty()) {
                if (name != "minecraft:air" && !catalog.Knows(name))
                    return Fail(Status::BadArguments);
                if (name != "minecraft:air")
                    block = catalog.DefaultBlock(name);
            } else {
                StateList states;
                std::set<std::string> keys;
                for (const auto& [k, v] : e.states) {
                    if (k.empty() || k.size() > 128 || v.size() > 128 || !actorapi::Name(k) ||
                        !actorapi::Name(v) || !keys.insert(k).second)
                        return Fail(Status::BadArguments);
                    states.emplace_back(k, ParseState(v));
                }
                std::ranges::sort(states, [](const auto& a, const auto& b) {
                    return a.first < b.first;
                });
                auto hash = BlockNetworkHash(name, states);
                if (!catalog.KnownHash(hash))
                    return Fail(Status::BadArguments);
                block = catalog.RegistryId(hash);
            }
            blocks.push_back(block);
        }
        uint32_t changed = 0;
        for (size_t i = 0; i < r.edits.size(); ++i) {
            const auto& e = r.edits[i];
            if (world->GetBlock(e.x, e.y, e.z) != blocks[i]) {
                ApplyBlock(dim, e.x, e.y, e.z, blocks[i]);
                ++changed;
            }
        }
        return changed;
    }
    Result<abi::ServerActorTraits> Server::OpServerActorTraitsGet(PluginCall&,
                                                                  const abi::ServerActorTraitsGetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        const auto* damage = m.try_get<actor::AttackDamage>();
        return abi::ServerActorTraits{r.entity, !m.all_of<actor::NoAi>(), damage ? damage->amount : -1.f,
                                      m.all_of<actor::GrowthPaused>()};
    }
    Result<void> Server::OpServerActorTraitsSet(PluginCall&, const abi::ServerActorTraits& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        if (!std::isfinite(r.attackDamage) ||
            (r.attackDamage != -1.f && (r.attackDamage < 0 || r.attackDamage > 2048)))
            return Fail(Status::BadArguments);
        if (r.attackDamage >= 0)
            m.emplace_or_replace<actor::AttackDamage>(r.attackDamage);
        else
            m.remove<actor::AttackDamage>();
        if (r.growthPaused)
            m.emplace_or_replace<actor::GrowthPaused>();
        else
            m.remove<actor::GrowthPaused>();
        if (r.aiEnabled) {
            m.remove<actor::NoAi>();
        } else {
            m.emplace_or_replace<actor::NoAi>();
            m.remove<actor::MoveOrder, actor::Goal, actor::GroundPath, actor::Target, actor::Fuse>();
            auto& velocity = m.get<actor::Velocity>();
            velocity.x = velocity.z = 0;
        }
        return {};
    }
    Result<uint32_t> Server::OpServerRecipeRegister(PluginCall& c, const abi::ServerRecipeSpec& r) {
        if (!sessions.empty())
            return Fail(Status::Unavailable);
        if (!worldapi::ContentId(r.id) || r.count == 0 || r.count > 64 || r.ingredients.empty() ||
            r.ingredients.size() > 9 || (r.width == 0) != (r.height == 0) || r.width > 3 || r.height > 3 ||
            (r.width && r.width * r.height != r.ingredients.size()) || pluginRecipes.size() >= 256)
            return Fail(Status::BadArguments);
        if (pluginRecipes.contains(r.id))
            return Fail(Status::Failed);
        CraftRecipe recipe;
        recipe.identifier = r.id;
        recipe.shaped = r.width != 0;
        recipe.width = r.width;
        recipe.height = r.height;
        auto& catalog = BlockCatalog::Instance();
        auto* output = catalog.ItemByName(FullName(r.output));
        if (!output || r.count > uint32_t(output->maxStack > 0 ? output->maxStack : 64))
            return Fail(Status::BadArguments);
        recipe.output = output->name;
        recipe.outputId = output->networkId;
        recipe.outputCount = r.count;
        for (const auto& in : r.ingredients) {
            if (in.empty()) {
                if (!recipe.shaped)
                    return Fail(Status::BadArguments);
                recipe.input.push_back({"", 1});
                continue;
            }
            auto* item = catalog.ItemByName(FullName(in));
            if (!item)
                return Fail(Status::BadArguments);
            auto name = item->name;
            if (name.starts_with("minecraft:"))
                name.erase(0, 10);
            else
                return Fail(Status::BadArguments);
            recipe.input.push_back({name, 1});
        }
        if (std::ranges::none_of(recipe.input, [](const auto& in) {
                return !in.item.empty();
            }))
            return Fail(Status::BadArguments);
        if (recipe.output.starts_with("minecraft:"))
            recipe.output.erase(0, 10);
        else
            return Fail(Status::BadArguments);
        const auto id = Recipes::Instance().RegisterPluginRecipe(this, std::move(recipe));
        if (!id)
            return Fail(Status::Failed);
        pluginRecipes.emplace(r.id, std::pair{c.plugin, r});
        return id;
    }
    Result<abi::ServerRecipeListResponse> Server::OpServerRecipeList(PluginCall& c) {
        abi::ServerRecipeListResponse out;
        for (const auto& [_, r] : pluginRecipes)
            if (r.first == c.plugin)
                out.recipes.push_back(r.second);
        return out;
    }
    Result<void> Server::OpServerRecipeRemove(PluginCall& c, const abi::ServerRecipeRemoveRequest& r) {
        if (!sessions.empty())
            return Fail(Status::Unavailable);
        auto it = pluginRecipes.find(r.id);
        if (it == pluginRecipes.end() || it->second.first != c.plugin)
            return Fail(Status::NotFound);
        if (!Recipes::Instance().RemovePluginRecipe(this, r.id))
            return Fail(Status::Failed);
        pluginRecipes.erase(it);
        return {};
    }

    Result<void> Server::OpServerActorNavigate(PluginCall&, const abi::ServerNavigationGoal& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        if (!r.ticks) {
            m.remove<actor::MoveOrder, actor::Goal, actor::GroundPath>();
            return {};
        }
        const auto range = RangeOf(manager->Dimension());
        if (r.ticks > 1200 || !std::isfinite(r.speed) || r.speed < 0.1f || r.speed > 3.f ||
            !actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
            return Fail(Status::BadArguments);
        if (m.all_of<actor::NoAi>())
            return Fail(Status::Unavailable);
        m.emplace_or_replace<actor::MoveOrder>(r.x, r.y, r.z, r.speed, int(r.ticks));
        m.remove<actor::GroundPath, actor::PathDelay, actor::Target>();
        return {};
    }
    Result<abi::ServerNavigationGoal>
    Server::OpServerActorNavigationGet(PluginCall&, const abi::ServerActorNavigationGetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        const auto* order = m.try_get<actor::MoveOrder>();
        const auto goal = order ? *order : actor::MoveOrder{};
        return abi::ServerNavigationGoal{r.entity, goal.x, goal.y, goal.z, uint32_t(goal.ticks), goal.speed};
    }
    Result<void> Server::OpServerActorHeldItemSet(PluginCall&, const abi::ServerActorHeldItemSetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        if (!actorapi::Name(r.item))
            return Fail(Status::BadArguments);
        int16_t id = 0;
        if (!r.item.empty()) {
            auto* item = BlockCatalog::Instance().ItemByName(FullName(r.item));
            if (!item)
                return Fail(Status::NotFound);
            id = item->networkId;
        }
        if (id)
            m.emplace_or_replace<actor::HeldItem>(id);
        else
            m.remove<actor::HeldItem>();
        return {};
    }
    Result<abi::ServerActorHeldItemGetResponse>
    Server::OpServerActorHeldItemGet(PluginCall&, const abi::ServerActorHeldItemGetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        const auto* held = m.try_get<actor::HeldItem>();
        auto* item = held ? BlockCatalog::Instance().ItemById(held->networkId) : nullptr;
        return abi::ServerActorHeldItemGetResponse{item ? item->name : std::string()};
    }
    Result<abi::ServerActorEffectsGetResponse>
    Server::OpServerActorEffectsGet(PluginCall&, const abi::ServerActorEffectsGetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        abi::ServerActorEffectsGetResponse out;
        if (const auto* effects = m.try_get<actor::Effects>())
            for (const auto& [id, e] : effects->active)
                out.effects.push_back({static_cast<abi::EffectId>(id), e.amplifier, e.ticks});
        return out;
    }
    Result<void> Server::OpServerActorEffectSet(PluginCall&, const abi::ServerActorEffectSetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        const int id = int(r.effect);
        if ((id != 10 && id != 19 && id != 20) || r.amplifier < 0 || r.amplifier > 6 || r.ticks < 0 ||
            r.ticks > 1200000)
            return Fail(Status::BadArguments);
        auto& active = m.get_or_emplace<actor::Effects>().active;
        if (!r.ticks)
            active.erase(id);
        else
            active[id] = {r.amplifier, r.ticks, 0};
        return {};
    }
    Result<void> Server::OpServerActorEffectsClear(PluginCall&,
                                                   const abi::ServerActorEffectsClearRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!Controllable(m))
            return Fail(Status::NotFound);
        m.remove<actor::Effects>();
        return {};
    }
    Result<abi::WorldVolumeSnapshot> Server::OpServerRegionSnapshotFull(PluginCall&,
                                                                        const abi::ServerRegionSpec& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = int(r.dimension);
        const auto range = RangeOf(dim);
        if (!worldapi::Region(r.x, r.y, r.z, r.width, r.height, r.depth, range.minY, range.MaxY()))
            return Fail(Status::BadArguments);
        auto* world = LoadedWorld(dim);
        if (!world)
            return Fail(Status::Unavailable);
        abi::WorldVolumeSnapshot out;
        out.region = r;
        std::map<uint16_t, uint16_t> palette;
        auto& registry = BlockRegistry::Instance();
        auto index = [&](uint16_t id) {
            auto [it, inserted] = palette.try_emplace(id, uint16_t(out.palette.size()));
            if (inserted) {
                abi::BlockInfo info;
                info.loaded = true;
                info.name = registry.Name(id);
                info.runtimeId = uint32_t(registry.Hash(id));
                for (const auto& [k, v] : registry.States(id))
                    info.states.emplace_back(k, StateText(v));
                out.palette.push_back(std::move(info));
            }
            return it->second;
        };
        for (uint32_t y = 0; y < r.height; ++y)
            for (uint32_t z = 0; z < r.depth; ++z)
                for (uint32_t x = 0; x < r.width; ++x) {
                    const int wx = r.x + int(x), wy = r.y + int(y), wz = r.z + int(z);
                    const auto* col = world->Column(wx >> 4, wz >> 4);
                    if (!col)
                        return Fail(Status::Unavailable);
                    out.primary.push_back(index(col->Get(wx & 15, wy, wz & 15)));
                    out.secondary.push_back(index(col->GetLiquid(wx & 15, wy, wz & 15)));
                    out.biomes.push_back(col->BlockNetBiome(wx & 15, wy, wz & 15));
                }
        return out;
    }
    Result<void> Server::OpTimerSet(PluginCall& ctx, const abi::TimerSpec& r) {
        const auto status = pluginAsync.SetTimer(ctx.plugin, r);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<abi::TimerListResponse> Server::OpTimerList(PluginCall& ctx) {
        return pluginAsync.ListTimers(ctx.plugin);
    }
    Result<void> Server::OpTimerAcknowledge(PluginCall& ctx, const abi::TimerAcknowledgeRequest& r) {
        const auto status = pluginAsync.AckTimer(ctx.plugin, r.id, r.count);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<void> Server::OpTimerCancel(PluginCall& ctx, const abi::TimerCancelRequest& r) {
        const auto status = pluginAsync.CancelTimer(ctx.plugin, r.id);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<void> Server::OpDataJobSubmit(PluginCall& ctx, const abi::DataJobSpec& r) {
        const auto status = pluginAsync.Submit(ctx.plugin, r);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<abi::DataJobListResponse> Server::OpDataJobList(PluginCall& ctx) {
        return pluginAsync.List(ctx.plugin);
    }
    Result<abi::DataJobResult> Server::OpDataJobGet(PluginCall& ctx, const abi::DataJobGetRequest& r) {
        return pluginAsync.Get(ctx.plugin, r.id);
    }
    Result<void> Server::OpDataJobCancel(PluginCall& ctx, const abi::DataJobCancelRequest& r) {
        const auto status = pluginAsync.Cancel(ctx.plugin, r.id);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<void> Server::OpDataJobRelease(PluginCall& ctx, const abi::DataJobReleaseRequest& r) {
        const auto status = pluginAsync.Release(ctx.plugin, r.id);
        if (status != Status::Ok)
            return Fail(status);
        return {};
    }
    Result<abi::TimeGetResponse> Server::OpTimeGet(PluginCall&) {
        return abi::TimeGetResponse{dayTime, dayTime / 24000, static_cast<int32_t>(dayTime % 24000)};
    }
    Result<void> Server::OpTimeSet(PluginCall&, const abi::TimeSetRequest& r) {
        SetDayTime(r.time);
        return {};
    }
    Result<void> Server::OpWeatherSet(PluginCall&, const abi::WeatherSetRequest& r) {
        static const char* kinds[] = {"clear", "rain", "thunder"};
        const int k = static_cast<int>(r.weather);
        if (k < 0 || k > 2)
            return Fail(Status::BadArguments);
        SetWeather(kinds[k], r.ticks > 0 ? r.ticks : 6000);
        return {};
    }
    Result<int32_t> Server::OpGameRuleGet(PluginCall&, const abi::GameRuleGetRequest& r) {
        const auto it = gameRules.find(str::Lower(r.name));
        if (it == gameRules.end())
            return Fail(Status::NotFound);
        return it->second.value;
    }
    Result<void> Server::OpGameRuleSet(PluginCall&, const abi::GameRuleSetRequest& r) {
        if (!SetRule(str::Lower(r.name), r.value))
            return Fail(Status::NotFound);
        return {};
    }
    Result<void> Server::OpDifficultySet(PluginCall&, const abi::DifficultySetRequest& r) {
        const int d = static_cast<int>(r.difficulty);
        if (d < 0 || d > 3)
            return Fail(Status::BadArguments);
        config.difficulty = d;
        for (Session* s : InGamePlayers())
            s->SendDifficulty(d);
        return {};
    }
    Result<void> Server::OpExplode(PluginCall&, const abi::ExplodeRequest& r) {
        if (r.dimension != abi::Dimension::Overworld)
            return Fail(Status::Unavailable);
        if (!std::isfinite(r.power) || r.power <= 0 || r.power > 32)
            return Fail(Status::BadArguments);
        actor::Blasts(mobWorld->World()).explode(r.x, r.y, r.z, r.power, 0, r.breakBlocks);
        return {};
    }
    Result<int32_t> Server::OpHighestBlock(PluginCall&, const abi::HighestBlockRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        ChunkManager& w = World(dim);
        if (!w.Peek({r.x >> 4, r.z >> 4}))
            return Fail(Status::Unavailable);
        const DimensionRange range = RangeOf(dim);
        for (int y = range.MaxY(); y >= range.minY; y--)
            if (w.GetBlock(r.x, y, r.z) != BlockRegistry::kAir)
                return y;
        return Fail(Status::NotFound);
    }
    Result<void> Server::OpParticleAt(PluginCall&, const abi::ParticleAtRequest& r) {
        if (!ValidDimension(r.dimension) || r.name.empty())
            return Fail(Status::BadArguments);
        for (Session* s : PlayersIn(static_cast<int>(r.dimension)))
            s->SpawnParticle(r.name, r.x, r.y, r.z);
        return {};
    }
    Result<void> Server::OpDropItem(PluginCall&, const abi::DropItemRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const auto stack = StackOf(r.item);
        if (!stack || stack->Empty())
            return Fail(Status::BadArguments);
        SpawnItem(*stack, r.x, r.y, r.z, 0, 0.2, 0, 10, static_cast<int>(r.dimension));
        return {};
    }
    Result<abi::BlockCoord> Server::OpWorldSpawnGet(PluginCall&) {
        return abi::BlockCoord{spawnX, spawnY, spawnZ};
    }
    Result<void> Server::OpWorldSpawnSet(PluginCall&, const abi::BlockCoord& at) {
        SetWorldSpawn(at.x, at.y, at.z);
        return {};
    }

    Result<uint64_t> Server::OpEntitySpawn(PluginCall&, const abi::EntitySpawnRequest& r) {
        const auto range = RangeOf(kOverworld);
        if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()) || r.type.empty() ||
            r.type.size() > 160)
            return Fail(Status::BadArguments);
        const auto m = mobWorld->Spawn().mob(FullName(r.type), r.x, r.y, r.z);
        if (!m)
            return Fail(Status::BadArguments);
        if (r.baby)
            m.emplace<actor::Baby>();
        return m.get<actor::ActorId>().value;
    }
    Result<abi::EntityListResponse> Server::OpEntityList(PluginCall&, const abi::EntityListRequest& r) {
        abi::EntityListResponse out;
        const std::string type = r.type.empty() ? std::string() : FullName(r.type);
        for (const auto& m : mobWorld->All()) {
            if (m.all_of<actor::Dying>())
                continue;
            const abi::ServerEntity e = EntityOf(m);
            if (!type.empty() && e.type != type)
                continue;
            if (r.radius > 0) {
                const auto& at = m.get<actor::Position>();
                const double dx = at.x - r.x, dy = at.y - r.y, dz = at.z - r.z;
                if (dx * dx + dy * dy + dz * dz > r.radius * r.radius)
                    continue;
            }
            out.entities.push_back(e);
            if (out.entities.size() >= 4096)
                break;
        }
        return out;
    }
    Result<void> Server::OpEntityRemove(PluginCall&, const abi::EntityRemoveRequest& r) {
        if (!(ManagerOf(r.entity) ? *ManagerOf(r.entity) : *mobWorld).Remove(r.entity))
            return Fail(Status::NotFound);
        return {};
    }
    Result<bool> Server::OpEntityDamage(PluginCall&, const abi::EntityDamageRequest& r) {
        if (!std::isfinite(r.amount) || r.amount < 0)
            return Fail(Status::BadArguments);
        auto* manager = ManagerOf(r.entity);
        if (!manager || !manager->Find(r.entity))
            return Fail(Status::NotFound);
        const auto target = manager->Find(r.entity);
        const auto& at = target.get<actor::Position>();
        return manager->Combat().hurt(target, {r.amount, at.x, at.z, nullptr, 0.0f});
    }
    Result<void> Server::OpEntityTeleport(PluginCall&, const abi::EntityTeleportRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m)
            return Fail(Status::NotFound);
        const auto range = RangeOf(manager->Dimension());
        if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
            return Fail(Status::BadArguments);
        m.get<actor::Position>() = {r.x, r.y, r.z};
        m.get<actor::Velocity>() = {};
        m.remove<actor::OnGround, actor::Goal, actor::GroundPath>();
        m.emplace_or_replace<actor::Pushed>();
        return {};
    }
    Result<void> Server::OpEntitySetVelocity(PluginCall&, const abi::EntitySetVelocityRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m)
            return Fail(Status::NotFound);
        if (!actorapi::Velocity(r.x, r.y, r.z))
            return Fail(Status::BadArguments);
        m.get<actor::Velocity>() = {r.x, r.y, r.z};
        m.emplace_or_replace<actor::Pushed>();
        return {};
    }
    Result<abi::ServerEntity> Server::OpEntityInfo(PluginCall&, const abi::EntityInfoRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m)
            return Fail(Status::NotFound);
        return EntityOf(m, manager->Dimension());
    }
    Result<void> Server::OpEntitySetHealth(PluginCall&, const abi::EntitySetHealthRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m || m.all_of<actor::Dying>())
            return Fail(Status::NotFound);
        if (!std::isfinite(r.health))
            return Fail(Status::BadArguments);
        if (r.health <= 0) {
            manager->Combat().die(m, nullptr);
            return {};
        }
        auto& health = m.get<actor::Health>();
        health.current = std::min(r.health, health.max);
        m.emplace_or_replace<actor::HealthChanged>();
        return {};
    }

    namespace {
        bool ActorPosition(int dim, double x, double y, double z) {
            const auto range = RangeOf(dim);
            return actorapi::Position(x, y, z, range.minY, range.MaxY());
        }
        bool ActorChunkLoaded(ChunkManager* world, double x, double z) {
            return world &&
                   world->Peek({static_cast<int>(std::floor(x)) >> 4, static_cast<int>(std::floor(z)) >> 4});
        }
        // The numbers that plugins know the kinds of actors by.
        int KindOf(const entt::handle& actor) {
            return actor.all_of<actor::FallingBlock>()                     ? 1
                   : actor.all_of<actor::PrimedTnt>()                      ? 2
                   : actor.all_of<actor::ExperienceOrb>()                  ? 3
                   : actor.any_of<actor::Projectile, actor::FishingHook>() ? 4
                   : actor.all_of<actor::EndCrystal>()                     ? 5
                                                                           : 0;
        }
        abi::ServerActorState ActorState(const entt::handle& m, int dim) {
            const auto& velocity = m.get<actor::Velocity>();
            const auto& rotation = m.get<actor::Rotation>();
            const auto* name = m.try_get<actor::CustomName>();
            const auto* variant = m.try_get<actor::Variant>();
            const auto* color = m.try_get<actor::Color>();
            abi::ServerActorState r;
            r.entity = EntityOf(m, dim);
            r.vx = velocity.x;
            r.vy = velocity.y;
            r.vz = velocity.z;
            r.pitch = rotation.pitch;
            r.headYaw = rotation.headYaw;
            r.name = name ? name->text : std::string();
            r.persistent = m.all_of<actor::Persistent>();
            r.onGround = m.all_of<actor::OnGround>();
            r.variant = variant ? variant->value : -1;
            r.color = color ? color->value : -1;
            r.kind = KindOf(m);
            r.age = m.get<actor::Age>().ticks;
            return r;
        }
    }
    Result<uint64_t> Server::OpServerActorSpawn(PluginCall&, const abi::ServerSpawnSpec& r) {
        if (!ValidDimension(r.dimension) || r.type.empty() || r.type.size() > 160 ||
            !actorapi::Name(r.type) || !actorapi::Name(r.name) || !actorapi::Rotation(r.yaw, r.pitch, r.yaw))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        if (!ActorPosition(dim, r.x, r.y, r.z) || !FindMob(FullName(r.type).c_str()))
            return Fail(Status::BadArguments);
        if (!ActorChunkLoaded(LoadedWorld(dim), r.x, r.z))
            return Fail(Status::Unavailable);
        const actor::SpawnLook look{actorapi::Angle(r.yaw), r.pitch, r.baby, r.name};
        const auto mob = MobsIn(dim).Spawn().mob(FullName(r.type), r.x, r.y, r.z, r.persistent, &look);
        return mob ? Result<uint64_t>(mob.get<actor::ActorId>().value) : Fail(Status::Failed);
    }
    Result<abi::ServerActorQueryResponse> Server::OpServerActorQuery(PluginCall&,
                                                                     const abi::ServerActorQueryRequest& r) {
        if (!ValidDimension(r.dimension) || !std::isfinite(r.x) || !std::isfinite(r.y) ||
            !std::isfinite(r.z) || !std::isfinite(r.radius) || r.radius < 0 || r.radius > 30000000 ||
            r.limit < 1 || r.limit > 1024 || r.type.size() > 160 || !actorapi::Name(r.type))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        abi::ServerActorQueryResponse out;
        const std::string type = r.type.empty() ? std::string{} : FullName(r.type);
        for (const auto& m : MobsIn(dim).All()) {
            if (m.all_of<actor::Dying>() || m.get<actor::Health>().current <= 0)
                continue;
            if (r.radius > 0) {
                const auto& at = m.get<actor::Position>();
                const double dx = at.x - r.x, dy = at.y - r.y, dz = at.z - r.z;
                if (dx * dx + dy * dy + dz * dz > r.radius * r.radius)
                    continue;
            }
            auto state = ActorState(m, dim);
            if (!type.empty() && state.entity.type != type)
                continue;
            out.actors.push_back(std::move(state));
            if (out.actors.size() >= r.limit)
                break;
        }
        return out;
    }
    Result<abi::ServerActorState> Server::OpServerActorGet(PluginCall&, const abi::ServerActorGetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m || m.all_of<actor::Dying>())
            return Fail(Status::NotFound);
        return ActorState(m, manager->Dimension());
    }
    Result<void> Server::OpServerActorPoseSet(PluginCall&, const abi::ServerActorPose& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!m || m.all_of<actor::Dying>())
            return Fail(Status::NotFound);
        if (!ActorPosition(manager->Dimension(), r.x, r.y, r.z) ||
            !actorapi::Rotation(r.yaw, r.pitch, r.headYaw))
            return Fail(Status::BadArguments);
        if (!ActorChunkLoaded(LoadedWorld(manager->Dimension()), r.x, r.z))
            return Fail(Status::Unavailable);
        m.get<actor::Position>() = {r.x, r.y, r.z};
        m.get<actor::Rotation>() = {actorapi::Angle(r.yaw), actorapi::Angle(r.headYaw), r.pitch};
        if (!r.keepVelocity)
            m.get<actor::Velocity>() = {};
        m.remove<actor::OnGround, actor::Goal, actor::Patience, actor::GroundPath, actor::PathDelay>();
        m.emplace_or_replace<actor::Pushed>();
        return {};
    }
    Result<void> Server::OpServerActorAppearanceSet(PluginCall&, const abi::ServerActorAppearance& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!LiveMob(m))
            return Fail(Status::NotFound);
        if (!actorapi::Name(r.name))
            return Fail(Status::BadArguments);
        if (r.name.empty())
            m.remove<actor::CustomName>();
        else
            m.emplace_or_replace<actor::CustomName>(r.name);
        if (m.all_of<actor::Baby>() != r.baby) {
            m.remove<actor::Baby, actor::GrowthPaused>();
            if (r.baby)
                m.emplace<actor::Baby>();
        }
        if (r.persistent || m.any_of<actor::Dragon, actor::Tamed>())
            m.emplace_or_replace<actor::Persistent>();
        else
            m.remove<actor::Persistent>();
        return {};
    }
    Result<void> Server::OpServerActorVitalsSet(PluginCall&, const abi::ServerActorVitalsSetRequest& r) {
        auto* manager = ManagerOf(r.entity);
        const auto m = manager ? manager->Find(r.entity) : entt::handle{};
        if (!LiveMob(m))
            return Fail(Status::NotFound);
        if (!actorapi::Vitals(r.health, r.maxHealth))
            return Fail(Status::BadArguments);
        m.get<actor::Health>().max = r.maxHealth;
        if (r.health == 0) {
            manager->Combat().die(m, nullptr);
            return {};
        }
        m.get<actor::Health>().current = r.health;
        m.emplace_or_replace<actor::HealthChanged>();
        return {};
    }
    Result<uint64_t> Server::OpServerProjectileSpawn(PluginCall&, const abi::ServerProjectileSpec& r) {
        if (!ValidDimension(r.dimension) || !actorapi::Projectile(static_cast<int>(r.kind)) ||
            !actorapi::Velocity(r.vx, r.vy, r.vz))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        if (!ActorPosition(dim, r.x, r.y, r.z))
            return Fail(Status::BadArguments);
        if (!ActorChunkLoaded(LoadedWorld(dim), r.x, r.z))
            return Fail(Status::Unavailable);
        if (r.owner) {
            auto* actor = ManagerOf(r.owner);
            auto* player = FindSession(r.owner);
            if (!(actor && actor->Dimension() == dim && !actor->Find(r.owner).all_of<actor::Dying>()) &&
                !(player && player->InGame() && !player->Dead() && player->DimensionId() == dim))
                return Fail(Status::NotFound);
        }
        const auto type = static_cast<actor::ProjectileType>(r.kind);
        ItemStack ammunition;
        const ItemStack* item = nullptr;
        using enum actor::ProjectileType;
        if (type == Firework || type == Trident) {
            const auto* def = BlockCatalog::Instance().ItemByName(
                type == Firework ? "minecraft:firework_rocket" : "minecraft:trident");
            if (!def)
                return Fail(Status::Unavailable);
            ammunition.networkId = def->networkId;
            ammunition.count = 1;
            item = &ammunition;
        }
        const auto m =
            MobsIn(dim).Spawn().projectile(type, r.x, r.y, r.z, r.vx, r.vy, r.vz, r.owner, r.pickup, item);
        return m ? Result<uint64_t>(m.get<actor::ActorId>().value) : Fail(Status::Failed);
    }
    Result<uint64_t> Server::OpServerFallingBlockSpawn(PluginCall&,
                                                       const abi::ServerFallingBlockSpawnRequest& r) {
        if (!ValidDimension(r.dimension) || r.block.empty() || r.block.size() > 160 ||
            !actorapi::Name(r.block))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        const auto name = FullName(r.block);
        if (!ActorPosition(dim, r.x, r.y, r.z) || !BlockCatalog::Instance().Knows(name))
            return Fail(Status::BadArguments);
        const uint16_t block = BlockCatalog::Instance().DefaultBlock(name);
        if (!block || BlockLiquid(block))
            return Fail(Status::BadArguments);
        if (!ActorChunkLoaded(LoadedWorld(dim), r.x, r.z))
            return Fail(Status::Unavailable);
        return MobsIn(dim).Spawn().fallingBlock(r.x, r.y, r.z, block).get<actor::ActorId>().value;
    }
    Result<uint64_t> Server::OpServerCrystalSpawn(PluginCall&, const abi::ServerCrystalSpawnRequest& r) {
        if (!ValidDimension(r.dimension))
            return Fail(Status::BadArguments);
        const int dim = static_cast<int>(r.dimension);
        if (!ActorPosition(dim, r.x, r.y, r.z))
            return Fail(Status::BadArguments);
        if (!ActorChunkLoaded(LoadedWorld(dim), r.x, r.z))
            return Fail(Status::Unavailable);
        return MobsIn(dim).Spawn().crystal(r.x, r.y, r.z, r.showBase).get<actor::ActorId>().value;
    }
    Result<abi::ServerActorTypesResponse> Server::OpServerActorTypes(PluginCall&) {
        abi::ServerActorTypesResponse out;
        for (const auto& type : MobRegistry::Instance().All())
            out.types.emplace_back(type.def.id);
        std::ranges::sort(out.types);
        out.types.erase(std::unique(out.types.begin(), out.types.end()), out.types.end());
        return out;
    }

    Result<abi::RestText> Server::OpRunCommand(PluginCall& c, const abi::RunCommandRequest& r) {
        Log("perlite", "[{}] ran /{}", c.plugin, r.line);
        abi::RestText out;
        std::string* const outer = std::exchange(consoleReplies, &out.value);
        RunConsoleCommand(r.line);
        consoleReplies = outer;
        return out;
    }
    Result<void> Server::OpMotdSet(PluginCall&, const abi::MotdSetRequest& r) {
        if (r.motd.empty() || r.motd.size() > 256)
            return Fail(Status::BadArguments);
        config.motd = r.motd;
        config.name = r.motd;
        return {};
    }
    Result<void> Server::OpLootTableOverride(PluginCall& c, const abi::LootTableOverrideRequest& r) {
        std::string error;
        if (!LootTables::Instance().Override(r.key, r.json, error)) {
            LogWarn("perlite", "[{}] loot table {}: {}", c.plugin, r.key, error);
            return Fail(Status::BadArguments);
        }
        return {};
    }
    Result<abi::RestText> Server::OpLootTableGet(PluginCall&, const abi::LootTableGetRequest& r) {
        std::string text = LootTables::Instance().Source(r.key);
        if (text.empty())
            return Fail(Status::NotFound);
        return abi::RestText{std::move(text)};
    }

    bool Server::HookPreLogin(Session& who, std::string& reason) {
        if (!plugins->AnyoneListens(abi::Event::PreLogin))
            return false;
        const bool cancelled =
            plugins->Dispatch<abi::Event::PreLogin>({who.Name(), who.Xuid(), who.Address()});
        if (cancelled)
            reason = plugins->AmendedText("reason").value_or("");
        return cancelled;
    }

    bool Server::HookPlayerDamage(Session& who, float& amount, Session::DamageCause cause, Session* attacker,
                                  const std::string& source) {
        if (!plugins->AnyoneListens(abi::Event::PlayerDamage))
            return false;
        abi::EventServerDamage e;
        e.player = who.Id();
        e.amount = amount;
        e.cause = static_cast<abi::DamageCause>(static_cast<int>(cause));
        e.attacker = attacker ? attacker->Id() : 0;
        e.attackerType = attacker ? "minecraft:player" : source;
        if (plugins->Dispatch<abi::Event::PlayerDamage>(e))
            return true;
        if (const auto v = plugins->AmendedNumber("amount"))
            amount = static_cast<float>(*v);
        return false;
    }

    void Server::HookPlayerDeath(Session& who, Session::DamageCause cause, const std::string& source) {
        if (!plugins->AnyoneListens(abi::Event::PlayerDeath))
            return;
        Session* killer = source.empty() ? nullptr : FindByName(source);
        plugins->Dispatch<abi::Event::PlayerDeath>({who.Id(),
                                                    static_cast<abi::DamageCause>(static_cast<int>(cause)),
                                                    killer ? killer->Id() : 0, source});
    }

    void Server::HookPlayerRespawn(Session& who) {
        if (plugins->AnyoneListens(abi::Event::PlayerRespawn))
            plugins->Dispatch<abi::Event::PlayerRespawn>({who.Id(), who.Name()});
    }

    bool Server::HookPlayerUse(Session& who, int x, int y, int z, int face) {
        if (!plugins->AnyoneListens(abi::Event::PlayerUseBlock))
            return false;
        abi::EventPlayerUse e;
        e.player = who.Id();
        e.x = x;
        e.y = y;
        e.z = z;
        e.face = static_cast<abi::Face>(std::clamp(face, 0, 5));
        ChunkManager& w = World(who.DimensionId());
        if (w.Peek({x >> 4, z >> 4}))
            e.block = BlockRegistry::Instance().Name(w.GetBlock(x, y, z));
        e.item = ItemOf(who.Inventory().Held()).name;
        return plugins->Dispatch<abi::Event::PlayerUseBlock>(e);
    }

    bool Server::HookPlayerAttack(Session& who, uint64_t target, float& damage) {
        if (!plugins->AnyoneListens(abi::Event::PlayerAttack))
            return false;
        std::string type;
        if (FindSession(target))
            type = "minecraft:player";
        else if (auto* manager = ManagerOf(target))
            type = EntityOf(manager->Find(target)).type;
        if (plugins->Dispatch<abi::Event::PlayerAttack>({who.Id(), target, type, damage}))
            return true;
        if (const auto v = plugins->AmendedNumber("damage"))
            damage = static_cast<float>(*v);
        return false;
    }

    bool Server::HookEntityDamage(uint64_t id, const char* type, float& amount, Session* attacker) {
        if (!plugins->AnyoneListens(abi::Event::EntityDamage))
            return false;
        abi::EventEntityDamage e;
        e.entity = id;
        e.type = type;
        e.amount = amount;
        e.cause = attacker ? abi::DamageCause::Player : abi::DamageCause::Generic;
        e.attacker = attacker ? attacker->Id() : 0;
        if (plugins->Dispatch<abi::Event::EntityDamage>(e))
            return true;
        if (const auto v = plugins->AmendedNumber("amount"))
            amount = static_cast<float>(*v);
        return false;
    }

    void Server::HookEntityDeath(uint64_t id, const char* type, double x, double y, double z,
                                 Session* killer) {
        if (plugins->AnyoneListens(abi::Event::EntityDeath))
            plugins->Dispatch<abi::Event::EntityDeath>({id, type, x, y, z, killer ? killer->Id() : 0});
    }

    bool Server::HookEntitySpawn(const std::string& type, uint64_t id, double x, double y, double z,
                                 bool natural) {
        if (!plugins->AnyoneListens(abi::Event::EntitySpawn))
            return false;
        return plugins->Dispatch<abi::Event::EntitySpawn>({id, type, x, y, z, natural});
    }

    bool Server::HookItemConsume(Session& who, const std::string& item) {
        if (!plugins->AnyoneListens(abi::Event::ItemConsume))
            return false;
        return plugins->Dispatch<abi::Event::ItemConsume>({who.Id(), item, 1});
    }

    void Server::HookGameModeChange(Session& who, int from, int to) {
        if (plugins->AnyoneListens(abi::Event::GameModeChange))
            plugins->Dispatch<abi::Event::GameModeChange>(
                {who.Id(), static_cast<abi::GameMode>(from), static_cast<abi::GameMode>(to)});
    }

    void Server::HookFormResponse(Session& who, uint32_t form, const std::string& data) {
        const auto it = formKinds.find({who.Id(), form});
        if (it == formKinds.end())
            return;
        const abi::FormKind kind = it->second;
        formKinds.erase(it);
        if (!plugins->AnyoneListens(abi::Event::FormResponse))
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
        plugins->Dispatch<abi::Event::FormResponse>(e);
    }

    void Server::HookPlayerMove(Session& who) {
        if (!plugins->AnyoneListens(abi::Event::PlayerMove))
            return;
        plugins->Dispatch<abi::Event::PlayerMove>({who.Id(), static_cast<abi::Dimension>(who.DimensionId()),
                                                   who.X(), who.Y() - 1.62, who.Z(), who.Yaw(), who.Pitch(),
                                                   who.OnGround()});
    }

    bool Server::HookExplosion(double x, double y, double z, float& power, uint64_t source) {
        if (!plugins->AnyoneListens(abi::Event::Explosion))
            return false;
        std::string type;
        if (auto* manager = ManagerOf(source))
            type = EntityOf(manager->Find(source)).type;
        if (plugins->Dispatch<abi::Event::Explosion>({x, y, z, power, source, type}))
            return true;
        if (const auto v = plugins->AmendedNumber("power"))
            power = static_cast<float>(*v);
        return false;
    }

    bool Server::HookItemDrop(Session& who, const ItemStack& stack) {
        if (!plugins->AnyoneListens(abi::Event::ItemDrop))
            return false;
        const abi::ServerItem item = ItemOf(stack);
        return plugins->Dispatch<abi::Event::ItemDrop>({who.Id(), item.name, item.count});
    }

    bool Server::HookItemPickup(Session& who, const ItemStack& stack) {
        if (!plugins->AnyoneListens(abi::Event::ItemPickup))
            return false;
        const abi::ServerItem item = ItemOf(stack);
        return plugins->Dispatch<abi::Event::ItemPickup>({who.Id(), item.name, item.count});
    }

    bool Server::HookContainerOpen(Session& who, int x, int y, int z, const std::string& block) {
        if (!plugins->AnyoneListens(abi::Event::ContainerOpen))
            return false;
        return plugins->Dispatch<abi::Event::ContainerOpen>({who.Id(), x, y, z, block});
    }

    void Server::HookDimensionChange(Session& who, int from, int to) {
        if (plugins->AnyoneListens(abi::Event::DimensionChange))
            plugins->Dispatch<abi::Event::DimensionChange>(
                {who.Id(), static_cast<abi::Dimension>(from), static_cast<abi::Dimension>(to)});
    }

    bool Server::HookServerCommand(Session* from, std::string& line) {
        if (!plugins->AnyoneListens(abi::Event::ServerCommand))
            return false;
        if (plugins->Dispatch<abi::Event::ServerCommand>({from ? from->Id() : 0, line}))
            return true;
        if (const auto v = plugins->AmendedText("line"); v && !v->empty())
            line = *v;
        return false;
    }
}
