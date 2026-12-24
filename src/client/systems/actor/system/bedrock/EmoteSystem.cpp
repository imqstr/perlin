#include "client/systems/actor/system/bedrock/EmoteSystem.hpp"

namespace perlin::entity {
    void stopEmotesOnMovement(Query<ReadWrite<Emoting>, Read<Transform>, Read<PreviousTransform>> actors) {
        for (const auto [actor, emoting, transform, previous] : actors.each()) {
            emoting.emote.Move(transform.pos - previous.prevPos, SimClock::Now());
        }
    }
}
