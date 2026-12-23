#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <utility>

namespace perlin {
    std::vector<session::BossBar> GameSession::BossBars() const {
        return ServerUi().bossBars;
    }

    std::shared_ptr<const session::ScoreboardView> GameSession::ScoreboardSnapshot() const {
        return ServerUi().scoreboardCache.Get([this] {
            return ReadScoreboard();
        });
    }

    bool GameSession::SendFormResponse(uint32_t id, const std::string* data, bool busy) {
        if (!session::ServerUiState::IsSignForm(id))
            return AnswerForm(id, data, busy);
        const auto request = ServerUi().TakeSignForm(id);
        if (!request || !data)
            return request.has_value();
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
        return SendSignText(request->x, request->y, request->z, request->front, text);
    }

    GameSession::ScreenAnimation GameSession::TakeScreenAnimation() {
        return std::exchange(worldState.screenAnimation, ScreenAnimation{});
    }

    bool GameSession::TakeCreditsRequest() {
        return std::exchange(worldState.creditsRequested, false);
    }

    bool GameSession::RunBookCommand(uint64_t token, size_t page, size_t action) {
        if (!ServerUi().BookOpen(token, worldState.Serial()))
            return false;
        const auto& book = ServerUi().openBook->original;
        if (page >= book.pages.size() || book.editable || action >= book.pages[page].actions.size())
            return false;
        const std::string command = book.pages[page].actions[action].value;
        return command.starts_with("java:run:") && SendChat(command.substr(9));
    }

    bool GameSession::OpenHeldBook() {
        if (GameType() == 6 || Connection().Cancelled())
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
        auto& ui = ServerUi();
        if (ui.openBook && !ui.openBook->pending && ui.openBook->original.editable)
            return true;
        state.original.token = ++ui.bookSerial;
        ui.openBook = std::move(state);
        return true;
    }

    bool GameSession::FinishBook(const book::Document& document, bool sign) {
        if (!ServerUi().BookOpen(document.token, worldState.Serial()) ||
            !book::ValidEdit(ServerUi().openBook->original, document, sign))
            return false;
        const OpenBookState state = *ServerUi().openBook;
        if (state.slot != inventory.selected)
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
        ServerUi().CancelBook(document.token);
        if (!ok)
            Log("book", "book update failed; reopen the item to synchronize");
        return ok;
    }
}
