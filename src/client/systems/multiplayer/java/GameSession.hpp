#pragma once
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/java/Session.hpp"
#include "client/systems/multiplayer/java/shared/InventoryActions.hpp"
#include "client/systems/multiplayer/java/shared/PlayState.hpp"
#include "client/systems/multiplayer/java/shared/PlayerActions.hpp"
#include "client/systems/multiplayer/java/shared/Screens.hpp"
#include "client/systems/multiplayer/java/shared/WorldActions.hpp"
#include "client/systems/multiplayer/java/shared/packets/PlayPackets.hpp"

namespace perlin {
    struct MovementProtocolTestAccess;
}

namespace perlin::java {
    class GameSession final : public perlin::GameSession {
        friend struct PlayState;
        friend class WorldActions;
        friend class InventoryActions;
        friend class PlayerActions;
        friend class Screens;
        friend class PlayPackets;
        friend struct perlin::MovementProtocolTestAccess;

    public:
        explicit GameSession(Version version);
        GameSession(Version version, BlockPalette& palette);
        ~GameSession() override;

        PlayerActions javaPlayer{*this};
        InventoryActions javaInventory{*this};
        Screens javaScreens{*this};
        WorldActions javaWorld{*this};

        [[nodiscard]] SessionEdition gameEdition() const noexcept override {
            return SessionEdition::Java;
        }
        perlin::session::PlayerActions& Actions() override;
        perlin::session::InventoryActions& Inventory() override;

        bool Connect(const std::string& host, uint16_t port) override;
        void Update() override;
        void Disconnect() override;
        std::string ServerBrand() const override;

        bool ColumnSettled(int cx, int cz) const override;
        void RequestChunkRadiusNow() override;
        std::optional<std::array<double, 4>> WorldBorder() const override;
        bool PlayerInWorld() const override;
        uint64_t WatchedActor() const override;

        std::vector<perlin::session::RecipeEntry> GetRecipes(int side) const override;
        bool HeldItemUseOnCooldown() const override;
        int HeldItemEnchantLevel(int id) const override;

        bool SendChat(const std::string& message) override;
        bool SendCommand(const std::string& command) override;
        bool RequestCompletion(const std::string& text) override;
        std::optional<Completion> TakeCompletion() override;
        bool SendScriptMessage(const std::string& id, const std::string& data) override;
        bool SendSignText(int x, int y, int z, bool front, const std::string& text) override;
        std::vector<perlin::session::BossBar> BossBars() const override;

        void BeginReplay(const std::string& name, const std::string& uuid, uint64_t localRuntimeId);
        void InjectClientPacket(uint32_t id, const std::vector<uint8_t>& body) override;

    private:
        void HandleInjected(uint32_t id, const std::vector<uint8_t>& body) override;
        HeldBook ReadHeldBook(OpenBookState& book) const override;
        bool HoldsBook(const OpenBookState& book) const override;
        bool SendBook(const OpenBookState& book, const book::Document& document,
                      std::vector<book::Page> pages, bool sign) override;
        bool AnswerForm(uint32_t id, const std::string* data, bool busy) override;
        perlin::session::ScoreboardView ReadScoreboard() const override;

        std::unique_ptr<session::Session> javaSession;
        PlayState javaPlay{*this};
        PlayPackets javaPackets{*this};
    };

    // For code that only runs in a Java session.
    inline GameSession& Of(perlin::GameSession& session) {
        assert(session.gameEdition() == SessionEdition::Java);
        return static_cast<GameSession&>(session);
    }
    inline const GameSession& Of(const perlin::GameSession& session) {
        assert(session.gameEdition() == SessionEdition::Java);
        return static_cast<const GameSession&>(session);
    }
}
