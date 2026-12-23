#pragma once
#include "protocol/Types.hpp"

namespace perlin::bedrock {
    class GameSession;

    class Handlers {
    public:
        static void Bind(GameSession& game);

    private:
        static void BindWorldState(GameSession& game);
        static void BindLevel(GameSession& game);
        static void BindLocalPlayer(GameSession& game);
        static void BindEntityLifecycle(GameSession& game);
        static void BindEntityState(GameSession& game);
        static void ApplyEntityLink(GameSession& game, const proto::Link& link);
        static void BindPlayerRule(GameSession& game);
        static void BindServerUi(GameSession& game);
        static void BindWorldExtra(GameSession& game);
        static void BindProtocolExtras(GameSession& game);
        static void BindIgnored(GameSession& game);
        static void BindInventory(GameSession& game);
        static void BindContainer(GameSession& game);
        static void BindEquipment(GameSession& game);
        static void BindHud(GameSession& game);
    };
}
