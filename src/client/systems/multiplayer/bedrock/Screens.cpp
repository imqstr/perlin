#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace perlin {
    using namespace proto;

    namespace {
        void PutVarint(std::vector<uint8_t>& o, uint32_t v) {
            while (v >= 0x80) {
                o.push_back(static_cast<uint8_t>(v | 0x80));
                v >>= 7;
            }
            o.push_back(static_cast<uint8_t>(v));
        }

        void PutName(std::vector<uint8_t>& o, uint8_t type, const std::string& name) {
            o.push_back(type);
            PutVarint(o, static_cast<uint32_t>(name.size()));
            o.insert(o.end(), name.begin(), name.end());
        }

        void PutString(std::vector<uint8_t>& o, const std::string& k, const std::string& v) {
            PutName(o, 8, k);
            PutVarint(o, static_cast<uint32_t>(v.size()));
            o.insert(o.end(), v.begin(), v.end());
        }

        void PutInt(std::vector<uint8_t>& o, const std::string& k, int32_t v) {
            PutName(o, 3, k);
            PutVarint(o, (static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31));
        }

        void PutByte(std::vector<uint8_t>& o, const std::string& k, uint8_t v) {
            PutName(o, 1, k);
            o.push_back(v);
        }

        std::vector<uint8_t> SignNbt(int x, int y, int z, bool front, const std::string& text,
                                     const BlockEntity* old) {
            std::vector<uint8_t> o;
            PutName(o, 10, "");
            PutString(o, "id", "Sign");
            PutInt(o, "x", x);
            PutInt(o, "y", y);
            PutInt(o, "z", z);
            PutByte(o, "isMovable", 1);
            PutByte(o, "IsWaxed", 0);
            auto face = [&](const char* key, const std::string& t, uint32_t color, bool glow) {
                PutName(o, 10, key);
                PutString(o, "Text", t);
                PutInt(o, "SignTextColor", static_cast<int32_t>(color));
                PutByte(o, "IgnoreLighting", glow ? 1 : 0);
                PutByte(o, "HideGlowOutline", 0);
                PutString(o, "TextOwner", "");
                PutByte(o, "PersistFormatting", 1);
                o.push_back(0);
            };
            const SignFace empty;
            const SignFace& f = old ? old->front : empty;
            const SignFace& b = old ? old->back : empty;
            if (front) {
                face("FrontText", text, f.color, f.glow);
                face("BackText", b.text, b.color, b.glow);
            } else {
                face("FrontText", f.text, f.color, f.glow);
                face("BackText", text, b.color, b.glow);
            }
            o.push_back(0);
            return o;
        }
    }

    bool bedrock::GameSession::SendDduiUpdate(const ui::DduiScreen& screen, const std::string& path,
                                              const json::Value& value) {
        // Older protocols name the store, property and path separately; their
        // data store packets do not carry over to the variable form.
        if (Connection().Protocol() > 0 && Connection().Protocol() < kBedrockProtocol)
            return false;
        const std::string store = screen.StoreName();
        ServerboundDataStorePacket p;
        p.variableName = ui::DduiState::VariableName(store, path);
        if (value.IsBool()) {
            p.value.dataType = DataStoreValueDataType::Bool;
            p.value.data = value.BoolOr();
        } else if (value.IsNumber() && std::isfinite(value.NumberOr())) {
            p.value.dataType = DataStoreValueDataType::Double;
            p.value.data = value.NumberOr();
        } else if (value.IsString()) {
            p.value.dataType = DataStoreValueDataType::String;
            p.value.data = value.StringOrEmpty();
        } else
            return false;
        if (!ServerUi().openDdui.contains(screen.formId))
            return false;
        const auto next = ServerUi().dduiState.NextVariable(store, path, value);
        if (!next)
            return false;
        p.updateCount = *next;
        if (!Send(p))
            return false;
        ServerUi().dduiState.SetVariable(p.variableName, p.updateCount, value);
        return true;
    }

    bool bedrock::GameSession::CloseDduiScreen(uint32_t id, const std::string& reason) {
        if (!ServerUi().openDdui.erase(id))
            return false;
        std::erase_if(ServerUi().pendingDdui, [&](const auto& s) {
            return s.formId == id;
        });
        ServerboundDataDrivenScreenClosedPacket p;
        p.formId = id;
        p.closeReason = reason;
        return Send(p);
    }

    bool bedrock::GameSession::AnswerForm(uint32_t id, const std::string* data, bool busy) {
        proto::ModalFormResponsePacket p;
        p.formId = id;
        if (data) {
            p.hasResponseData = true;
            p.data = *data;
            p.hasCancelReason = false;
        } else {
            p.hasResponseData = false;
            p.hasCancelReason = true;
            p.cancelReason = busy ? proto::ModalFormResponsePacketCancelReason::Busy
                                  : proto::ModalFormResponsePacketCancelReason::Closed;
        }
        return Send(p);
    }

    session::ScoreboardView bedrock::GameSession::ReadScoreboard() const {
        return ServerUi().RankScores(ServerUi().sidebarObjective, session::ScoreTieBreak::EntryId);
    }

    bool bedrock::GameSession::SendSignText(int x, int y, int z, bool front, const std::string& text) {
        const BlockEntity* old = nullptr;
        BlockEntity copy;
        if (BlockEntities().Get(x, y, z, copy)) {
            old = &copy;
        }
        proto::BlockEntityDataPacket p;
        p.position = {x, y, z};
        p.nbt.bytes = SignNbt(x, y, z, front, text, old);
        return Send(p);
    }

    void bedrock::GameSession::RequestMapIfMissing(int64_t id) {
        const auto map = ServerUi().maps.find(id);
        if (map != ServerUi().maps.end() && !map->second.pixels.empty())
            return;
        const auto now = std::chrono::steady_clock::now();
        auto& nextRequest = ServerUi().mapRequests[id];
        if (now < nextRequest)
            return;
        nextRequest = now + std::chrono::seconds(1);
        Send(proto::MapInfoRequestPacket{id, {}});
    }

    void bedrock::GameSession::OpenLectern(const ContainerOpenPacket& packet) {
        ClearLectern();
        lectern = LecternWindow{packet.windowId,
                                {packet.coordinates.x, packet.coordinates.y, packet.coordinates.z},
                                World().Serial()};
        RefreshLectern();
    }

    void bedrock::GameSession::RefreshLectern() {
        if (!lectern)
            return;
        if (lectern->world != World().Serial()) {
            ClearLectern();
            return;
        }
        // Chunk workers publish block entities. Read the snapshot on the session
        // thread so book input and server updates share the same owner.
        const auto& position = lectern->position;
        if (!BlockEntities().ReadChangedNbt(position.x, position.y, position.z, lectern->nbt))
            return;
        if (lectern->nbt.empty()) {
            ClearLectern();
            return;
        }
        json::Value nbt;
        std::string error;
        if (json::Value::Parse(lectern->nbt, nbt, error))
            ReadLectern(nbt);
    }

    void bedrock::GameSession::ReadLectern(const json::Value& nbt) {
        if (!lectern || lectern->world != World().Serial())
            return;
        const auto* id = nbt.Find("id");
        if (id && id->StringOrEmpty() != "Lectern" && id->StringOrEmpty() != "minecraft:lectern")
            return;
        if (const auto* hasBook = nbt.Find("hasBook");
            hasBook && hasBook->NumberOr(0) == 0 && !hasBook->BoolOr(false)) {
            if (lectern->token != 0)
                ClearLectern();
            return;
        }
        if (lectern->token != 0)
            return;

        const auto* item = nbt.Find("book");
        const auto* name = item ? item->Find("Name") : nullptr;
        if (!name || (name->StringOrEmpty() != "minecraft:written_book" &&
                      name->StringOrEmpty() != "minecraft:writable_book"))
            return;

        OpenBookState state;
        state.world = lectern->world;
        state.original.edition = book::Edition::Bedrock;
        if (const auto* tag = item->Find("tag")) {
            if (const auto* title = tag->Find("title"))
                state.original.title = title->StringOrEmpty();
            if (const auto* author = tag->Find("author"))
                state.original.author = author->StringOrEmpty();
            if (const auto* pages = tag->Find("pages")) {
                for (const auto& entry : pages->ArrayOrEmpty()) {
                    auto& page = state.original.pages.emplace_back();
                    page.text = entry.StringOrEmpty();
                    if (const auto* text = entry.Find("text"))
                        page.text = text->StringOrEmpty();
                    if (const auto* photo = entry.Find("photoName"))
                        page.photo = photo->StringOrEmpty();
                }
            }
        }
        if (state.original.pages.empty())
            state.original.pages.emplace_back();
        lectern->pageCount = state.original.pages.size();
        if (const auto* page = nbt.Find("page")) {
            // The lectern numbers two-page spreads, even on a narrow client.
            const size_t lastSpread = (lectern->pageCount - 1) / 2;
            lectern->spread =
                static_cast<size_t>(std::clamp(page->NumberOr(0), 0.0, static_cast<double>(lastSpread)));
        }
        auto& ui = ServerUi();
        lectern->token = state.original.token = ++ui.bookSerial;
        ui.openBook = std::move(state);
    }

    void bedrock::GameSession::ClearLectern() {
        if (lectern) {
            ServerUi().CancelBook(lectern->token);
            lectern.reset();
        }
    }

    void bedrock::GameSession::CloseBook(uint64_t token) {
        if (!lectern || lectern->token != token) {
            perlin::GameSession::CloseBook(token);
            return;
        }
        // Bedrock signals dismissal by sending the current spread again.
        if (ServerUi().BookOpen(token, World().Serial()))
            SendLecternPage(lectern->spread);
        ClearLectern();
    }

    size_t bedrock::GameSession::InitialBookPage(uint64_t token) const {
        return lectern && lectern->token == token && ServerUi().BookOpen(token, World().Serial())
                   ? lectern->spread * 2
                   : 0;
    }

    void bedrock::GameSession::TurnBookPage(uint64_t token, size_t page) {
        if (!lectern || lectern->token != token || !ServerUi().BookOpen(token, World().Serial()) ||
            page >= lectern->pageCount)
            return;
        const size_t spread = page / 2;
        if (spread != lectern->spread && SendLecternPage(spread))
            lectern->spread = spread;
    }

    bool bedrock::GameSession::SendLecternPage(size_t spread) {
        if (spread > UINT8_MAX)
            return false;
        const auto& position = lectern->position;
        return Send(LecternUpdatePacket{static_cast<uint8_t>(spread),
                                        static_cast<uint8_t>(std::min<size_t>(lectern->pageCount, UINT8_MAX)),
                                        {position.x, position.y, position.z}});
    }

    GameSession::HeldBook bedrock::GameSession::ReadHeldBook(OpenBookState& book) const {
        book.original.edition = perlin::book::Edition::Bedrock;
        if (Carried().useOffhand)
            return HeldBook::None;
        const auto& info = Carried().inventory.hotbar[book.slot];
        if (info.Empty() || (info.name != "minecraft:writable_book" && info.name != "minecraft:written_book"))
            return HeldBook::None;
        book.original.editable = info.name == "minecraft:writable_book";
        book.revision = inventoryState.itemSlotRevisions[book.slot];
        book.epoch = inventoryState.itemStateRevision;
        if (const auto* bytes = bedrock::actions::NbtOf(inventoryState.inventoryRaw[book.slot])) {
            auto nbt = ParseItemNbt(*bytes, true);
            if (!nbt.ok) {
                Log("book", "invalid book item NBT");
                return HeldBook::Unreadable;
            }
            book.original.pages = std::move(nbt.bookPages);
            book.original.title = std::move(nbt.bookTitle);
            book.original.author = std::move(nbt.bookAuthor);
        }
        return HeldBook::Readable;
    }

    bool bedrock::GameSession::HoldsBook(const OpenBookState& open) const {
        return open.epoch == inventoryState.itemStateRevision &&
               open.revision == inventoryState.itemSlotRevisions[open.slot] &&
               Carried().inventory.hotbar[open.slot].name == "minecraft:writable_book";
    }

    bool bedrock::GameSession::SendBook(const OpenBookState& open, const book::Document& document,
                                        std::vector<book::Page> pages, bool sign) {
        for (const auto& edit : book::PlanEdits(open.original.pages, pages)) {
            proto::BookEditPacket packet;
            packet.inventorySlot = open.slot;
            packet.pageNumber = static_cast<int32_t>(edit.index);
            packet.page1 = packet.pageNumber;
            packet.page2 = static_cast<int32_t>(edit.other);
            packet.text = edit.page.text;
            packet.photoName = edit.page.photo;
            using Type = proto::BookEditPacketType;
            switch (edit.kind) {
            case book::EditKind::Replace:
                packet.type = Type::ReplacePage;
                break;
            case book::EditKind::Add:
                packet.type = Type::AddPage;
                break;
            case book::EditKind::Delete:
                packet.type = Type::DeletePage;
                break;
            case book::EditKind::Swap:
                packet.type = Type::SwapPages;
                break;
            }
            if (open.world != World().Serial() || !Send(packet)) {
                return false;
            }
        }
        if (!sign)
            return true;

        proto::BookEditPacket packet;
        packet.inventorySlot = open.slot;
        packet.type = proto::BookEditPacketType::Sign;
        packet.title = document.title;
        packet.author = Connection().playerName;
        packet.xuid = Connection().onlineCreds.xuid;
        return open.world == World().Serial() && Send(packet);
    }
}
