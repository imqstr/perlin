#pragma once

#include <cstdint>
#include <string_view>

namespace perlin::entity {
    enum class ActorModel : uint8_t { Rig, FallingBlock, PrimedTnt, ExperienceOrb, Painting, ItemFrame };
    enum class Mount : uint8_t { Seat, OtherVehicle, Boat, ChestBoat, Minecart, CargoMinecart };

    // How one entity type is drawn in one edition.
    struct ActorLook {
        ActorModel model = ActorModel::Rig;
        Mount mount = Mount::Seat;
        double playerSeatDrop = 0.6;
        bool facesCamera = false;
        bool lodges = false;
        bool blobShadow = true;
        bool labelAtSentHeight = false;
        bool labelWhileHidden = false;
        bool fishingLine = false;
        bool lightning = false;
        bool watchesTarget = false;

        bool nativeActions = false;
        bool crowdPose = false;
        bool centredOnCarrier = false;
        bool predictedFlight = false;

        // The block that a minecart carries, and its height in sixteenths of a block.
        std::string_view cargo;
        int cargoHeight = 6;

        bool Vehicle() const {
            return mount != Mount::Seat;
        }
        bool Block() const {
            return model == ActorModel::FallingBlock || model == ActorModel::PrimedTnt;
        }
        bool WallHung() const {
            return model == ActorModel::Painting || model == ActorModel::ItemFrame;
        }
    };

    ActorLook ResolveActorLook(std::string_view type, bool javaEdition);
}
