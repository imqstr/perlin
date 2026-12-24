#pragma once
#include "client/systems/actor/Emote.hpp"
#include "client/systems/multiplayer/session/PlayerActions.hpp"
#include "client/systems/multiplayer/session/Views.hpp"

namespace perlin::bedrock {
    class GameSession;

    class Interactions final : public perlin::session::PlayerActions {
    public:
        explicit Interactions(GameSession& game);
        bool PredictPlace(int x, int y, int z, int32_t heldRuntimeId);
        bool PredictBridgePlace(int x, int y, int z, int32_t heldRuntimeId, int face, const float click[3]);
        // The game waits for the server to show the charge; showing it at once keeps the next click correct.
        bool PredictAnchorCharge(int x, int y, int z);
        void EndItemUseOn() override;
        bool PredictPlaceState(int x, int y, int z, int32_t runtimeId, bool resolved);
        // False when the server sent this block before it could have seen the newest prediction there.
        bool ConfirmPlace(int x, int y, int z, int32_t runtimeId);
        void ExpirePredictions();
        void NoteUnknownBlock(int32_t networkId);
        bool SendPredictionSync();
        bool SendPlayerAction(uint32_t action, int x, int y, int z, int face);
        void QueueMotion(perlin::session::ServerMotion motion);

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
        bool SendCreditsFinished() override;
        bool DropSelected(int count) override;

    private:
        bool ShowPrediction(int x, int y, int z, uint16_t id, uint16_t previous, uint64_t generation);
        void TickPredictionSync();
        int SwingTicks() const;
        void SendBreakTransaction(int x, int y, int z, int face);
        GameSession& game;
    };
}
