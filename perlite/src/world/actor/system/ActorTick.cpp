#include "world/actor/system/ActorTick.hpp"

#include "world/actor/system/ActorIndexSystem.hpp"
#include "world/actor/system/AgeSystem.hpp"
#include "world/actor/system/ArrowHitSystem.hpp"
#include "world/actor/system/BlastSystem.hpp"
#include "world/actor/system/BowSystem.hpp"
#include "world/actor/system/BreedingSystem.hpp"
#include "world/actor/system/CloudSystem.hpp"
#include "world/actor/system/CompanySystem.hpp"
#include "world/actor/system/CrystalFireSystem.hpp"
#include "world/actor/system/DaylightSystem.hpp"
#include "world/actor/system/DeathSystem.hpp"
#include "world/actor/system/DecaySystem.hpp"
#include "world/actor/system/DespawnSystem.hpp"
#include "world/actor/system/DragonBlockSystem.hpp"
#include "world/actor/system/DragonContactSystem.hpp"
#include "world/actor/system/DragonDeathSystem.hpp"
#include "world/actor/system/DragonFlightSystem.hpp"
#include "world/actor/system/DragonHealSystem.hpp"
#include "world/actor/system/DragonRescueSystem.hpp"
#include "world/actor/system/DroppedItemSystem.hpp"
#include "world/actor/system/EffectSystem.hpp"
#include "world/actor/system/EggLayingSystem.hpp"
#include "world/actor/system/ExperienceOrbSystem.hpp"
#include "world/actor/system/ExplodingSystem.hpp"
#include "world/actor/system/FallingBlockSystem.hpp"
#include "world/actor/system/FireworkTimerSystem.hpp"
#include "world/actor/system/FishingHookSystem.hpp"
#include "world/actor/system/GrazingSystem.hpp"
#include "world/actor/system/GrowthSystem.hpp"
#include "world/actor/system/HurtRecoverySystem.hpp"
#include "world/actor/system/LandingSystem.hpp"
#include "world/actor/system/LoveSystem.hpp"
#include "world/actor/system/MeleeSystem.hpp"
#include "world/actor/system/MobMotionSystem.hpp"
#include "world/actor/system/MoveOrderSystem.hpp"
#include "world/actor/system/NoAiSystem.hpp"
#include "world/actor/system/PaceSystem.hpp"
#include "world/actor/system/PanicSystem.hpp"
#include "world/actor/system/PathSystem.hpp"
#include "world/actor/system/PeacefulSystem.hpp"
#include "world/actor/system/ProjectileAimSystem.hpp"
#include "world/actor/system/ProjectileExpirySystem.hpp"
#include "world/actor/system/ProjectileFlightSystem.hpp"
#include "world/actor/system/ProjectileStickSystem.hpp"
#include "world/actor/system/RestSystem.hpp"
#include "world/actor/system/SpawnSystem.hpp"
#include "world/actor/system/SteeringSystem.hpp"
#include "world/actor/system/StrandedSystem.hpp"
#include "world/actor/system/StrollSystem.hpp"
#include "world/actor/system/StuckProjectileSystem.hpp"
#include "world/actor/system/SyncSystem.hpp"
#include "world/actor/system/TameOwnerSystem.hpp"
#include "world/actor/system/TargetSystem.hpp"
#include "world/actor/system/TemptSystem.hpp"
#include "world/actor/system/ThrownHitSystem.hpp"
#include "world/actor/system/TntFuseSystem.hpp"
#include "world/actor/system/TntMotionSystem.hpp"
#include "world/actor/system/TridentHitSystem.hpp"
#include "world/actor/system/TridentReturnSystem.hpp"
#include "world/actor/system/UnloadedChunkSystem.hpp"

namespace perlin::server::actor {
    namespace {
        constexpr System kBefore[]{
            system<indexActors>,
            system<spawnMobs>,
        };

