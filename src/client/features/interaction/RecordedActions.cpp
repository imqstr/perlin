#include "client/features/interaction/PlayerInteraction.hpp"
#include "protocol/Packets.hpp"

#include <algorithm>

namespace perlin::interaction {
    namespace {
        LocalCrack CrackOf(const Mining& mining, bool java) {
            // Java shows the first crack one tenth later.
            const int stage = static_cast<int>(mining.progress * 10.0f) - (java ? 1 : 0);
            return {java ? stage >= 0 : mining.progress > 0.0f,
                    mining.x,
                    mining.y,
                    mining.z,
                    std::clamp(stage, 0, 9),
                    std::clamp(mining.progress, 0.0f, 1.0f)};
        }
    }

    // Repeats what the hands of the player who recorded the replay did. A seek only brings the held slot
    // and the block being mined up to date, without the swings and sounds on the way.
    void Player::PlayRecordedActions(GameSession& live) {
        if (recordedSession != &live) {
            recordedSession = &live;
            recorded = {};
        }
        const bool java = live.gameEdition() == SessionEdition::Java;
        using Event = GameSession::ReplayClientEvent;
        std::vector<Event> events;
        live.TakeReplayClientEvents(events);
        for (const Event& event : events) {
            if (event.kind == Event::Kind::Hotbar)
                live.ReplaySelectSlot(event.slot);
            else if (event.kind == Event::Kind::BlockAction)
                PlayRecordedBlockAction(live, event);
            else if (view.seeking)
                continue;
            else if (!event.offhand)
                SwingHand();
            else {
                handRenderer.SwingOffhand();
                if (!java)
                    selfSwing++;
            }
        }
        // Java only reports the start and the end of a break, so its ticks follow the playback.
        if (java && recorded.breaking && !view.seeking) {
            constexpr double tickSeconds = 0.05;
            recorded.breakClock += view.playedSeconds;
            for (; recorded.breaking && recorded.breakClock >= tickSeconds;
                 recorded.breakClock -= tickSeconds)
                TickRecordedMining(live);
        }
        localCrack = recorded.breaking ? CrackOf(recorded, java) : LocalCrack{};
    }

    void Player::PlayRecordedBlockAction(GameSession& live, const GameSession::ReplayClientEvent& event) {
        const bool java = live.gameEdition() == SessionEdition::Java;
        const bool same =
            recorded.breaking && event.x == recorded.x && event.y == recorded.y && event.z == recorded.z;
        const auto start = [&] {
            recorded = {};
            recorded.breaking = true;
            recorded.x = event.x;
            recorded.y = event.y;
            recorded.z = event.z;
            recorded.face = event.face;
        };
        const auto finish = [&] {
            recorded.breaking = false;
            if (view.seeking)
                return;
            if (!java)
                SwingHand();
            ShowBlockBreak(live, event.x, event.y, event.z, BlockNameAt(live, event.x, event.y, event.z));
        };
        switch (static_cast<proto::Action>(event.action)) {
        case proto::Action::StartBreak:
            start();
            // Java says nothing more about a block that breaks at once.
            if (java && RecordedBreakStep(live) >= 1.0f)
                finish();
            break;
        case proto::Action::CrackBreak:
        case proto::Action::ContinueBreak:
            if (!same)
                start();
            TickRecordedMining(live);
            break;
        case proto::Action::PredictBreak:
        case proto::Action::StopBreak:
            if (same)
                finish();
            break;
        case proto::Action::AbortBreak:
            recorded.breaking = false;
            break;
        default:
            break;
        }
    }

    float Player::RecordedBreakStep(GameSession& live) const {
        if (SessionGameMode(live) == ui::GameMode::Creative)
            return 1.0f;
        const int x = recorded.x, y = recorded.y, z = recorded.z;
        if (live.gameEdition() == SessionEdition::Java)
            return JavaRelativeHardness(live, x, y, z, live.NetLevel().GetJavaBlock(x, y, z).value_or(0));
        // A recording does not say what the player stood in. Most blocks are mined from dry ground.
        return BreakStep(live, hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)],
                         BlockNameAt(live, x, y, z), true, false);
    }

    void Player::TickRecordedMining(GameSession& live) {
        bool loaded = false;
        const uint16_t block = live.NetLevel().GetBlock(recorded.x, recorded.y, recorded.z, loaded);
        if (!loaded || block == 0) {
            recorded.breaking = false;
            return;
        }
        recorded.progress += RecordedBreakStep(live);
        if (view.seeking)
            return;
        if (live.gameEdition() == SessionEdition::Bedrock)
            SwingHand();
        HitBlock(recorded, block, blockPalette.Name(block));
    }
}
