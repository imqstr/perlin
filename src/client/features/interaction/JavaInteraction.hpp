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
    namespace java {
        class GameSession;
    }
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
        void queuePresses(java::GameSession& live);
        void finishFrame(java::GameSession& live);
        // Clicks precede the player's own tick, so their packets precede its movement packet.
        virtual void tick(java::GameSession& live);
        // Ends a use that the server or a change of the held item stopped.
        virtual void settleItemUse(java::GameSession& live);

        // How much of the block one tick of mining removes.
        virtual float miningStep(java::GameSession& live, const glm::ivec3& at) const;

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

        virtual void attack(java::GameSession& live, const entity::Entity& target, bool charged) = 0;
        virtual void wearTool(java::GameSession& live, const std::string& brokenBlock);
        virtual void selectSlot(java::GameSession& live, int slot);
        virtual void loseFocus(java::GameSession& live);
        virtual void beginUse(java::GameSession& live, bool offhand, int duration);
        virtual void releaseUse(java::GameSession& live);
        virtual void tickHeldUse(java::GameSession& live);
        virtual bool useHeld(java::GameSession& live, const java::Slot& held, bool offhand);
        virtual bool mayPlace(java::GameSession& live, const java::Slot& held, const BlockUse& use);
        virtual Use useOn(java::GameSession& live, const java::Slot& held, const BlockUse& use, bool offhand);
        // The block reacts to the click before the packet is sent.
        virtual void activate(java::GameSession&, const java::Slot&, const glm::ivec3&) {}
        // What the player sees in this tick.
        virtual const std::vector<entity::Entity>* nearbyEntities() const;

        physics::java189::MiningConditions miningConditions(java::GameSession& live) const;
        uint16_t stateAt(java::GameSession& live, const glm::ivec3& at) const;
        static bool mayBuild(const java::GameSession& live);
        static bool insideBorder(java::GameSession& live, const glm::ivec3& at);
        void holdAttack(java::GameSession& live, bool down);
        void swing(java::GameSession& live, bool offhand = false);
        physics::interact::PlacementWorld placementWorld(java::GameSession& live,
                                                         const java::Slot& held) const;
        void runTick(java::GameSession& live);

        const physics::interact::InteractionRules& rules;
        Player& hands;
        Services services;

    private:
        void rightClick(java::GameSession& live);
        bool useOnEntity(java::GameSession& live, const java::Slot& held, bool offhand);
        Use useOnBlock(java::GameSession& live, const java::Slot& held, const BlockUse& use, bool offhand);
        bool upperDoorAlone(java::GameSession& live, const glm::ivec3& at) const;
        bool activates(java::GameSession& live, const java::Slot& held, const glm::ivec3& at) const;

        void leftClick(java::GameSession& live);
        void stopMining(java::GameSession& live);
        bool startMining(java::GameSession& live, const glm::ivec3& at, int face);
        bool continueMining(java::GameSession& live, const glm::ivec3& at, int face);
        void breakCreative(java::GameSession& live, const glm::ivec3& at, int face);
        bool finishMining(java::GameSession& live, const glm::ivec3& at);
        bool mayBreak(java::GameSession& live, const glm::ivec3& at) const;

        MinedBlock mined;
        int ticksToNextBlock = 0;
        int ticksToNextSwing = 0;
        int ticksToNextUse = 0;
    };

    std::unique_ptr<JavaInteraction> makeJava189(Player& hands, const JavaInteraction::Services& services);
    std::unique_ptr<JavaInteraction> makeJava1122(Player& hands, const JavaInteraction::Services& services);
    std::unique_ptr<JavaInteraction> makeJava1201(Player& hands, const JavaInteraction::Services& services);
}
