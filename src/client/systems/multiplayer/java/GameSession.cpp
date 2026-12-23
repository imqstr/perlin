#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/java/VersionActions.hpp"
#include "client/systems/multiplayer/session/ScoreboardRanking.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaLegacyText.hpp"
#include "util/Log.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <algorithm>
#include <span>
#include <utility>

namespace perlin {
    namespace {
        constexpr size_t kReplayUndoBytes = static_cast<size_t>(768) << 20;
    }

    java::GameSession::GameSession(java::Version version) : GameSession(version, BlockPalette::Instance()) {}

    java::GameSession::GameSession(java::Version version, BlockPalette& palette)
        : perlin::GameSession(palette), javaSession(java::session::Create(version)) {
        rules = &perlin::session::javaRules(version);
        entities.UseJavaSystems(version);
        javaPlay.actions = &java::ActionsFor(version);
    }

    java::GameSession::~GameSession() {
        Retire();
    }

    perlin::session::PlayerActions& java::GameSession::Actions() {
        return javaPlayer;
    }

    perlin::session::InventoryActions& java::GameSession::Inventory() {
        return javaInventory;
    }

    bool java::GameSession::Connect(const std::string& host, uint16_t port) {
        return javaPlay.Connect(host, port);
    }

    void java::GameSession::Disconnect() {
        Connection().stage = perlin::session::ConnectionStage::Disconnected;
        if (javaPlay.Transport())
            javaPlay.Transport()->Close();
    }

    void java::GameSession::Update() {
        if (!Connection().Cancelled())
            javaPlay.Update();
    }

    std::string java::GameSession::ServerBrand() const {
        return javaWorld.ServerBrand();
    }

    bool java::GameSession::SendChat(const std::string& message) {
        const auto text = java::OutgoingChat(message, javaSession->Rules().chatLength);
        if (!text)
            return false;
        java::Writer p;
        p.String(*text);
        return javaPackets.Send(0x01, p);
    }

