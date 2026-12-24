#include "client/systems/actor/system/java/BoatRowingSystem.hpp"

namespace perlin::entity {
    void rowBoats(Query<ReadWrite<Rowing>, Maybe<Properties>> boats) {
        static const Properties unset;
        for (const auto [actor, rowing] : boats.each()) {
            const auto* sent = boats.find<Properties>(actor);
            const auto& props = (sent ? *sent : unset).props;
            for (const int side : {0, 1}) {
                const auto paddle = props.find(side == 0 ? "java_left_paddle" : "java_right_paddle");
                const bool pulled = paddle != props.end() && paddle->second != 0;
                rowing.javaRowing[side] = pulled ? rowing.javaRowing[side] + 0.3926991f : 0.0f;
            }
        }
    }
}
