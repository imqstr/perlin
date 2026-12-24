#pragma once
// What most systems need: every component, and the access that a system may declare.
#include "network/session/Session.hpp"
#include "world/actor/BlockShape.hpp"
#include "world/actor/Turn.hpp"
#include "world/actor/access/Body.hpp"
#include "world/actor/access/Budget.hpp"
#include "world/actor/access/Grid.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Outbox.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/combat/Combat.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/spawn/Spawner.hpp"

namespace perlin::server::actor {
    // Mobs that make their own decisions, not those that a plugin leads or switched off.
    using Thinking = Without<NoAi, MoveOrder>;
}
