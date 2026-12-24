#include "client/systems/multiplayer/session/ServerUiState.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "util/JsonValue.hpp"

#include <limits>
#include <utility>

namespace perlin::session {
    namespace {
        constexpr uint32_t kFirstSignForm = 0xF0000000u;

        template <class T> bool takeFirst(std::deque<T>& queue, T& out) {
            if (queue.empty()) {
                return false;
            }
            out = std::move(queue.front());
            queue.pop_front();
            return true;
        }
    }

    bool ServerUiState::ScoreKey::operator<(const ScoreKey& o) const {
        return objective != o.objective ? objective < o.objective : id < o.id;
    }

    void ServerUiState::CloseForms() {
        pendingForms.clear();
        formClosed = true;
    }

    void ServerUiState::DropForms() {
        CloseForms();
        openBook.reset();
        signForms.clear();
        pendingDdui.clear();
        openDdui.clear();
        dduiState.Clear();
    }

    void ServerUiState::Reset() {
        guiData.Clear();
        openBook.reset();
        pendingDdui.clear();
        openDdui.clear();
        dduiState.Clear();
        inventoryUiOptions = {};
        furnaceUiOptions = {};
    }

    bool ServerUiState::ReadDduiScreen(const ui::DduiScreen& screen, json::Value& out,
                                       uint64_t& revision) const {
        const auto* value = dduiState.Read(screen.StoreName(), ui::DduiState::kVariableProperty);
        if (!value || !value->IsObject() || !openDdui.contains(screen.formId))
            return false;
        if (revision != dduiState.Revision())
            out = *value;
        revision = dduiState.Revision();
        return true;
    }

    bool ServerUiState::DduiScreenIsOpen(uint32_t id) const {
        return openDdui.contains(id);
    }

    GuiDataState::Flash ServerUiState::PickItemFlash() const {
        return guiData.GetFlash();
    }

    InventoryUiOptions ServerUiState::InventoryOptions() const {
        return inventoryUiOptions;
    }

    FurnaceUiOptions ServerUiState::FurnaceOptions(int type) const {
        return type >= 1 && type <= 3 ? furnaceUiOptions[static_cast<size_t>(type - 1)] : FurnaceUiOptions{};
    }

    std::vector<LocatorWaypoint> ServerUiState::LocatorWaypoints() const {
        return locatorWaypoints;
    }

    std::map<int64_t, std::optional<glm::vec3>> ServerUiState::TrackedPlayerLocations() const {
        return trackedPlayerLocations;
    }

    uint32_t ServerUiState::CommandsVersion() const {
        return commandVersion;
    }

    size_t ServerUiState::PlayerCount() const {
        return tabPlayers.size();
    }

    std::vector<ui::CommandInfo> ServerUiState::Commands() const {
        return commands;
    }

    std::vector<TabPlayer> ServerUiState::PlayerList() const {
        return tabPlayers;
    }

    std::vector<std::string> ServerUiState::PlayerNames() const {
        std::vector<std::string> out;
        out.reserve(tabPlayers.size() + chatCompletions.size());
        for (const auto& p : tabPlayers)
            out.push_back(p.name);
        out.insert(out.end(), chatCompletions.begin(), chatCompletions.end());
        return out;
    }

    std::shared_ptr<const entity::SkinData> ServerUiState::OwnSkin() const {
        return ownSkin;
    }

    uint32_t ServerUiState::HiddenHud() const {
        return hiddenHud;
    }

    CommandResult ServerUiState::LastCommandResult() const {
        return commandResult;
    }

    TitleTextState ServerUiState::CurrentTitle() const {
        return titleText.Snapshot(TitleTextState::Clock::now());
    }

    std::optional<MapView> ServerUiState::Map(int64_t id) const {
        const auto it = maps.find(id);
        if (it == maps.end())
            return std::nullopt;
        return it->second;
    }

    int ServerUiState::Permission(int64_t uniqueId) const {
        const auto it = permByUid.find(uniqueId);
        return it == permByUid.end() ? -1 : it->second;
    }

    bool ServerUiState::TakeToast(ServerToast& out) {
        return takeFirst(toasts, out);
    }

    bool ServerUiState::TakeServerForm(ServerForm& out) {
        return takeFirst(pendingForms, out);
    }

    bool ServerUiState::TakeFormClosed() {
        return std::exchange(formClosed, false);
    }

    bool ServerUiState::TakeDduiScreen(ui::DduiScreen& out) {
        return takeFirst(pendingDdui, out);
    }

    ScoreboardView ServerUiState::RankScores(const std::string& objective, ScoreTieBreak order) const {
        ScoreboardView view;
        const auto shown = objectives.find(objective);
        if (objective.empty() || shown == objectives.end())
            return view;
        view.visible = true;
        view.title = shown->second.display;
        view.descending = shown->second.sortOrder == 1;
        ScoreboardRanking ranking(view.descending, order);
        const auto& scores = scoreValues;
        auto it = scores.lower_bound({objective, (std::numeric_limits<int64_t>::min)()});
        for (; it != scores.end() && it->first.objective == objective; ++it) {
            const auto& [key, value] = *it;
            // Java hides the names that start with a hash.
            if (order != ScoreTieBreak::PlayerName || !value.name.starts_with('#'))
                ranking.consider({value.name, value.score, key.id});
        }
        view.rows.reserve(ranking.visible().size());
        for (const auto& entry : ranking.visible())
            view.rows.push_back({std::string(entry.name), entry.score, entry.id});
        return view;
    }

    bool ServerUiState::IsSignForm(uint32_t id) {
        return id >= kFirstSignForm;
    }

    std::optional<SignEditRequest> ServerUiState::TakeSignForm(uint32_t id) {
        const auto form = signForms.extract(id);
        return form ? std::optional(form.mapped()) : std::nullopt;
    }

    void ServerUiState::OpenSignForm(const BlockEntityStore& blocks, const SignEditRequest& sign) {
        BlockEntity existing;
        std::string text;
        if (blocks.Get(sign.x, sign.y, sign.z, existing))
            text = sign.front ? existing.front.text : existing.back.text;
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
        form.Set("title", json::Value(sign.front ? "Edit Sign" : "Edit Sign (Back)"));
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
        const uint32_t id = kFirstSignForm + signFormSerial++;
        signForms[id] = sign;
        pendingForms.push_back({id, form.Dump()});
        if (pendingForms.size() > 16) {
            signForms.erase(pendingForms.front().id);
            pendingForms.pop_front();
        }
    }

    bool ServerUiState::TakeBook(book::Document& out, uint64_t worldSerial) {
        if (!openBook || !openBook->pending || openBook->world != worldSerial)
            return false;
        openBook->pending = false;
        out = openBook->original;
        if (out.pages.empty())
            out.pages.emplace_back();
        return true;
    }

    bool ServerUiState::BookOpen(uint64_t token, uint64_t worldSerial) const {
        return openBook && openBook->original.token == token && openBook->world == worldSerial;
    }

    void ServerUiState::CancelBook(uint64_t token) {
        if (openBook && openBook->original.token == token)
            openBook.reset();
    }
}
