#pragma once
#include "client/features/interaction/JavaPresses.hpp"
#include "client/features/interaction/MinedBlock.hpp"
#include "client/systems/mods/ModManager.hpp"
#include "network/java/JavaSlot.hpp"
#include "network/java/JavaVersions.hpp"
#include "world/movement/java/Placement.hpp"

#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace perlin {
    class GameSession;
    class HandRenderer;
    class Input;
    class LocalPlayer;
    namespace audio {
        class SoundSystem;
    }
    namespace entity {
        class EntityRenderer;
        struct Entity;
    }
    namespace particle {
        class ParticleSystem;
    }
}

namespace perlin::interaction {
    class Player;

    // The clicks of a Java session. Each version supplies the steps that differ.
    class JavaInteraction {
    public:
        struct Services {
            Input& input;
            InputManager& inputManager;
            LocalPlayer& player;
            entity::EntityRenderer& entityRenderer;
            HandRenderer& handRenderer;
            audio::SoundSystem& sounds;
            particle::ParticleSystem& particles;
            const std::function<bool()>& replayPlaying;
            const std::function<bool(abi::InteractKind, int, int, int, int, uint64_t)>& dispatchModInteract;
        };

        static std::unique_ptr<JavaInteraction> create(java::Version version, Player& hands,
                                                       const Services& services);
        virtual ~JavaInteraction() = default;

        // Before and after the ticks of a frame.
        void queuePresses(GameSession& live);
        void finishFrame(GameSession& live);
        // Clicks precede the player's own tick, so their packets precede its movement packet.
        virtual void tick(GameSession& live);
        // Ends a use that the server or a change of the held item stopped.
        virtual void settleItemUse(GameSession& live);

        // How much of the block one tick of mining removes.
        virtual float miningStep(GameSession& live, const glm::ivec3& at) const;

        const java::Version version;
        QueuedPresses presses;

    protected:
        static constexpr int kOffhandSlot = 45, kFirstInventorySlot = 9;

        enum class Use { Failed, Succeeded, Held };

        struct BlockUse {
            glm::ivec3 at;
            int face;
            glm::vec3 hit;
        };

        JavaInteraction(java::Version version, const physics::interact::InteractionRules& rules,
                        Player& hands, const Services& services);

        virtual void attack(GameSession& live, const entity::Entity& target, bool charged) = 0;
        virtual void wearTool(GameSession& live, const std::string& brokenBlock);
        virtual void selectSlot(GameSession& live, int slot);
        virtual void loseFocus(GameSession& live);
        virtual void beginUse(GameSession& live, bool offhand, int duration);
        virtual void releaseUse(GameSession& live);
        virtual void tickHeldUse(GameSession& live);
        virtual bool useHeld(GameSession& live, const java::Slot& held, bool offhand);
        virtual bool mayPlace(GameSession& live, const java::Slot& held, const BlockUse& use);
        virtual Use useOn(GameSession& live, const java::Slot& held, const BlockUse& use, bool offhand);
        // What the player sees in this tick.
        virtual const std::vector<entity::Entity>* nearbyEntities() const;

        physics::java189::MiningConditions miningConditions(GameSession& live) const;
        uint16_t stateAt(GameSession& live, const glm::ivec3& at) const;
        static bool mayBuild(const GameSession& live);
        static bool insideBorder(GameSession& live, const glm::ivec3& at);
        void holdAttack(GameSession& live, bool down);
        void swing(GameSession& live, bool offhand = false);
        physics::interact::PlacementWorld placementWorld(GameSession& live, const java::Slot& held) const;
        void runTick(GameSession& live);

        const physics::interact::InteractionRules& rules;
        Player& hands;
        Services services;

    private:
        void rightClick(GameSession& live);
        bool useOnEntity(GameSession& live, const java::Slot& held, bool offhand);
        Use useOnBlock(GameSession& live, const java::Slot& held, const BlockUse& use, bool offhand);
        bool activates(GameSession& live, const java::Slot& held, const glm::ivec3& at) const;

        void leftClick(GameSession& live);
        void stopMining(GameSession& live);
        bool startMining(GameSession& live, const glm::ivec3& at, int face);
        bool continueMining(GameSession& live, const glm::ivec3& at, int face);
        void breakCreative(GameSession& live, const glm::ivec3& at, int face);
        bool finishMining(GameSession& live, const glm::ivec3& at);
        bool mayBreak(GameSession& live, const glm::ivec3& at) const;

        MinedBlock mined;
        int ticksToNextBlock = 0;
        int ticksToNextSwing = 0;
        int ticksToNextUse = 0;
    };

    std::unique_ptr<JavaInteraction> makeJava189(Player& hands, const JavaInteraction::Services& services);
    std::unique_ptr<JavaInteraction> makeJava1122(Player& hands, const JavaInteraction::Services& services);
    std::unique_ptr<JavaInteraction> makeJava1201(Player& hands, const JavaInteraction::Services& services);
}
