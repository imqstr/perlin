#include "client/systems/multiplayer/java/VersionActions.hpp"

#include <utility>

namespace perlin::java {
    namespace {
        constexpr VersionActions actions189{
            .decode = &PlayPackets::DecodeNumbered,
            .send = &PlayPackets::SendShared,
            .ride = &PlayerActions::Ride189,
            .use = &PlayerActions::Use189,
            .useInAir = &PlayerActions::UseWithoutTarget,
            .predictPlace = &WorldActions::PlaceNow,
            .sendClick = &InventoryActions::SendNumberedClick,
            .canFetchPack = &Screens::CanFetchLegacyPack,
            .downloadPack = &Screens::DownloadLegacyPack,
        };

        constexpr VersionActions actions1122{
            .decode = &PlayPackets::DecodeNumbered,
            .send = &PlayPackets::SendShared,
            .ride = &PlayerActions::Ride1122,
            .use = &PlayerActions::Use1122,
            .useInAir = &PlayerActions::UseWithoutTarget,
            .predictPlace = &WorldActions::PlaceNow,
            .sendClick = &InventoryActions::SendNumberedClick,
            .canFetchPack = &Screens::CanFetchLegacyPack,
            .downloadPack = &Screens::DownloadLegacyPack,
        };

        constexpr VersionActions actions1201{
            .decode = &PlayPackets::Decode1201,
            .send = &PlayPackets::Send1201,
            .ride = &PlayerActions::Ride1201,
            .use = &PlayerActions::Use1201,
            .useInAir = &PlayerActions::UseInAir1201,
            .predictPlace = &WorldActions::PlaceInSequence,
            .sendClick = &InventoryActions::SendPredictedClick,
            .canFetchPack = &Screens::CanFetchPack1201,
            .downloadPack = &Screens::DownloadPack1201,
        };
    }

    const VersionActions& ActionsFor(Version version) {
        switch (version) {
        case Version::Release189:
            return actions189;
        case Version::Release1122:
            return actions1122;
        case Version::Release1201:
            return actions1201;
        }
        std::unreachable();
    }
}
