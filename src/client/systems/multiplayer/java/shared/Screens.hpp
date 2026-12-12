#pragma once

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

#include "client/systems/multiplayer/session/Views.hpp"
#include "network/java/1.12.2/Java1122Extras.hpp"
#include "network/java/JavaWindows.hpp"

namespace perlin {
    class GameSession;
}

namespace perlin::java {
    class Screens {
    public:
        java::v1122::AdvancementState Advancements() const;
        bool SelectAdvancementTab(const std::optional<std::string>& tab);
        bool SetRecipeBookSettings(bool open, bool filter);
        bool MarkRecipeShown(uint32_t recipe);
        bool RequestRecipe(uint8_t window, uint32_t recipe, bool all);
        perlin::session::JavaScreenView Snapshot() const;
        void Enchant(int option);
        void SetAnvilFocus(bool focused);
        void EditAnvilName(const std::string& text);
        void SelectBeaconEffect(int id);
        void ConfirmBeacon();
        void CancelBeacon();
        void ChangeTrade(int delta);
        std::vector<perlin::session::ItemStackInfo> CreativeItems(int tab);
        perlin::session::ItemStackInfo CreativeIcon(int tab);
        void OpenCreative();
        void ClickCreative(int tab, int target, int index, int button, int clickType);
        void DragCreative(int tab, const std::vector<int>& slots, int button);
        void OpenCommandBlock(int x, int y, int z);
        void OpenCommandMinecart(uint64_t eid);
        void OpenSpectatorMenu();
        void RunChatCommand(std::string_view command);
        bool TakeDownloadedPack(std::string& path);
        void PackApplied();
        bool RequestCompletion(const std::string& text);
        std::optional<std::pair<std::string, std::vector<std::string>>> TakeCompletion();
        void WindowOpenedLocked();
        void WindowChangedLocked(bool serverResult = false);
        bool HandleCustomPayload(const std::string& channel, java::Reader& in);
        void OfferResourcePack(const std::string& url, const std::string& hash);
        bool HandleLocalForm(uint32_t id, const std::string* data);

    private:
        java::AnvilName anvil;
        std::vector<java::Trade> trades;
        int tradeIndex = 0, tradeUsed = -1;
        std::array<java::Slot, 2> windowSeen{};
        bool beaconBuilt = false;
        std::pair<int, int> creativeDrag{0, 0};
        std::vector<int> creativeDragSlots;
        struct LocalForm {
            enum class Kind {
                Command,
                SpectatorRoot,
                SpectatorPlayers,
                SpectatorTeams,
                PackPrompt
            } kind = Kind::Command;
            std::vector<std::string> actions;
            java::CommandBlockEdit command;
        };
        std::map<uint32_t, LocalForm> forms;
        uint32_t formSerial = 0;
        struct PackJob {
            std::string path, hash;
            std::atomic<bool> done{false}, taken{false}, cancel{false};
        };
        std::mutex packMutex;
        std::shared_ptr<PackJob> packJob;

        friend class perlin::GameSession;
        explicit Screens(GameSession& game);
        void SendAnvilNameLocked();
        std::string DisplayName(const java::Slot& s) const;
        std::string ItemName(const java::Slot& s) const;
        const std::vector<java::Slot>& CreativeStacks(int tab);
        java::Slot CatalogSlot(int index);
        void SyncCreativeLocked();
        bool SendCreativeSlotRaw(int slot, const java::Slot& item);
        void DropCreativeLocked(const java::Slot& stack);
        uint32_t PushFormLocked(LocalForm form, const std::string& json);
        void ShowCommandBlock(java::CommandBlockEdit edit);
        void SpectatorPlayers(const std::vector<std::string>& names);
        void SpectatorTeams();
        void DownloadPack(const std::string& url, const std::string& hash);

        GameSession& game;
    };
}
