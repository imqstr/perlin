#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::emotes {
    enum class Id : uint8_t {
        None,
        Wave,
        AirDrums,
        AirGuitar,
        AirPiano,
        Airplane,
        Applause,
        ArmCircles,
        Astronaut,
        Awkward,
        Backstroke,
        Balance,
        Ballet,
        Beckon,
        BigHug,
        BlowKiss,
        Boogie,
        Bookworm,
        Bored,
        Bounce,
        Bow,
        Bowling,
        BoxStep,
        BrainFreeze,
        BreakLoose,
        Butterfly,
        CanCan,
        Celebrate,
        Charleston,
        Cheer,
        Chicken,
        Chill,
        ClapOverhead,
        Clockwork,
        CoffeeBreak,
        ComeAlong,
        Conductor,
        Confetti,
        Confused,
        Cower,
        CrabDance,
        CrossArms,
        Cry,
        Curtsy,
        Dab,
        DanceBreak,
        DeepBreath,
        Disco,
        Dizzy,
        DoubleWave,
        Drumroll,
        DuckWalk,
        Facepalm,
        FanDance,
        FancyFeet,
        FirstPlace,
        FishFlop,
        FistBump,
        FistPump,
        Flamingo,
        Floss,
        FlowerPower,
        FlyAway,
        Freeze,
        FunkyMarch,
        Gallop,
        GoLeft,
        GoRight,
        GolfSwing,
        Groove,
        HappyDance,
        Headbang,
        Heart,
        HeavyLifting,
        HelloThere,
        HighFive,
        HipHop,
        Hooray,
        Hopscotch,
        Hula,
        HypeTrain,
        IceSkating,
        Inchworm,
        InvisibleWall,
        JazzHands,
        Jog,
        Juggle,
        JumpRope,
        JumpingJacks,
        Karaoke,
        KickLine,
        KnockKnock,
        Laugh,
        LeanBack,
        Limbo,
        LookAround,
        Lost,
        March,
        Meditate,
        Mime,
        Moonwalk,
        No,
        Nod,
        OhNo,
        OnMyWay,
        Orchestra,
        OverHere,
        Paddle,
        Panic,
        PartyTime,
        PatBack,
        Peekaboo,
        Penguin,
        PhoneCall,
        PickMe,
        Point,
        Ponder,
        Popcorn,
        PowerPose,
        Praise,
        RainDance,
        RaiseRoof,
        Robot,
        RockOut,
        RollerDisco,
        Rowboat,
        RunningMan,
        Salsa,
        Salute,
        Scarecrow,
        ShakeIt,
        Shiver,
        Shrug,
        Shuffle,
        SideStretch,
        SillyWalk,
        Sleepy,
        SlowClap,
        SnowAngel,
        Sprinkler,
        StarJump,
        Stop,
        Surf,
        Swim,
        TPose,
        TapDance,
        ThankYou,
        Twist,
        Victory,
        Windmill,
        Yawn,
        Zombie,
        Count
    };

    struct Clip {
        Id id;
        std::string_view key;
        std::string_view packetId;
        std::string_view name;
        uint32_t ticks;
    };

    // Save slots by stable key, independent of display names and catalog order.
    inline constexpr Clip kWave{Id::Wave, "wave", "63695168-0bda-5316-9e71-eb64a405dd7d", "Wave", 36};
    extern const std::array<Clip, static_cast<size_t>(Id::Count) - 1> kCatalog;
    using Slots = std::array<Id, 8>;
    inline constexpr int kPageCount = 20;
    using Pages = std::array<Slots, kPageCount>;
    static_assert(Pages{}.size() * Slots{}.size() >= kCatalog.size());

    const Clip* Find(Id id);
    const Clip* FindPacket(std::string_view packetId);
    inline constexpr std::string_view kController = "controller.animation.perlin.emote";
    inline constexpr std::string_view kAnimationPrefix = "animation.perlin.emote.";
    const Clip* FindAnimation(std::string_view animation, std::string_view controller);

    // A flat list keeps the original eight saved keys on the first wheel. A favorite
    // can appear on several wheels, but can only occupy one slot per wheel.
    inline Pages LoadPages(const std::vector<std::string>& keys) {
        Pages pages{};
        const size_t limit = std::min(keys.size(), pages.size() * pages.front().size());
        for (size_t i = 0; i < limit; ++i) {
            if (keys[i].empty())
                continue;
            auto& page = pages[i / Slots{}.size()];
            const auto it = std::ranges::find(kCatalog, keys[i], &Clip::key);
            if (it != kCatalog.end() && std::ranges::find(page, it->id) == page.end())
                page[i % page.size()] = it->id;
        }
        return pages;
    }

    inline std::vector<std::string> SavePages(const Pages& pages) {
        std::vector<std::string> keys;
        for (size_t page = 0; page < pages.size(); ++page) {
            for (size_t i = 0; i < pages[page].size(); ++i) {
                if (const auto* clip = Find(pages[page][i])) {
                    const size_t slot = page * pages[page].size() + i;
                    keys.resize(slot + 1);
                    keys[slot] = clip->key;
                }
            }
        }
        // Empty wheels are intentional. Preserve at least one full page in the file.
        keys.resize(std::max(keys.size(), Slots{}.size()));
        return keys;
    }

    inline Slots LoadSlots(const std::vector<std::string>& keys) {
        return LoadPages(keys).front();
    }

    inline std::vector<std::string> SaveSlots(const Slots& slots) {
        std::vector<std::string> keys(slots.size());
        for (std::size_t i = 0; i < slots.size(); ++i)
            if (const auto* clip = Find(slots[i]))
                keys[i] = clip->key;
        return keys;
    }
}
