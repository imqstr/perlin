#pragma once

namespace perlin::movement {
    template <class Key> struct Button {
        bool held = false, pressed = false, released = false;

        void update(bool down) {
            pressed = down && !held;
            released = !down && held;
            held = down;
        }
        bool wasHeld() const {
            return released || (held && !pressed);
        }
    };
}
