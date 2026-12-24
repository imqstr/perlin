#pragma once
#include <array>
#include <cstdint>
namespace perlin::physics::java189 {
    constexpr int BlockId(uint16_t state) {
        return state >> 4;
    }
    constexpr int Meta(uint16_t state) {
        return state & 15;
    }
    constexpr bool Stair(int id) {
        switch (id) {
        case 53:
        case 67:
        case 108:
        case 109:
        case 114:
        case 128:
        case 134:
        case 135:
        case 136:
        case 156:
        case 163:
        case 164:
        case 180:
            return true;
        default:
            return false;
        }
    }
    constexpr bool Fence(int id) {
        return id == 85 || id == 113 || (id >= 188 && id <= 192);
    }
    constexpr bool Gate(int id) {
        return id == 107 || (id >= 183 && id <= 187);
    }
    constexpr bool Door(int id) {
        return id == 64 || id == 71 || (id >= 193 && id <= 197);
    }
    constexpr bool Pane(int id) {
        return id == 101 || id == 102 || id == 160;
    }
    constexpr bool NonSolid(int id) {
        switch (id) {
        case 0:
        case 6:
        case 8:
        case 9:
        case 10:
        case 11:
        case 27:
        case 28:
        case 30:
        case 31:
        case 32:
        case 37:
        case 38:
        case 39:
        case 40:
        case 50:
        case 51:
        case 55:
        case 59:
        case 63:
        case 65:
        case 66:
        case 68:
        case 69:
        case 70:
        case 72:
        case 75:
        case 76:
        case 77:
        case 83:
        case 90:
        case 104:
        case 105:
        case 106:
        case 115:
        case 119:
        case 131:
        case 132:
        case 141:
        case 142:
        case 143:
        case 147:
        case 148:
        case 157:
        case 175:
        case 176:
        case 177:
            return true;
        default:
            return false;
        }
    }
    // Connectivity uses the legacy material/cube rules, not the modern renderer's model bounds.
    constexpr bool OpaqueCube(int id) {
        if (id <= 0 || id > 197 || NonSolid(id) || Stair(id) || Fence(id) || Gate(id) || Door(id) || Pane(id))
            return false;
        switch (id) {
        case 18:
        case 20:
        case 26:
        case 29:
        case 33:
        case 34:
        case 36:
        case 44:
        case 52:
        case 54:
        case 60:
        case 78:
        case 79:
        case 81:
        case 88:
        case 92:
        case 93:
        case 94:
        case 95:
        case 96:
        case 111:
        case 116:
        case 117:
        case 118:
        case 120:
        case 122:
        case 126:
        case 127:
        case 130:
        case 139:
        case 140:
        case 144:
        case 145:
        case 146:
        case 149:
        case 150:
        case 151:
        case 154:
        case 161:
        case 165:
        case 166:
        case 167:
        case 171:
        case 174:
        case 178:
        case 182:
            return false;
        default:
            return true;
        }
    }
    // Block.isNormalCube: opaque material, full cube, and no redstone power.
    // In particular a full collision AABB (glass, barrier, farmland) is not sufficient.
    constexpr bool NormalCube(int id) {
        // These blocks have full-cube semantics even though their render or
        // collision geometry is not an opaque cube (afh.d and arm.k).
        switch (id) {
        case 52:
        case 88:
        case 120:
        case 165:
        case 166:
        case 174:
            return true;
        case 46:
        case 89:
        case 138:
        case 152:
        case 169:
            return false;
        default:
            return OpaqueCube(id);
        }
    }
    // Material.isSolid (used by the legacy liquid-flow algorithm), not whether
    // the block happens to have a nonempty collision box.
    constexpr bool SolidMaterial(int id) {
        if (id == 0 || (id >= 8 && id <= 11))
            return false;
        switch (id) {
        case 6:
        case 27:
        case 28:
        case 31:
        case 32:
        case 37:
        case 38:
        case 39:
        case 40:
        case 50:
        case 51:
        case 55:
        case 59:
        case 65:
        case 66:
        case 69:
        case 75:
        case 76:
        case 77:
        case 78:
        case 83:
        case 90:
        case 93:
        case 94:
        case 104:
        case 105:
        case 106:
        case 111:
        case 115:
        case 119:
        case 127:
        case 131:
        case 132:
        case 140:
        case 141:
        case 142:
        case 143:
        case 144:
        case 149:
        case 150:
        case 157:
        case 171:
        case 175:
            return false;
        default:
            return true;
        }
    }
    using ConnectionRule = bool (*)(int id, int other);
    // Whether a fence, wall or pane joins another block. Fences and walls need an opaque material and a full
    // cube (Block.isFullCube), so they join slime and packed ice, but not TNT or glowstone. Panes need a full
    // block (Block.isFullBlock).
    constexpr bool Connects(int id, int other) {
        if (Pane(id)) {
            switch (other) {
            case 18:
            case 20:
            case 88:
            case 95:
            case 161:
            case 174:
                return true;
            case 138:
                return false;
            default:
                return Pane(other) || OpaqueCube(other);
            }
        }
        switch (other) {
        case 46:
        case 86:
        case 89:
        case 91:
        case 103:
        case 138:
        case 166:
        case 169:
            return false;
        case 52:
        case 88:
        case 120:
        case 165:
        case 174:
            return true;
        default:
            break;
        }
        if (id == 139)
            return other == 139 || Gate(other) || OpaqueCube(other);
        return (Fence(other) && ((other == 113) == (id == 113))) || Gate(other) || OpaqueCube(other);
    }
    // The approximation used for 1.12.2, which joins blocks by the shape of their faces.
    constexpr bool Connects1122(int id, int other) {
        if (Pane(id))
            return Pane(other) || other == 20 || other == 95 || OpaqueCube(other);
        if (other == 86 || other == 91 || other == 166)
            return false;
        if (id == 139)
            return other == 139 || Gate(other) || OpaqueCube(other);
        return (Fence(other) && ((other == 113) == (id == 113))) || Gate(other) || OpaqueCube(other);
    }
    constexpr bool FireConnects(int b) {
        return b == 5 || b == 17 || b == 18 || b == 35 || b == 47 || b == 53 || b == 85 || b == 106 ||
               b == 125 || b == 126 || b == 134 || b == 135 || b == 136 || b == 161 || b == 162 || b == 163 ||
               b == 164 || b == 170 || b == 171 || (b >= 183 && b <= 192);
    }
    struct Horizontal {
        int x, z;
    };
    constexpr std::array<Horizontal, 4> stairDir{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    constexpr bool Same(Horizontal a, Horizontal b) {
        return a.x == b.x && a.z == b.z;
    }
    constexpr bool Perpendicular(Horizontal a, Horizontal b) {
        return a.x * b.x + a.z * b.z == 0;
    }
    constexpr Horizontal Neg(Horizontal a) {
        return {-a.x, -a.z};
    }
    constexpr bool InHalf(int x, int z, Horizontal d) {
        return d.x > 0 ? x == 1 : d.x < 0 ? x == 0 : d.z > 0 ? z == 1 : z == 0;
    }

}
