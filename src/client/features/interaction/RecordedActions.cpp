#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "protocol/Packets.hpp"

#include <algorithm>
#include <array>

namespace perlin::interaction {
    namespace {
        LocalCrack CrackOf(const BreakingBlock& mining, bool java) {
            // Java shows the first crack one tenth later.
            const int stage = static_cast<int>(mining.progress * 10.0f) - (java ? 1 : 0);
            return {java ? stage >= 0 : mining.progress > 0.0f,
                    mining.cell.x,
                    mining.cell.y,
                    mining.cell.z,
                    std::clamp(stage, 0, 9),
                    std::clamp(mining.progress, 0.0f, 1.0f)};
        }
    }

    // Repeats what the hands of the player who recorded the replay did. A seek only brings the held slot
    // and the block being mined up to date, without the swings and sounds on the way.
    void Player::PlayRecordedActions(GameSession& live) {
        if (recordedSession != &live) {
            recordedSession = &live;
            recorded.reset();
        }
        const bool java = live.gameEdition() == SessionEdition::Java;
        using Event = session::ReplayClientEvent;
        std::vector<Event> events;
        live.Observers().TakeReplayClientEvents(events);
        for (const Event& event : events) {
            if (event.kind == Event::Kind::Hotbar)
                live.Carried().SelectSlot(event.slot);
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
        if (java && recorded && !view.seeking) {
            recordedElapsed += view.playedSeconds;
            for (; recorded && recordedElapsed >= BreakClock::kTick; recordedElapsed -= BreakClock::kTick)
                TickRecordedMining(live);
        }
        localCrack = recorded ? CrackOf(*recorded, java) : LocalCrack{};
    }

    void Player::PlayRecordedBlockAction(GameSession& live, const session::ReplayClientEvent& event) {
        const bool java = live.gameEdition() == SessionEdition::Java;
        const glm::ivec3 cell{event.x, event.y, event.z};
        const bool same = recorded && recorded->cell == cell;
        const auto start = [&] {
            recorded = BreakingBlock{.cell = cell, .face = event.face};
            recordedElapsed = 0.0;
        };
        const auto finish = [&] {
            recorded.reset();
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
            recorded.reset();
            break;
        default:
            break;
        }
    }

    float Player::RecordedBreakStep(GameSession& live) {
        if (SessionGameMode(live) == ui::GameMode::Creative)
            return 1.0f;
        const auto [x, y, z] = std::array{recorded->cell.x, recorded->cell.y, recorded->cell.z};
        if (live.gameEdition() == SessionEdition::Java)
            return Java(live).miningStep(java::Of(live), {x, y, z});
        // A recording does not say what the player stood in. Most blocks are mined from dry ground.
        return BreakStep(live, player.Equipped().held(), BlockNameAt(live, x, y, z), true, false);
    }

    void Player::TickRecordedMining(GameSession& live) {
        bool loaded = false;
        const uint16_t block =
            live.NetLevel().GetBlock(recorded->cell.x, recorded->cell.y, recorded->cell.z, loaded);
        if (!loaded || block == 0) {
            recorded.reset();
            return;
        }
        recorded->progress += RecordedBreakStep(live);
        if (view.seeking)
            return;
        if (live.gameEdition() == SessionEdition::Bedrock)
            SwingHand();
        recorded->block = block;
        ++recorded->hits;
        HitBlock(*recorded, blockPalette.Registry().Name(block));
    }
}