        constexpr TurnSystem kTurn[]{
            // Everyone
            turn<growOlder>,
            turn<decay>,

            // Fishing hooks
            turn<checkHookOwner>,
            turn<followHookedMob>,
            turn<holdStuckHook>,
            turn<floatHook>,
            turn<flyHook>,

            turn<waitForChunk>,
            turn<despawnFarFromPlayers>,

            // Things
            turn<dropFallingBlocks>,
            turn<moveTnt>,
            turn<burnTntFuse>,
            turn<followPlayer>,
            turn<moveOrbs>,
            turn<lightCrystalBase>,

            // Projectiles
            turn<burstOnTime>,
            turn<findThrower>,
            turn<returnToThrower>,
            turn<restInBlock>,
            turn<expireProjectiles>,
            turn<findImpact>,
            turn<hitWithArrow>,
            turn<hitWithTrident>,
            turn<stickInBlock>,
            turn<breakOnImpact>,
            turn<splashSnowball>,
            turn<splashEgg>,
            turn<teleportShooter>,
            turn<leaveBreath>,
            turn<burstWind>,
            turn<burstFirework>,
            turn<leavePotionCloud>,
            turn<splashPotion>,
            turn<dropExperience>,
            turn<removeLanded>,
            turn<flyProjectiles>,
            turn<finishThings>,

            // Mobs: the state of the body
            turn<recoverFromHurt>,
            turn<forgetAttacker>,

            // The dragon does everything its own way
            turn<dieAsDragon>,
            turn<countDragonTicks>,
            turn<healFromCrystal>,
            turn<chooseCrystal>,
            turn<flyDragon>,
            turn<hitPlayersWithDragon>,
            turn<breakBlocksWithDragon>,
            turn<rescueDragon>,
            turn<flapWings>,

            turn<sufferEffects>,

            // Mobs: animals
            turn<coolDownGrowthItem>,
            turn<coolDownBreeding>,
            turn<fallOutOfLove>,
            turn<growUp>,
            turn<findOwner>,
            turn<layEggs>,
            turn<stopGrazing>,
            turn<graze>,
            turn<findMate>,
            turn<breed>,

            // Mobs: whom to attack
            turn<startThinking>,
            turn<standStill>,
            turn<spareOwner>,
            turn<dropLostTarget>,
            turn<chooseTarget>,
            turn<loseSight>,
            turn<leaveInPeaceful>,
            turn<burnInDaylight>,

            // Mobs: where to go, the first that decides wins
            turn<followOrder>,
            turn<rest>,
            turn<flee>,
            turn<swell>,
            turn<shootAtTarget>,
            turn<approachTarget>,
            turn<strikeTarget>,
            turn<watchTarget>,
            turn<goToMate>,
            turn<followOwner>,
            turn<followParent>,
            turn<followFood>,
            turn<stroll>,
            turn<glanceAtPlayer>,
            turn<slowToStroll>,
            turn<calmDown>,
            turn<putOutFuse>,
            turn<explodeMobs>,
            turn<coolDownAttack>,
            turn<losePatience>,

            // Mobs: how to get there
            turn<flop>,
            turn<headForGoal>,
            turn<findPath>,
            turn<steer>,
            turn<avoidDrop>,
            turn<forgetPath>,
            turn<finishOrder>,

            // Mobs: motion
            turn<dieOfWounds>,
            turn<stopTheDead>,
            turn<enterWater>,
            turn<slowInWater>,
            turn<slowInAir>,
            turn<fall>,
            turn<moveThroughBlocks>,
            turn<jumpOverBlock>,
            turn<climbWalls>,
            turn<slowDown>,
            turn<fallOutOfWorld>,
        };

        constexpr System kAfter[]{
            system<spreadClouds>,
            system<setOffBlasts>,
        };

        constexpr TurnSystem kItems[]{
            turn<ageItems>,
            turn<moveItems>,
            turn<expireItems>,
            turn<pickUpItems>,
        };

        constexpr System kSync[]{
            system<sendSpawns>, system<sendEvents>, system<sendMoves>,   system<sendMotion>,
            system<sendData>,   system<sendHealth>, system<resendItems>, system<sendRemovals>,
        };

        constexpr System kNews[]{
            system<sendSpawns>, system<sendEvents>,  system<sendMotion>,
            system<sendHealth>, system<resendItems>, system<sendRemovals>,
        };
    }

    const ActorTick& actorTick() {
        static constexpr ActorTick tick{kBefore, kTurn, kAfter, kItems, kSync, kNews};
        return tick;
    }
}
