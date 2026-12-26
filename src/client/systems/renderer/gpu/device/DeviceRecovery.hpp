#pragma once

#include "client/systems/renderer/gpu/device/SafeMode.hpp"
#include <conduit/render_profile.hpp>
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

namespace perlin::gpu {
    inline bool ConservativeD3D12(conduit::api api, int resets) {
        return api == conduit::api::d3d12 && resets > 0;
    }

    inline conduit::present_mode WindowPresentMode(bool vsync, bool tearing) {
        if (vsync)
            return conduit::present_mode::fifo;
        return tearing ? conduit::present_mode::immediate : conduit::present_mode::mailbox;
    }

    struct WindowPresentation {
        conduit::present_mode mode;
        uint32_t framesInFlight;
    };

    inline WindowPresentation InitialWindowPresentation(bool vsync, const conduit::render_profile& profile,
                                                        bool recovering) {
        // Recovery limits queued GPU work independently of DXGI's sync interval.
        return {WindowPresentMode(vsync, profile.tearing),
                recovering ? 1u : std::max(1u, profile.frames_in_flight)};
    }

    // Only penalize the lost device during the reset window. Never write this
    // temporary selection weight to the persistent startup failure history.
    inline std::vector<conduit::known_failure> RecoveryFailures(std::vector<conduit::known_failure> failures,
                                                                const std::filesystem::path& dataDir,
                                                                int resets) {
        if (resets <= 0)
            return failures;
        std::ifstream marker(dataDir / kResetMarker);
        int count;
        std::string id;
        conduit::known_failure lost;
        if (marker >> count >> id >> lost.vendor_id >> lost.device_id >> lost.driver_version) {
            lost.api = conduit::api_from_id(id);
            if (lost.api != conduit::api::none) {
                lost.count = 2; // Conduit's threshold for preferring another candidate.
                failures.push_back(lost);
            }
        }
        return failures;
    }
}
