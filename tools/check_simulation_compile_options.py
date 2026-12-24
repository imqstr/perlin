#!/usr/bin/env python3
"""Check the generated compiler commands for simulation floating-point rules."""

import argparse
import json
from pathlib import Path
import shlex
import sys


SOURCES = (
    "src/world/movement/PlayerPhysics.cpp",
    "src/world/movement/PlayerCollision.cpp",
    "src/client/systems/actor/EntityMotion.cpp",
    "src/client/systems/actor/system/java/BoatRowingSystem.cpp",
    "src/client/systems/actor/system/shared/DroppedItemSystem.cpp",
    "src/client/systems/actor/system/bedrock/FallingSystem.cpp",
    "src/client/systems/actor/system/bedrock/ProjectileSystem.cpp",
    "src/client/systems/actor/system/shared/FallingMotion.cpp",
    "src/client/systems/actor/system/java/FallingSystem.cpp",
    "src/client/systems/actor/system/java/ProjectileSystem.cpp",
    "src/client/systems/actor/system/shared/ProjectileFlight.cpp",
    "src/client/systems/actor/system/shared/InterpolationSystem.cpp",
    "src/client/systems/actor/system/shared/SquishSystem.cpp",
    "src/client/systems/actor/system/shared/StartTickSystem.cpp",
    "src/client/systems/actor/ProjectileMotion.cpp",
    "src/client/systems/actor/RayBox.cpp",
    "src/client/systems/player/LocalPlayer.cpp",
    "src/client/systems/player/Riding.cpp",
    "src/client/systems/player/DrivenVehicle.cpp",
    "src/client/systems/player/VehiclePose.cpp",
    "src/client/systems/player/system/bedrock/vehicle/Buoyancy.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatPaddleSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatFrictionSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatControlSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatMoveSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatGravitySystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/BoatBuoyancySystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/HorseJumpChargeSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/HorseTurnSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/HorseTravelInputSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/HorseJumpActionSystem.cpp",
    "src/client/systems/player/system/bedrock/vehicle/HorseBuoyancySystem.cpp",
    "src/client/systems/player/PlayerCorrections.cpp",
    "src/client/systems/player/correction/AttributeCorrection.cpp",
    "src/client/systems/player/correction/EffectCorrection.cpp",
    "src/client/systems/player/correction/MovementFlagCorrection.cpp",
    "src/client/systems/player/correction/PositionCorrection.cpp",
    "src/client/systems/player/correction/Replay.cpp",
    "src/client/systems/player/correction/UpcomingUpdates.cpp",
    "src/client/systems/player/JavaMovement.cpp",
    "src/client/systems/player/system/java/HorseJumpSystem.cpp",
    "src/client/systems/player/system/java/BoatSystem.cpp",
    "src/client/systems/player/system/java/GlideSystem.cpp",
    "src/client/systems/player/system/java/RestSystem.cpp",
    "src/client/systems/player/system/java/SeatSystem.cpp",
    "src/client/systems/player/system/java/SprintSystem.cpp",
    "src/client/systems/player/system/java/PistonPush1201System.cpp",
    "src/client/systems/player/system/java/LidPush.cpp",
    "src/client/systems/player/system/java/MovementTick.cpp",
    "src/client/systems/multiplayer/session/World.cpp",
    "src/client/systems/player/system/java/AccelerationSystem.cpp",
    "src/client/systems/player/system/java/BlockContactSystem.cpp",
    "src/client/systems/player/system/java/BlockEscapeSystem.cpp",
    "src/client/systems/player/system/java/CollisionSystem.cpp",
    "src/client/systems/player/system/java/DragSystem.cpp",
    "src/client/systems/player/system/java/FluidExitSystem.cpp",
    "src/client/systems/player/system/java/GlideTravelSystem.cpp",
    "src/client/systems/player/system/java/GravitySystem.cpp",
    "src/client/systems/player/system/java/JumpSystem.cpp",
    "src/client/systems/player/system/java/LadderSystem.cpp",
    "src/client/systems/player/system/java/LandingSystem.cpp",
    "src/client/systems/player/system/java/LavaSystem.cpp",
    "src/client/systems/player/system/java/MoveInputSystem.cpp",
    "src/client/systems/player/system/java/PoseSystem.cpp",
    "src/client/systems/player/system/java/StrideSystem.cpp",
    "src/client/systems/player/system/java/WalkDistanceSystem.cpp",
    "src/client/systems/player/system/java/WaterSystem.cpp",
    "src/client/systems/player/BedrockMovement.cpp",
    "src/client/systems/player/system/bedrock/decision/CameraSteeringSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/AccelerationSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/AirDragSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/BlockSlowdownSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/BubbleColumnSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/ClimbingSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/CollisionSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/FlightTravelSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/FluidContactSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/FluidDragSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/FootingSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/GlideTravelSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/GravitySystem.cpp",
    "src/client/systems/player/system/bedrock/travel/HoneySystem.cpp",
    "src/client/systems/player/system/bedrock/travel/InsideBlockSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/JumpSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/JumpTriggerSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/LandingSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/LevitationSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/LiquidCurrentSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/LiquidExitSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/MoveInputSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/MoveRequestSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/MoveSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/PoseSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/ScaffoldingSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/SneakEdgeSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/SneakSpeedSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/SpinAttackSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/StepUpSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/StickySurfaceSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/SwimSteeringSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/TravelIntentSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/TravelStartSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/WaterContactSystem.cpp",
    "src/client/systems/player/system/bedrock/travel/FreezingSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/HeadInWaterSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/ItemUseSlowdownSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/LookHeightSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/OpenAboveSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/SprintIntentSystem.cpp",
    "src/client/systems/player/system/bedrock/decision/SwimIntentSystem.cpp",
    "src/client/systems/multiplayer/java/shared/packets/Dispatch.cpp",
    "src/client/systems/multiplayer/java/shared/PlayState.cpp",
    "src/client/systems/multiplayer/java/shared/packets/Player.cpp",
    "src/client/systems/multiplayer/java/shared/packets/Entities.cpp",
    "src/client/systems/multiplayer/java/shared/packets/World.cpp",
    "src/client/systems/multiplayer/java/shared/packets/Interface.cpp",
    "src/client/systems/multiplayer/java/Session.cpp",
    "src/client/systems/multiplayer/java/1.8.9/Session.cpp",
    "src/client/systems/multiplayer/java/1.12.2/Session.cpp",
    "src/client/systems/multiplayer/java/1.12.2/Play.cpp",
    "src/world/movement/java/InteractionRules.cpp",
    "src/world/movement/java/1.20.1/Physics.cpp",
    "src/world/movement/java/1.20.1/Pistons.cpp",
    "src/network/java/1.20.1/Java1201.cpp",
    "src/util/java/1.20.1/Java1201Traits.cpp",
    "src/client/systems/multiplayer/java/1.20.1/Session.cpp",
    "src/client/systems/multiplayer/java/1.20.1/JavaSession1201.cpp",
    "src/client/systems/multiplayer/java/1.20.1/JavaSession1201Play.cpp",
    "src/client/systems/multiplayer/java/1.20.1/JavaSession1201Send.cpp",
    "src/client/systems/multiplayer/java/1.20.1/JavaSession1201World.cpp",
    "src/client/systems/multiplayer/java/shared/InventoryActions.cpp",
    "src/client/systems/multiplayer/java/shared/PlayerActions.cpp",
    "src/client/systems/multiplayer/java/shared/WorldActions.cpp",
    "src/client/systems/player/PlayerFov.cpp",
    "src/client/systems/player/HeldBuild.cpp",
    "src/client/systems/camera/CameraEffects.cpp",
    "src/client/systems/resources/BlockOffsetDefinition.cpp",
    "src/client/systems/resources/BlockBoxDefinition.cpp",
)