    bool java::GameSession::SendScriptMessage(const std::string& id, const std::string& data) {
        if (!id.starts_with("perlin:") || id.size() <= 7 || id.size() > 20 || data.size() > 32767)
            return false;
        java::Writer msg;
        msg.String(id);
        msg.Raw(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(data.data()), data.size()));
        return javaPackets.Send(0x17, msg);
    }

    bool java::GameSession::SendCommand(const std::string& command) {
        return SendChat(command.starts_with('/') ? command : "/" + command);
    }

    bool java::GameSession::AnswerForm(uint32_t id, const std::string* data, bool) {
        return javaScreens.HandleLocalForm(id, data);
    }

    std::vector<session::BossBar> java::GameSession::BossBars() const {
        if (javaSession->Protocol() == java::Version::Release1122)
            return ServerUi().bossBars;
        // Java 1.8.9 derives the HUD from nearby actors instead of a boss bar packet.
        constexpr double legacyBossRadius = 256.0;
        const auto me = Movement().Pose();
        const auto boss = entities.nearestBoss({me.x, me.y, me.z}, legacyBossRadius);
        if (!boss) {
            return {};
        }
        perlin::session::BossBar bar;
        bar.id = static_cast<int64_t>(boss->runtimeId);
        const auto fallback = boss->kind == entity::BossKind::Wither ? "Wither" : "Ender Dragon";
        bar.title = boss->nameTag.empty() ? std::string(fallback) : java::LegacyDisplayText(boss->nameTag);
        bar.progress = boss->progress;
        std::vector<perlin::session::BossBar> bars;
        bars.push_back(std::move(bar));
        return bars;
    }

    session::ScoreboardView java::GameSession::ReadScoreboard() const {
        std::string objective = ServerUi().sidebarObjective;
        if (const auto* team = javaPlay.teams.Find(Connection().playerName);
            team && team->color >= 0 && team->color <= 15) {
            const auto& colored = javaPlay.displayObjectives[3 + team->color];
            if (!colored.empty())
                objective = colored;
        }
        auto view = ServerUi().RankScores(objective, perlin::session::ScoreTieBreak::PlayerName);
        view.title = java::LegacyDisplayText(view.title);
        for (auto& row : view.rows)
            row.name = java::LegacyDisplayText(javaPlay.teams.FormatSidebar(row.name));
        return view;
    }

    bool java::GameSession::SendSignText(int x, int y, int z, bool front, const std::string& text) {
        const auto packet = javaSession->EncodeSign({x, y, z, front, text});
        return packet && javaSession->SendNative(*packet);
    }

    GameSession::HeldBook java::GameSession::ReadHeldBook(OpenBookState& book) const {
        book.original.edition = perlin::book::Edition::Java;
        const auto& held = javaPlay.inventory.player[36 + book.slot];
        if (java::Empty(held) || (held.id != 386 && held.id != 387))
            return HeldBook::None;
        book.javaBook = java::ReadBook(held);
        const auto& source = book.javaBook;
        book.original.editable = source.editable;
        book.original.title = source.title;
        book.original.author = source.author;
        for (const auto& text : source.pages) {
            perlin::book::Page page;
            if (source.editable)
                page.text = text;
            else {
                auto rich = java::ReadBookPage(text);
                page.text = std::move(rich.text);
                for (auto& action : rich.actions)
                    page.actions.push_back({action.begin, action.end, std::move(action.command),
                                            action.hover ? action.hover->text : std::string()});
            }
            book.original.pages.push_back(std::move(page));
        }
        return HeldBook::Readable;
    }

    bool java::GameSession::SendBook(const OpenBookState& open, const perlin::book::Document& document,
                                     std::vector<perlin::book::Page> pages, bool sign) {
        auto book = open.javaBook;
        std::vector<std::string> texts;
        for (const auto& page : pages)
            texts.push_back(page.text);
        book.modified = texts != book.pages || sign;
        book.pages = std::move(texts);
        book.title = document.title;
        if (const auto packet = javaSession->EncodeBook(book, open.slot, sign, Connection().playerName))
            return javaSession->SendNative(*packet);
        return true;
    }

    bool java::GameSession::HoldsBook(const OpenBookState& open) const {
        return javaPlay.inventory.player[36 + open.slot] == open.javaBook.stack;
    }

    bool java::GameSession::ColumnSettled(int cx, int cz) const {
        return netLevel.ColumnReady(cx, cz);
    }

    std::optional<std::array<double, 4>> java::GameSession::WorldBorder() const {
        const auto border = javaWorld.Border();
        if (!border.active)
            return std::nullopt;
        return std::array<double, 4>{border.minX, border.minZ, border.maxX, border.maxZ};
    }

    bool java::GameSession::PlayerInWorld() const {
        return loadProgress.Initialized() || javaPlayer.AwaitingSpawn();
    }

    uint64_t java::GameSession::WatchedActor() const {
        return javaWorld.CameraEntity();
    }

    bool java::GameSession::RequestCompletion(const std::string& text) {
        return javaScreens.RequestCompletion(text);
    }

    std::optional<GameSession::Completion> java::GameSession::TakeCompletion() {
        return javaScreens.TakeCompletion();
    }

    void java::GameSession::RequestChunkRadiusNow() {
        // The Java tick sends C15 when the clamped view distance changes.
        loadProgress.grantedRadius = loadProgress.chunkRadius;
    }

    void java::GameSession::InjectClientPacket(uint32_t id, const std::vector<uint8_t>& body) {
        if (!observers.replayMode)
            return;
        java::Reader in{body};
        ReplayClientEvent event;
        switch (id) {
        case 0x07: { // digging: start, abort and finish have the same numbers in both editions
            event.kind = ReplayClientEvent::Kind::BlockAction;
            event.action = in.U8();
            in.Position(event.x, event.y, event.z);
            event.face = in.U8();
            if (event.action > 2)
                return;
            break;
        }
        case 0x09:
            event.kind = ReplayClientEvent::Kind::Hotbar;
            event.slot = in.U16();
            break;
        case 0x0a:
            event.kind = ReplayClientEvent::Kind::Swing;
            event.offhand = in.Remaining() && in.U8() == 1;
            break;
        default:
            return;
        }
        if (in.ok)
            observers.replayClientEvents.push_back(event);
    }

    void java::GameSession::BeginReplay(const std::string& name, const std::string& uuid,
                                        uint64_t localRuntimeId) {
        observers.replayMode = true;
        Connection().playerName = name;
        Movement().runtimeId = localRuntimeId;
        javaPlay.OpenReplay(name, uuid);
        Connection().stage = perlin::session::ConnectionStage::InGame;
        netLevel.EnableUndo(kReplayUndoBytes);
    }

    void java::GameSession::HandleInjected(uint32_t id, const std::vector<uint8_t>& body) {
        java::Reader in{body};
        if (IsReplay() && !javaPackets.Handle(id, in))
            Log("replay", "skipped Java packet {} ({} bytes)", id, body.size());
    }

    bool java::GameSession::HeldItemUseOnCooldown() const {
        const auto& item =
            useOffhand ? inventory.offhand : inventory.hotbar[std::clamp(inventory.selected, 0, 8)];
        return cooldowns.running.Active(item.name);
    }

    int java::GameSession::HeldItemEnchantLevel(int id) const {
        for (const auto& [enchant, level] : inventory.hotbar[std::clamp(inventory.selected, 0, 8)].enchants)
            if (enchant == id)
                return level;
        return 0;
    }

    std::vector<GameSession::RecipeEntry> java::GameSession::GetRecipes(int side) const {
        return javaInventory.Recipes(side);
    }
}
