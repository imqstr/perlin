#pragma once
#include "server/blocks/LevelBlocks.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace perlin::server {
    struct WorldClock;

    // Dust, levers, buttons, lamps, repeaters, comparators, torches, observers, pistons, plates and
    // what they power. Not the complete Bedrock circuit engine.
    class Redstone {
    public:
        // What circuits need to know about more than blocks.
        struct Outside {
            // A full block, which carries power on.
            std::function<bool(uint16_t)> conducts;
            // What a comparator reads from the block; nothing when it has no reading.
            std::function<std::optional<int>(const BlockPos&)> analog;
            // False for a block that carries water or a block actor.
            std::function<bool(const BlockPos&, uint16_t)> movable;
            // Leaves behind what a block drops when a piston breaks it.
            std::function<void(const BlockPos&, uint16_t)> drop;
            std::function<bool(const BlockPos&)> primeTnt;
            std::function<void(const BlockPos&, bool open)> opened;
            std::function<void(const BlockPos&)> rang;
            // How many players look into a trapped chest.
            std::function<int(const BlockPos&)> chestViewers;
        };

        Redstone(BlockWorld& blocks, const WorldClock& clock, Outside outside);

        int Power(const BlockPos& p) {
            return Input(p, false);
        }
        // Looks again at the circuits around a place.
        void Notify(const BlockPos& p);
        void OnBlockChanged(const BlockChange& change);
        // Wakes the circuits of a chunk that was just loaded. Gives back the hoppers, dispensers,
        // droppers and crafters in it.
        std::vector<BlockPos> WakeChunk(int dimension, ChunkPos pos, const ChunkColumn& column);
        bool Use(const BlockPos& p);
        // Flips what the wind can move: levers, buttons, wooden doors and gates. It blows candles out.
        bool WindUse(const BlockPos& p);
        // A wind burst flips what it can reach in sight.
        void Blow(int dimension, double x, double y, double z);
        // Called once a tick for every entity that touches the plate's block.
        void PlateContact(const BlockPos& p, bool living);
        bool HasPlates() const {
            return havePlate;
        }
        void Tick();

    private:
        enum class Kind : uint8_t {
            Other,
            Wire,
            Block,
            Lever,
            Button,
            Lamp,
            Torch,
            Repeater,
            Plate,
            OtherSource,
            Comparator,
            Observer,
            Bulb,
            Piston,
            PistonHead,
            Automation,
            Openable,
            Tnt,
            TrappedChest
        };
        struct Info {
            Kind kind = Kind::Other;
            int power = 0;
            bool on = false;
            int duration = 0;
            int plateDivisor = 0; // 0 binary, 1 light weighted, 10 heavy weighted
            bool livingOnly = false;
            bool subtract = false;
            bool sticky = false;
            bool door = false, upper = false;
            bool iron = false; // opens by power only
            bool candle = false, bell = false;
            bool pushable = false; // a piston moves it
            bool fragile = false;  // a piston breaks it
            std::array<int, 3> support{};
        };
        enum class TimerKind {
            ReleaseButton,
            LampOff,
            RepeaterSwitch,
            TorchSwitch,
            ComparatorSwitch,
            ObserverOn,
            ObserverOff,
            PistonSwitch
        };
        struct Timer {
            uint64_t due;
            TimerKind kind;
            uint16_t expected;
        };
        std::unordered_map<uint16_t, Info> info;
        bool haveCircuit = false, havePlate = false, haveObserver = false;
        std::deque<BlockPos> queue;
        std::set<BlockPos> pending;
        std::map<BlockPos, Timer> timers;
        std::map<BlockPos, int> comparatorOutput;
        std::set<BlockPos> observerChanges;
        std::set<BlockPos> blockedPistons;
        std::set<BlockPos> poweredOpenables;
        std::map<BlockPos, int> plateContacts;
        std::map<BlockPos, uint64_t> activePlates;
        const Info& Describe(uint16_t id);
        bool Relevant(uint16_t id);
        void Enqueue(const BlockPos& p);
        void Update(const BlockPos& p, uint64_t tick);
        void Change(const BlockPos& p, uint16_t old, uint16_t id);
        int DirectPower(const BlockPos& source, const BlockPos& target, bool strongOnly);
        int PowerOf(const Info& i, const BlockPos& source, const BlockPos& target, bool strongOnly) const;
        int Input(const BlockPos& p, bool wire);
        int WirePower(const BlockPos& source, const BlockPos& target);
        static int PowerOfWire(uint16_t id, const Info& i, const BlockPos& source, const BlockPos& target);
        int RepeaterInput(const BlockPos& p, const Info& i);
        int ComparatorInput(const BlockPos& p, const Info& i);
        int ComparatorLevel(const BlockPos& p) const;
        bool RepeaterLocked(const BlockPos& p, const Info& i);
        bool TorchPowered(const BlockPos& p, const Info& i);
        bool PistonPowered(const BlockPos& p, const Info& i);
        bool PistonExtended(const BlockPos& p, const Info& i);
        bool PistonMove(const BlockPos& p, const Info& i, bool extend);
        bool PistonMovable(const BlockPos& p, uint16_t id);
        bool WindReaches(int dimension, const std::array<double, 3>& from, const BlockPos& target) const;

        BlockWorld& blocks;
        const WorldClock& clock;
        Outside outside;
    };
}
