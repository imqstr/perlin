#pragma once
#include "world/movement/java/1.8.9/Collision.hpp"

#include <algorithm>
#include <vector>

namespace perlin::physics::java189 {
    // The boxes that Block.collisionRayTrace of 1.8.9 aims at. Most blocks have a single box, also where the
    // collision has several (fences, panes, cauldrons) or none (plants, buttons, open gates).
    template <class Get>
    std::vector<Box> SelectionBoxes(uint16_t state, int x, int y, int z, const Get& get) {
        const int id = BlockId(state), m = Meta(state);
        const auto one = [](double x0, double y0, double z0, double x1, double y1, double z1) {
            return std::vector<Box>{{x0, y0, z0, x1, y1, z1}};
        };
        // Bounds are given in floats and stored in doubles.
        const auto bounds = [&](float x0, float y0, float z0, float x1, float y1, float z1) {
            return one(x0, y0, z0, x1, y1, z1);
        };
        const auto layer = [&](double height) {
            return one(0, 0, 0, 1, height, 1);
        };
        const auto plant = [&](float half, float height) {
            return bounds(0.5f - half, 0, 0.5f - half, 0.5f + half, height, 0.5f + half);
        };
        const auto collision = [&] {
            return LegacyCollision(state, x, y, z, get).boxes;
        };
        if (Stair(id) || Door(id))
            return collision();
        if (Gate(id))
            return (m & 1) == 0 ? one(0, 0, .375, 1, 1, .625) : one(.375, 0, 0, .625, 1, 1);
        if (Fence(id) || Pane(id) || id == 139) {
            const auto connects = [&](int dx, int dz) {
                return Connects(id, BlockId(get(x + dx, y, z + dz)));
            };
            bool west = connects(-1, 0), east = connects(1, 0), north = connects(0, -1),
                 south = connects(0, 1);
            if (Pane(id) && !west && !east && !north && !south)
                west = east = north = south = true;
            double lox = Pane(id) ? .4375 : id == 139 ? .25 : .375, loz = lox, height = 1;
            if (id == 139 && north && south && !west && !east) {
                lox = .3125;
                height = .8125;
            } else if (id == 139 && west && east && !north && !south) {
                loz = .3125;
                height = .8125;
            }
            return one(west ? 0 : lox, 0, north ? 0 : loz, east ? 1 : 1 - lox, height, south ? 1 : 1 - loz);
        }
        switch (id) {
        case 0:
        case 8:
        case 9:
        case 10:
        case 11:
        case 36: // BlockPistonMoving.collisionRayTrace returns null.
        case 51:
            return {};
        case 6:
        case 31:
        case 32:
            return plant(0.4f, 0.8f);
        case 37:
        case 38:
            return plant(0.2f, 0.6f);
        case 39:
        case 40:
            return plant(0.2f, 0.4f);
        case 27:
        case 28:
        case 66:
        case 157: {
            const int shape = id == 66 ? m : m & 7;
            return layer(shape >= 2 && shape <= 5 ? .625 : .125);
        }
        case 26:
        case 29:
        case 33:
        case 44:
        case 54:
        case 92:
        case 93:
        case 94:
        case 96:
        case 111:
        case 116:
        case 122:
        case 126:
        case 127:
        case 130:
        case 145:
        case 146:
        case 149:
        case 150:
        case 151:
        case 167:
        case 171:
        case 178:
        case 182:
            if (auto boxes = collision(); !boxes.empty())
                return boxes;
            return layer(1);
        case 34: // The plate without its shaft.
            if (auto boxes = collision(); !boxes.empty())
                return {boxes.front()};
            return layer(1);
        case 50:
        case 75:
        case 76:
            switch (m) {
            case 1:
                return bounds(0, 0.2f, 0.5f - 0.15f, 0.15f * 2, 0.8f, 0.5f + 0.15f);
            case 2:
                return bounds(1 - 0.15f * 2, 0.2f, 0.5f - 0.15f, 1, 0.8f, 0.5f + 0.15f);
            case 3:
                return bounds(0.5f - 0.15f, 0.2f, 0, 0.5f + 0.15f, 0.8f, 0.15f * 2);
            case 4:
                return bounds(0.5f - 0.15f, 0.2f, 1 - 0.15f * 2, 0.5f + 0.15f, 0.8f, 1);
            default:
                return plant(0.1f, 0.6f);
            }
        case 55:
            return layer(.0625);
        case 59:
        case 115:
        case 141:
        case 142:
            return layer(.25);
        case 60:
            return layer(.9375);
        case 63:
        case 176:
            return one(.25, 0, .25, .75, 1, .75);
        case 65:
        case 68:
        case 177: {
            const double low = id == 68 ? .28125 : 0, high = id == 65 ? 1 : .78125;
            switch (m) {
            case 3:
            case 9:
            case 15:
                return one(0, low, 0, 1, high, .125);
            case 4:
            case 10:
                return one(.875, low, 0, 1, high, 1);
            case 5:
            case 11:
                return one(0, low, 0, .125, high, 1);
            default:
                return one(0, low, .875, 1, high, 1);
            }
        }
        case 69:
            switch (m & 7) {
            case 1:
                return bounds(0, 0.2f, .3125f, .375f, 0.8f, .6875f);
            case 2:
                return bounds(.625f, 0.2f, .3125f, 1, 0.8f, .6875f);
            case 3:
                return bounds(.3125f, 0.2f, 0, .6875f, 0.8f, .375f);
            case 4:
                return bounds(.3125f, 0.2f, .625f, .6875f, 0.8f, 1);
            case 5:
            case 6:
                return bounds(.25f, 0, .25f, .75f, 0.6f, .75f);
            default:
                return bounds(.25f, 0.4f, .25f, .75f, 1, .75f);
            }
        case 70:
        case 72:
        case 147:
        case 148: {
            const bool pressed = id >= 147 ? m > 0 : m == 1;
            return one(.0625, 0, .0625, .9375, pressed ? .03125 : .0625, .9375);
        }
        case 77:
        case 143: {
            const double depth = (m & 8) ? .0625 : .125;
            switch (m & 7) {
            case 0:
                return one(.3125, 1 - depth, .375, .6875, 1, .625);
            case 1:
                return one(0, .375, .3125, depth, .625, .6875);
            case 2:
                return one(1 - depth, .375, .3125, 1, .625, .6875);
            case 3:
                return one(.3125, .375, 0, .6875, .625, depth);
            case 4:
                return one(.3125, .375, 1 - depth, .6875, .625, 1);
            default:
                return one(.3125, 0, .375, .6875, depth, .625);
            }
        }
        case 78:
            return layer(((m & 7) + 1) / 8.0);
        case 83:
            return one(.125, 0, .125, .875, 1, .875);
        case 90:
            return (m & 3) == 2 ? one(.375, 0, 0, .625, 1, 1) : one(0, 0, .375, 1, 1, .625);
        case 104:
        case 105:
            return one(.375, 0, .375, .625, ((m & 7) + 1) / 8.0, .625);
        case 106: {
            const bool south = m & 1, west = m & 2, north = m & 4, east = m & 8;
            const int sides = south + west + north + east;
            if (sides > 1)
                return layer(1);
            if (south)
                return one(0, 0, .9375, 1, 1, 1);
            if (west)
                return one(0, 0, 0, .0625, 1, 1);
            if (north)
                return one(0, 0, 0, 1, 1, .0625);
            if (east)
                return one(.9375, 0, 0, 1, 1, 1);
            // A vine without sides hangs from a full cube.
            switch (const int above = BlockId(get(x, y + 1, z)); above) {
            case 18:
            case 46:
            case 79:
            case 89:
            case 138:
            case 152:
            case 161:
            case 169:
                return one(0, .9375, 0, 1, 1, 1);
            default:
                return NormalCube(above) ? one(0, .9375, 0, 1, 1, 1) : std::vector<Box>{};
            }
        }
        // The collision check of these two leaves its last box behind, and the aim uses it.
        case 117:
            return layer(.125);
        case 120:
            return layer(.8125);
        case 119:
            return layer(.0625);
        case 131:
            switch (m & 3) {
            case 0:
                return bounds(.3125f, 0.2f, 0, .6875f, 0.8f, .375f);
            case 1:
                return bounds(.625f, 0.2f, .3125f, 1, 0.8f, .6875f);
            case 2:
                return bounds(.3125f, 0.2f, .625f, .6875f, 0.8f, 1);
            default:
                return bounds(0, 0.2f, .3125f, .375f, 0.8f, .6875f);
            }
        case 132:
            if (!(m & 2))
                return layer(.09375);
            return (m & 4) ? one(0, .0625, 0, 1, .15625, 1) : layer(.5);
        case 140:
            return one(.3125, 0, .3125, .6875, .375, .6875);
        case 144:
            switch (m & 7) {
            case 2:
                return one(.25, .25, .5, .75, .75, 1);
            case 3:
                return one(.25, .25, 0, .75, .75, .5);
            case 4:
                return one(.5, .25, .25, 1, .75, .75);
            case 5:
                return one(0, .25, .25, .5, .75, .75);
            default:
                return one(.25, 0, .25, .75, .5, .75);
            }
        default:
            return layer(1);
        }
    }
}
