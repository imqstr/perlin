#include "client/systems/actor/system/shared/AnimalPoseSystem.hpp"

#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/component/shared/BlockCollision.hpp"
#include "client/systems/actor/component/shared/Death.hpp"
#include "client/systems/actor/component/shared/OnGround.hpp"
#include "util/Ecs.hpp"
#include "client/systems/actor/system/shared/RailSystem.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace perlin::entity {
    using namespace ecs;

    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;

        std::minstd_rand& dice() {
            static std::minstd_rand random{std::random_device{}()};
            return random;
        }

        void approach(float& value, float& previous, bool on, float rise, float fall) {
            previous = value;
            value = on ? std::min(value + rise, 1.0f) : std::max(value - fall, 0.0f);
        }

        void
        flapWings(Query<Read<Actor>, ReadWrite<WingFlap>, Without<FlightHistory>, Maybe<OnGround>> birds) {
            for (const auto [actor, bird, flap] : birds.each()) {
                const bool resting = birds.has<OnGround>(actor) || bird.vehicleUid != 0;
                flap.prevWingPosition = flap.wingPosition;
                flap.prevWingSpeed = flap.wingSpeed;
                flap.wingSpeed = std::clamp(flap.wingSpeed + (resting ? -0.3f : 1.2f), 0.0f, 1.0f);
                if (!resting) {
                    flap.wingPush = std::max(flap.wingPush, 1.0f);
                }
                flap.wingPush *= 0.9f;
                flap.wingPosition += flap.wingPush * 2.0f;
            }
        }

        void flapDragonWings(Query<Read<Actor>, Read<Transform>, Read<PreviousTransform>, Read<FlightHistory>,
                                   ReadWrite<WingFlap>, Without<Death>>
                                 dragons) {
            for (const auto [actor, dragon, transform, previous, flight, flap] : dragons.each()) {
                const glm::dvec3 step = transform.pos - previous.prevPos;
                const double distance = std::hypot(step.x, step.z);
                flap.prevWingPosition = flap.wingPosition;
                flap.wingPosition +=
                    dragon.Has(flag::Sitting)
                        ? 0.1f
                        : static_cast<float>(0.2 / (10.0 * distance + 1.0) * std::exp2(-step.y));
            }
        }

        void lieDown(Query<Read<Actor>, Read<Transform>, ReadWrite<LieDown>> cats,
                     Query<Read<Actor>, Read<Transform>> actors) {
            for (const auto [actor, cat, transform, pose] : cats.each()) {
                const bool resting = cat.Has(flag::Resting);
                approach(pose.lieDown, pose.prevLieDown, resting, 0.15f, 0.22f);
                approach(pose.tailLieDown, pose.prevTailLieDown, resting, 0.08f, 0.13f);
                pose.besideSleeper = false;
                if (!resting) {
                    continue;
                }
                for (const auto [other, player, place] : actors.each()) {
                    const auto apart = glm::abs(place.pos - transform.pos);
                    if (player.isPlayer && player.sleeping && std::max({apart.x, apart.y, apart.z}) < 2.5) {
                        pose.besideSleeper = true;
                        break;
                    }
                }
            }
        }

        void swimLikeFish(Query<Read<Transform>, Read<PreviousTransform>, ReadWrite<FishSwim>> fish) {
            for (const auto [actor, transform, previous, swim] : fish.each()) {
                swim.prevSwimPhase = swim.swimPhase;
                swim.swimPhase +=
                    1.0f + static_cast<float>(glm::length(transform.pos - previous.prevPos)) * 0.1f;
            }
        }

        void swimLikeSquid(Query<Read<Actor>, Read<Immersion>, ReadWrite<SquidSwim>> squids) {
            const auto pickSpeed = [] {
                return 0.2f / (std::generate_canonical<float, 24>(dice()) + 1.0f);
            };
            for (const auto [actor, squid, immersion, swim] : squids.each()) {
                swim.prevTentacles = swim.tentacles;
                swim.prevSwimRoll = swim.swimRoll;
                if (swim.strokeSpeed == 0.0f) {
                    swim.strokeSpeed = pickSpeed();
                }
                const float pace = squid.Has(flag::Baby) ? 1.75f : 1.0f;
                swim.strokePhase += swim.strokeSpeed * pace;
                if (swim.strokePhase > 2.0f * kPi) {
                    swim.strokePhase -= 2.0f * kPi;
                    if (dice()() % 10 == 0) {
                        swim.strokeSpeed = pickSpeed();
                    }
                }
                if (!immersion.inWater) {
                    swim.tentacles = std::abs(std::sin(swim.strokePhase)) * kPi * 0.25f;
                    swim.rollSpeed = pace;
                    continue;
                }
                const float stroke = swim.strokePhase / kPi;
                swim.tentacles = stroke < 1.0f ? std::sin(stroke * stroke * kPi) * kPi * 0.25f : 0.0f;
                swim.rollSpeed = stroke >= 1.0f   ? swim.rollSpeed * 0.99f
                                 : stroke > 0.75f ? 1.0f
                                                  : swim.rollSpeed * 0.8f;
                swim.swimRoll += swim.rollSpeed * kPi * 1.5f;
            }
        }

        void shakeWolves(Query<Read<Actor>, ReadWrite<WolfPose>> wolves) {
            for (const auto [actor, wolf, pose] : wolves.each()) {
                pose.prevHeadRoll = pose.headRoll;
                pose.headRoll += ((wolf.Has(flag::Interested) ? 1.0f : 0.0f) - pose.headRoll) * 0.4f;
                if (!pose.shaking && pose.shake == 0.0f) {
                    continue;
                }
                if (pose.shake >= 2.0f) {
                    pose.shaking = false;
                    pose.shake = pose.prevShake = 0.0f;
                } else {
                    pose.prevShake = pose.shake;
                    pose.shake += 0.05f;
                }
            }
        }

        void posePandas(Query<Read<Actor>, ReadWrite<PandaPose>> pandas) {
            for (const auto [actor, panda, pose] : pandas.each()) {
                const bool sits = panda.Has(flag::Sitting) != panda.Has(flag::TransitionSitting);
                approach(pose.sitting, pose.prevSitting, sits, 0.15f, 0.19f);
                approach(pose.lying, pose.prevLying, panda.Has(flag::LayingDown), 0.15f, 0.19f);
                pose.sneezeTicks = panda.Has(flag::Sneezing) ? pose.sneezeTicks + 1 : 0;
                pose.rollTicks = panda.Has(flag::Rolling) ? pose.rollTicks + 1 : 0;
            }
        }

        void rearBears(Query<Read<Actor>, ReadWrite<StandUp>, Without<HorseTail>> bears) {
            for (const auto [actor, bear, pose] : bears.each()) {
                pose.prevStanding = pose.standing;
                pose.standing =
                    std::clamp(pose.standing + (bear.Has(flag::Rearing) ? 1.0f : -1.0f), 0.0f, 6.0f);
            }
        }

        void rearHorses(Query<Read<Actor>, ReadWrite<StandUp>, ReadWrite<HorseTail>> horses) {
            for (const auto [actor, horse, pose, tail] : horses.each()) {
                if (dice()() % 200 == 0) {
                    tail.tailTicks = 1;
                }
                if (tail.tailTicks > 0) {
                    tail.tailTicks = tail.tailTicks < 8 ? tail.tailTicks + 1 : 0;
                }
                const float x = pose.prevStanding = pose.standing;
                pose.standing = horse.Has(flag::Rearing)
                                    ? std::min(x + (1.0f - x) * 0.4f + 0.05f, 1.0f)
                                    : std::max(x + (0.8f * x * x * x - x) * 0.6f - 0.05f, 0.0f);
            }
        }

        void graze(Query<ReadWrite<Grazing>> sheep) {
            for (const auto [actor, grazing] : sheep.each()) {
                grazing.grazeTicks = std::max(grazing.grazeTicks - 1, 0);
            }
        }

        void raiseArms(Query<Read<Actor>, ReadWrite<RaisedArms>> villagers) {
            for (const auto [actor, villager, arms] : villagers.each()) {
                // The game moves them by 0.1 per drawn frame, 60 frames a second.
                approach(arms.raisedArms, arms.prevRaisedArms, villager.Has(flag::TradeInterest), 0.3f, 0.3f);
            }
        }

        void strokePaddles(Query<ReadWrite<BoatStroke>> boats) {
            for (const auto [actor, stroke] : boats.each()) {
                stroke.prevRowTime = stroke.rowTime;
                stroke.rowTime = stroke.sentRowTime;
            }
        }

        void settleHitVehicles(Query<ReadWrite<VehicleHit>> vehicles) {
            for (const auto [actor, hit] : vehicles.each()) {
                hit.hitTicks = std::max(hit.hitTicks - 1, 0);
                hit.integrity = std::min(hit.integrity + 1, 40);
            }
        }

        void feelFluids(Query<Read<Transform>, Read<CollisionBox>, ReadWrite<Immersion>> actors,
                        Shared<BlockCollision> blocks) {
            for (const auto [actor, transform, box, immersion] : actors.each()) {
                const auto fluids =
                    blocks->terrain.FluidsAt(transform.pos, box.boxWidth * 0.5, box.boxHeight);
                immersion = {fluids.water, fluids.lava};
            }
        }

        constexpr System systems[]{
            system<flapWings>,         system<flapDragonWings>, system<lieDown>,     system<swimLikeFish>,
            system<feelFluids>,        system<swimLikeSquid>,   system<shakeWolves>, system<posePandas>,
            system<rearBears>,         system<rearHorses>,      system<graze>,       system<raiseArms>,
            system<settleHitVehicles>, system<strokePaddles>,   system<followRails>,
        };
    }

    void poseAnimals(entt::registry& world) {
        run(systems, world);
    }
}
