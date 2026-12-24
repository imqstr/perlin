#pragma once
#include <algorithm>
#include <cmath>

namespace perlin::java {
    // Whether the 1.8.9 client ticks its own player. World.updateEntityWithOptionalForce only
    // updates an entity whose addedToChunk flag is set, and unloading a chunk drops the entities
    // listed in it. The player keeps ticking in missing chunks once the flag is set.
    class EntityPresence {
    public:
        // World.spawnEntityInWorld: EmptyChunk.addEntity does not set the flag.
        void Spawn(double x, double y, double z, bool chunkLoaded) {
            added = listed = removed = false;
            if (chunkLoaded)
                Enter(Section(x), Section(y), Section(z));
        }
        // ChunkProviderClient.loadChunk replaces the chunk object; its entity lists start empty.
        void ChunkReplaced(int x, int z) {
            if (listed && x == cx && z == cz)
                listed = false;
        }
        void ChunkUnloaded(int x, int z) {
            if (listed && x == cx && z == cz) {
                listed = false;
                removed = true;
            }
        }
        // World.updateEntities. An unloaded entity misses this tick; WorldClient.tick spawns it
        // again from entitySpawnQueue afterwards.
        bool BeginTick() const {
            return added && !removed;
        }
        template <class Loaded> void EndTick(double x, double y, double z, const Loaded& loaded) {
            const int nx = Section(x), ny = Section(y), nz = Section(z);
            if (!removed && added && nx == cx && ny == cy && nz == cz)
                return;
            removed = false;
            added = true;
            listed = false;
            if (loaded(nx, nz))
                Enter(nx, ny, nz);
        }

    private:
        static int Section(double v) {
            return static_cast<int>(std::floor(v / 16.0));
        }
        void Enter(int x, int y, int z) {
            added = listed = true;
            cx = x;
            cy = std::clamp(y, 0, 15);
            cz = z;
        }
        bool added = false, listed = false, removed = false;
        int cx = 0, cy = 0, cz = 0;
    };
}
