#pragma once
#include "world/actor/system/System.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <cmath>
#include <numbers>
#include <string_view>

namespace perlin::server::actor {
    namespace detail {
        // Whether the list "wheat,carrot" names what the player holds.
        inline bool tempts(std::string_view items, Session& player) {
            const ItemStack& held = player.Inventory().main[static_cast<size_t>(player.Inventory().selected)];
            const auto* item = held.Empty() ? nullptr : BlockCatalog::Instance().ItemById(held.networkId);
            if (!item) {
                return false;
            }
            const std::string_view name = std::string_view(item->name).substr(item->name.find(':') + 1);
            while (!items.empty()) {
                const size_t end = items.find(',');
                if (items.substr(0, end) == name) {
                    return true;
                }
                items = end == std::string_view::npos ? std::string_view{} : items.substr(end + 1);
            }
            return false;
        }
    }

    inline void followFood(Self<Read<TemptedBy>, Read<Position>, ReadWrite<Rotation>, Read<Age>,
                                Without<Decided, Target>, Thinking>
                               self,
                           Change<Goal> goals, Change<Patience> patience, Change<Decided> decided,
                           Shared<Level> level) {
        const auto [tempted, position, rotation, age] = *self;
        if (age.ticks % 5 != 0) {
            return;
        }
        Session* player = level->nearest(position, 10.0);
        if (!player || !detail::tempts(tempted.items, *player)) {
            return;
        }
        const double dx = player->X() - position.x, dz = player->Z() - position.z;
        if (dx * dx + dz * dz > 4.0) {
            goals.put(self, {player->X(), player->Y(), player->Z()});
        } else {
            goals.remove(self);
        }
        patience.put(self, {20});
        rotation.headYaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / std::numbers::pi);
        decided.put(self);
    }
}