def validate(database):
    seen = set()
    failures = []
    checked = 0
    for entry in database:
        path = str(entry["file"]).replace("\\", "/")
        source = next((name for name in SOURCES if path.endswith("/" + name) or path == name), None)
        if source is None:
            continue
        seen.add(source)
        command = entry.get("arguments")
        if command is None:
            # Windows paths need their backslashes retained; compiler switches
            # are separate tokens in both Ninja compile-database formats.
            text = entry["command"]
            windows = "clang-cl" in text.lower() or "cl.exe" in text.lower()
            command = shlex.split(text, posix=not windows)
        flags = [arg.strip('"').lower() for arg in command]
        fp_modes = [arg for arg in flags if arg in ("/fp:strict", "/fp:precise", "/fp:fast")]
        if fp_modes:
            valid = fp_modes[-1] == "/fp:strict"
        else:
            fast_modes = [arg for arg in flags if arg in ("-ffast-math", "-fno-fast-math", "-ofast")]
            contracts = [arg for arg in flags if arg.startswith("-ffp-contract=")]
            valid = bool(fast_modes and fast_modes[-1] == "-fno-fast-math" and
                         contracts and contracts[-1] == "-ffp-contract=off")
        checked += 1
        if not valid:
            failures.append({"source": source, "reason": "strict floating-point options missing or superseded"})
    failures.extend({"source": name, "reason": "missing from compile database"}
                    for name in sorted(set(SOURCES) - seen))
    return {"checked_commands": checked, "checked_sources": len(seen), "failures": failures}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compile_commands", type=Path)
    args = parser.parse_args()
    result = validate(json.loads(args.compile_commands.read_text(encoding="utf-8")))
    print(json.dumps(result, indent=2))
    return 1 if result["failures"] else 0


if __name__ == "__main__":
    sys.exit(main())
