#pragma once
#include "client/systems/actor/Emote.hpp"
#include "client/systems/multiplayer/session/PlayerActions.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "protocol/Packets.hpp"

#include <array>
#include <cstdint>
#include <utility>

namespace perlin::bedrock {
    class GameSession;

    class Interactions final : public perlin::session::PlayerActions {
    public:
        explicit Interactions(GameSession& game);
        bool PredictPlace(int x, int y, int z, int32_t heldRuntimeId);
        bool PredictBridgePlace(int x, int y, int z, int32_t heldRuntimeId, int face, const float click[3]);
        // How the held block turns when it is placed there, 0 when that is up to the server.
        uint16_t PlacedState(int32_t heldRuntimeId, int face, const float click[3]) const;
        // The game waits for the server to show the charge; showing it at once keeps the next click correct.
        bool PredictAnchorCharge(int x, int y, int z);
        // A door, a trapdoor or a fence gate moves at the click, before the server answers.
        bool PredictSwing(int x, int y, int z);
        void EndItemUseOn() override;
        bool PredictPlaceState(int x, int y, int z, int32_t runtimeId, bool resolved);
        // False when the server sent this block before it could have seen the newest prediction there.
        bool ConfirmPlace(int x, int y, int z, int32_t runtimeId);
        // The water that the server puts around a block.
        void ReceiveLiquid(int x, int y, int z, uint16_t id);
        void ExpirePredictions();
        void NoteUnknownBlock(int32_t networkId);
        bool SendPredictionSync();
        bool SendPlayerAction(uint32_t action, int x, int y, int z, int face);
        void QueueMotion(perlin::session::ServerMotion motion);
        // Tells the server what the player holds, when that is not what it heard last.
        bool ReportEquipment();
        // The player that StartGame creates has not told the server anything yet.
        void ForgetReports() {
            reported = {};
        }

        bool SendMove(const movement::MoveInput& input) override;
        bool SendSwingArm(const char* source) override;
        void SendEmote(emotes::Id id);
        bool SendBreakAction(uint32_t action, int bx, int by, int bz, int face) override;
        bool RequestRespawn() override;
        bool StopSleeping() override;
        bool SendUseItemOnBlock(int bx, int by, int bz, int face, const float click[3], const float eye[3],
                                int use, const int dest[3], bool repeat) override;
        bool SendUseItemInAir(const float eye[3], bool held) override;
        bool SendSpearAttack(const float eye[3], const float aimPoint[3]) override;
        bool SendReleaseItem(const float eye[3]) override;
        bool SendAttackEntity(uint64_t targetRuntimeId, const float eye[3], const float click[3]) override;
        bool SendInteractEntity(uint64_t targetRuntimeId, const float eye[3], const float click[3]) override;
        bool SendLeaveVehicle() override;
        bool SendPickBlock(int bx, int by, int bz) override;
        bool SendPickEntity(uint64_t runtimeId) override;
        void PointAt(uint64_t runtimeId, const std::array<float, 3>& point) override;
        bool SendCreditsFinished() override;
        bool DropSelected(int count) override;

    private:
        struct Pointed {
            uint64_t entity = 0;
            std::array<float, 3> point{};
        };
        struct Reports {
            uint64_t entity = 0;
            std::pair<int16_t, uint32_t> item{};
            int slot = 0;
            proto::ItemV4 held, offhand;
        };

        void ReportPointedEntity();
        bool SendEquipment(const proto::ItemV4& item, uint8_t slot, uint8_t selected, proto::WindowID window);
        bool ShowPrediction(int x, int y, int z, uint16_t id, uint16_t previous, uint64_t generation);
        void TickPredictionSync();
        int SwingTicks() const;
        void SendBreakTransaction(int x, int y, int z, int face);
        GameSession& game;
        Pointed pointed;
        Reports reported;
        // Set while a predicted block may still wait for its answer.
        bool predicting = false;
    };
}
