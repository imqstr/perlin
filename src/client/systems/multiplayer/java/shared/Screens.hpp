#pragma once

#include <atomic>
#include "network/java/1.20.1/Java1201Play.hpp"
#include "network/java/1.20.1/Java1201Pack.hpp"
#include <map>
#include <memory>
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
        void PackApplied(bool loaded);
        // The pack this session uses, for a recording, and how a replay brings that pack back.
        std::string PackPath() const;
        void ProvidePack(const std::string& path);
        void CancelPack();
        bool RequestStatistics();
        void MenuButton(uint8_t window, int button, std::string_view choice);
        void SetOffersLocked(std::vector<java::Trade> offers);
        std::vector<perlin::session::ItemStackInfo> RecipePreview(size_t cycle);
        void SetRecipeBookOpen(bool open);
        std::shared_ptr<const java::v763::AdvancementTree> AdvancementTree1201();
        void SetAdvancementsOpen(bool open, const std::string& tab = {});
        bool RequestCompletion(const std::string& text);
        std::optional<std::pair<std::string, std::vector<std::string>>> TakeCompletion();
        void WindowOpenedLocked();
        void WindowChangedLocked(bool serverResult = false);
        bool HandleCustomPayload(const std::string& channel, java::Reader& in);
        void OfferResourcePack(const std::string& url, const std::string& hash, bool required = false,
                               const std::string& prompt = {});
        bool HandleLocalForm(uint32_t id, const std::string* data);
        bool CanFetchLegacyPack(const std::string& url, const std::string& hash);
        bool CanFetchPack1201(const std::string& url, const std::string& hash);
        void DownloadLegacyPack(const std::string& url, const std::string& hash);
        void DownloadPack1201(const std::string& url, const std::string& hash);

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
            bool required = false;
            uint64_t packSerial = 0;
        };
        std::map<uint32_t, LocalForm> forms;
        uint32_t formSerial = 0;
        struct PackJob {
            std::string path, hash;
            bool valid = true;
            bool taken = false;
            // The download thread sets done and reads cancel.
            std::atomic<bool> done{false}, cancel{false};
        };
        uint64_t packSerial = 0;
        std::string packPath;
        std::shared_ptr<PackJob> packJob;

        friend class perlin::GameSession;
        explicit Screens(GameSession& game);
        void SendAnvilNameLocked();
        std::string DisplayName(const java::Slot& s) const;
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
        static std::string PackDir();
        static void Fetch1201Pack(std::shared_ptr<PackJob> job, std::string url, std::string username,
                                  std::string uuid);
        void SendPackStatus(const std::string& hash, java::v763::PackStatus status);

        GameSession& game;
    };
}
