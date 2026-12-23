#include <limits>
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/multiplayer/NbtJson.hpp"
#include "util/Log.hpp"
#include "util/Env.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace perlin {
    using namespace proto;

    namespace {
        constexpr uint32_t kFirstSignForm = 0xF0000000u;
    }

    bool GameSession::TakeDduiScreen(ui::DduiScreen& out) {
        if (serverUi.pendingDdui.empty())
            return false;
        out = std::move(serverUi.pendingDdui.front());
        serverUi.pendingDdui.pop_front();
        return true;
    }

    bool GameSession::TakeServerForm(ServerForm& out) {
        if (serverUi.pendingForms.empty())
            return false;
        out = std::move(serverUi.pendingForms.front());
        serverUi.pendingForms.pop_front();
        return true;
    }

    bool GameSession::TakeToast(ServerToast& out) {
        if (serverUi.toasts.empty())
            return false;
        out = std::move(serverUi.toasts.front());
        serverUi.toasts.pop_front();
        return true;
    }

    bool GameSession::TakePickItemNotice(GuiDataState::Notice& out) {
        return serverUi.guiData.TakeNotice(out);
    }

    void GameSession::TickServerGui() {
        serverUi.guiData.Tick();
    }

    void GameSession::ResetServerGui() {
        serverUi.guiData.Clear();
        serverUi.openBook.reset();
        serverUi.pendingDdui.clear();
        serverUi.openDdui.clear();
        serverUi.dduiState.Clear();
        serverUi.inventoryUiOptions = {};
        serverUi.furnaceUiOptions = {};
    }

    std::vector<GameSession::BossBar> GameSession::BossBars() const {
        return serverUi.bossBars;
    }

    std::shared_ptr<const GameSession::ScoreboardView> GameSession::ScoreboardSnapshot() const {
        return serverUi.scoreboardCache.Get([this] {
            return ReadScoreboard();
        });
    }

    GameSession::ScoreboardView GameSession::RankScores(const std::string& objective,
                                                        session::ScoreTieBreak order) const {
        ScoreboardView view;
        const auto shown = serverUi.objectives.find(objective);
        if (objective.empty() || shown == serverUi.objectives.end())
            return view;
        view.visible = true;
        view.title = shown->second.display;
        view.descending = shown->second.sortOrder == 1;
        session::ScoreboardRanking ranking(view.descending, order);
        const auto& scores = serverUi.scoreValues;
        auto it = scores.lower_bound({objective, (std::numeric_limits<int64_t>::min)()});
        for (; it != scores.end() && it->first.objective == objective; ++it) {
            const auto& [key, value] = *it;
            // Java hides the names that start with a hash.
            if (order != session::ScoreTieBreak::PlayerName || !value.name.starts_with('#'))
                ranking.consider({value.name, value.score, key.id});
        }
        view.rows.reserve(ranking.visible().size());
        for (const auto& entry : ranking.visible())
            view.rows.push_back({std::string(entry.name), entry.score, entry.id});
        return view;
    }

    bool GameSession::SendFormResponse(uint32_t id, const std::string* data, bool busy) {
        if (id < kFirstSignForm)
            return AnswerForm(id, data, busy);
        SignEditRequest request;
        bool known = false;
        const auto it = serverUi.signForms.find(id);
        if (it != serverUi.signForms.end()) {
            request = it->second;
            serverUi.signForms.erase(it);
            known = true;
        }
        if (!known || !data)
            return known;
        json::Value answers;
        std::string error;
        if (!json::Value::Parse(*data, answers, error) || !answers.IsArray())
            return false;
        std::string text;
        for (size_t i = 0; i < 4; i++) {
            if (i > 0)
                text += '\n';
            if (i < answers.ArrayOrEmpty().size() && answers.ArrayOrEmpty()[i].IsString())
                text += answers.ArrayOrEmpty()[i].StringOrEmpty();
        }
        return SendSignText(request.x, request.y, request.z, request.front, text);
    }

    bool GameSession::TakeSignRequest(SignEditRequest& out) {
        if (serverUi.signRequests.empty())
            return false;
        out = serverUi.signRequests.front();
        serverUi.signRequests.pop_front();
        return true;
    }

    void GameSession::QueueSignEditor(int x, int y, int z, bool front) {
        BlockEntity existing;
        std::string text;
        if (blockEntities.Get(x, y, z, existing))
            text = front ? existing.front.text : existing.back.text;
        std::vector<std::string> lines(4);
        size_t from = 0;
        for (size_t i = 0; i < 4 && from <= text.size(); i++) {
            const size_t end = text.find('\n', from);
            lines[i] = text.substr(from, end == std::string::npos ? std::string::npos : end - from);
            if (end == std::string::npos)
                break;
            from = end + 1;
        }
        json::Value form = json::Value::MakeObject();
        form.Set("type", json::Value("custom_form"));
        form.Set("title", json::Value(front ? "Edit Sign" : "Edit Sign (Back)"));
        json::Value content = json::Value::MakeArray();
        for (size_t i = 0; i < 4; i++) {
            json::Value input = json::Value::MakeObject();
            input.Set("type", json::Value("input"));
            input.Set("text", json::Value("Line " + std::to_string(i + 1)));
            input.Set("placeholder", json::Value(""));
            input.Set("default", json::Value(lines[i]));
            content.Push(std::move(input));
        }
        form.Set("content", std::move(content));
        const uint32_t id = kFirstSignForm + serverUi.signFormSerial++;
        serverUi.signForms[id] = {x, y, z, front};
        serverUi.pendingForms.push_back({id, form.Dump()});
        if (serverUi.pendingForms.size() > 16) {
            serverUi.signForms.erase(serverUi.pendingForms.front().id);
            serverUi.pendingForms.pop_front();
        }
    }

    int GameSession::WindowProperty(int window, int property, int fallback) const {
        auto w = serverUi.windowData.find(window);
        if (w == serverUi.windowData.end())
            return fallback;
        auto v = w->second.find(property);
        return v == w->second.end() ? fallback : v->second;
    }

    bool GameSession::TakeNpcDialogue(NpcDialogueView& out) {
        if (serverUi.npcDialogues.empty())
            return false;
        out = std::move(serverUi.npcDialogues.front());
        serverUi.npcDialogues.pop_front();
        return true;
    }

    bool GameSession::TakeTrade(TradeView& out) {
        if (!serverUi.pendingTrade)
            return false;
        out = std::move(*serverUi.pendingTrade);
        serverUi.pendingTrade.reset();
        return true;
    }

    std::optional<GameSession::MapView> GameSession::Map(int64_t id) const {
        auto it = serverUi.maps.find(id);
        if (it == serverUi.maps.end())
            return std::nullopt;
        return it->second;
    }

    GameSession::TitleText GameSession::GetTitleText() const {
        return serverUi.titleText.Snapshot(TitleText::Clock::now());
    }

    GameSession::ScreenAnimation GameSession::TakeScreenAnimation() {
        return std::exchange(worldState.screenAnimation, ScreenAnimation{});
    }

    bool GameSession::TakeCreditsRequest() {
        return std::exchange(worldState.creditsRequested, false);
    }

    int GameSession::OwnPermission() const {
        const auto it = serverUi.permByUid.find(motionState.uniqueId);
        return it == serverUi.permByUid.end() ? -1 : it->second;
    }

    bool GameSession::TakeFormClosed() {
        return std::exchange(serverUi.formClosed, false);
    }

    GameSession::ScoreboardView GameSession::Scoreboard() const {
        return *ScoreboardSnapshot();
    }

    bool GameSession::TakeBook(book::Document& out) {
        if (!serverUi.openBook || !serverUi.openBook->pending ||
            serverUi.openBook->world != worldState.Serial())
            return false;
        serverUi.openBook->pending = false;
        out = serverUi.openBook->original;
        if (out.pages.empty())
            out.pages.emplace_back();
        return true;
    }

    bool GameSession::BookOpen(uint64_t token) const {
        return serverUi.openBook && serverUi.openBook->original.token == token &&
               serverUi.openBook->world == worldState.Serial();
    }

    void GameSession::CancelBook(uint64_t token) {
        if (serverUi.openBook && serverUi.openBook->original.token == token)
            serverUi.openBook.reset();
    }

    bool GameSession::RunBookCommand(uint64_t token, size_t page, size_t action) {
        std::string command;
        if (!serverUi.openBook || serverUi.openBook->original.token != token ||
            serverUi.openBook->world != worldState.Serial() ||
            page >= serverUi.openBook->original.pages.size() || serverUi.openBook->original.editable ||
            action >= serverUi.openBook->original.pages[page].actions.size())
            return false;
        command = serverUi.openBook->original.pages[page].actions[action].value;
        return command.starts_with("java:run:") && SendChat(command.substr(9));
    }

    bool GameSession::OpenHeldBook() {
        if (GameType() == 6 || Cancelled())
            return false;
        OpenBookState state;
        state.world = worldState.Serial();
        state.slot = std::clamp(inventory.selected, 0, 8);
        const auto held = ReadHeldBook(state);
        if (held != HeldBook::Readable)
            return held == HeldBook::Unreadable;
        // Keep oversized or legacy server books readable, but do not let an
        // editor truncate them to its writable-page limit.
        if (state.original.pages.size() > book::kMaxPages)
            state.original.editable = false;
        if (state.world != worldState.Serial())
            return true;
        if (serverUi.openBook && !serverUi.openBook->pending && serverUi.openBook->original.editable)
            return true;
        state.original.token = ++serverUi.bookSerial;
        serverUi.openBook = std::move(state);
        return true;
    }

    bool GameSession::FinishBook(const book::Document& document, bool sign) {
        OpenBookState state;
        if (!serverUi.openBook || serverUi.openBook->world != worldState.Serial() ||
            serverUi.openBook->original.token != document.token ||
            !book::ValidEdit(serverUi.openBook->original, document, sign))
            return false;
        state = *serverUi.openBook;
        if (state.slot != inventory.selected || state.world != worldState.Serial())
            return false;
        if (!HoldsBook(state))
            return false;
        auto desired = document.pages;
        book::TrimNewBlankPages(desired, state.original.pages.size());
        if (sign && desired.empty())
            desired.emplace_back();
        const bool ok = SendBook(state, document, std::move(desired), sign);
        // Even a partially sent Bedrock edit sequence must not be replayed on
        // retry against an unknown server page list. Reopen the authoritative book.
        CancelBook(document.token);
        if (!ok)
            Log("book", "book update failed; reopen the item to synchronize");
        return ok;
    }
}
