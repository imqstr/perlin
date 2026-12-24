#pragma once

#include "protocol/Packets.hpp"

#include <vector>

namespace perlin::server {

    // The client looks these shapes up by name for the collision and the outline of blocks that are
    // not full cubes, so they are sent once when a player joins.
    struct VoxelBox {
        float min[3]{};
        float max[3]{};
    };

    class VoxelShapes {
    public:
        static VoxelShapes& Instance();

        size_t LoadBuiltin();
        size_t Count() const {
            return packet.nameMap.size();
        }

        const proto::VoxelShapesPacket& Packet() const {
            return packet;
        }

        // The grid form the client reads: the distinct box edges on each axis, and one bit per cell
        // telling whether the cell is solid.
        static proto::VoxelShape ToCells(const std::vector<VoxelBox>& boxes);

    private:
        proto::VoxelShapesPacket packet;
    };
}
