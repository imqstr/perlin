#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

namespace perlin::server {
    // Main-thread, loaded-chunk-only redstone updates. No chunk loads or work on generation workers.
    // This implements the basic dust/lever/button/lamp/repeater/torch circuits, not the complete Bedrock circuit engine.
    class Redstone {
    public:
        struct Pos {
            int dimension = 0, x = 0, y = 0, z = 0;
            auto operator<=>(const Pos&) const = default;
        };
        struct Access {
            std::function<std::optional<uint16_t>(Pos)> read;
            std::function<bool(uint16_t)> solid;
            std::function<void(Pos, uint16_t)> write;
            // Nullopt means no analog override; zero is a valid empty-container reading.
            std::function<std::optional<int>(Pos)> analog;
            // Reject positions carrying liquid, block entities or other unsupported state.
            std::function<bool(Pos, uint16_t)> pistonMovable;
            std::function<bool(Pos)> primeTnt;
            std::function<void(Pos, bool)> openSound;
            // Trapped-chest signal is the number of current viewers, not fullness.
            std::function<int(Pos)> trappedViewers;
        };
        bool Relevant(uint16_t id);
        bool Automation(uint16_t id);
        int Power(Pos p, const Access& a) {
            return Input(p, a, false);
        }
        void Notify(Pos p);
        void NotifyChanged(Pos p, uint16_t old, uint16_t next, const Access& a);
        bool Use(Pos p, uint64_t tick, const Access& a);
        bool WindUse(Pos p, uint64_t tick, const Access& a);
        // Called once per overlapping entity per tick by the simulation.
        void PlateContact(Pos p, bool living, const Access& a);
        bool HasPlates() const {
            return havePlate;
        }
        void Tick(uint64_t tick, const Access& a);
        void Clear();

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
        std::deque<Pos> queue;
        std::set<Pos> pending;
        std::map<Pos, Timer> timers;
        std::map<Pos, int> comparatorOutput;
        std::set<Pos> observerChanges;
        std::set<Pos> blockedPistons;
        std::set<Pos> poweredOpenables;
        std::map<Pos, int> plateContacts;
        std::map<Pos, uint64_t> activePlates;
        Info Describe(uint16_t id);
        void Enqueue(Pos p);
        void Update(Pos p, uint64_t tick, const Access& a);
        void Change(Pos p, uint16_t old, uint16_t id, const Access& a);
        int DirectPower(Pos source, Pos target, const Access& a, bool strongOnly);
        int Input(Pos p, const Access& a, bool wire);
        int WirePower(Pos source, Pos target, const Access& a);
        int RepeaterInput(Pos p, const Info& i, const Access& a);
        int ComparatorInput(Pos p, const Info& i, const Access& a);
        int ComparatorLevel(Pos p) const;
        bool RepeaterLocked(Pos p, const Info& i, const Access& a);
        bool TorchPowered(Pos p, const Info& i, const Access& a);
        bool PistonPowered(Pos p, const Info& i, const Access& a);
        bool PistonExtended(Pos p, const Info& i, const Access& a);
        bool PistonMove(Pos p, const Info& i, bool extend, const Access& a);
        bool PistonMovable(Pos p, uint16_t id, const Access& a);
    };
}
