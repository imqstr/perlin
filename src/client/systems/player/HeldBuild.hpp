#pragma once
#include "world/movement/PlayerPhysics.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::heldbuild {

    struct Target {
        glm::ivec3 support{};
        int face = 0;
    };

    struct Hit {
        bool block = false;
        Target target;
        glm::vec3 point{};

        bool assist = false;
    };

    class HeldBuild {
    public:
        void Start(uint64_t simulationTick, bool reachedBlock);

        void Stop();

        std::optional<Target> Next(const Hit& hit, glm::vec3 eye, glm::vec3 velocity, glm::vec3 moved,
                                   bool sneaking, int64_t nowNs, uint64_t simulationTick,
                                   const std::function<bool(glm::ivec3)>& canBuildOver,
                                   bool creative = false);

        // A repeat that is due but neither builds nor uses a block counts as refused.
        void Built(glm::ivec3 cell, bool snappable, int64_t nowNs, bool fromRepeat, glm::dvec3 clicked = {});

        // The click opened or turned the block instead of building.
        void Used(int64_t nowNs, bool fromRepeat, glm::dvec3 clicked = {});

        // Blocks that turn keep the point of the first click of the held button, so that a line of
        // upper slabs stays one.
        glm::dvec3 ClickPoint(glm::dvec3 hit, bool turns) const {
            return turns && hasLastBuilt ? firstClick : hit;
        }

        // What the first click of the held button did decides what the next ones may do.
        bool MayBuild() const {
            return purpose != Purpose::Use;
        }
        bool BuildsOnUsableBlocks() const {
            return purpose == Purpose::Build;
        }

    private:
        enum class Purpose { None, Use, Build };

        struct Attempt {
            glm::ivec3 cell{};
            bool continuesLine = false;
            bool hadBuilt = false;
        };

        void Settle(bool succeeded);
        void Remember(int64_t nowNs, bool fromRepeat, glm::dvec3 clicked);
        int64_t DelayNs(glm::vec3 moved, bool sneaking, bool creative) const;

        std::optional<uint64_t> lastAttemptTick;
        Purpose purpose = Purpose::None;
        bool lastInteractive = false;
        bool lastSnappable = false;
        bool hasDirection = false;
        bool hasLastBuilt = false;
        glm::ivec3 lastBuilt{};
        glm::ivec3 nextBuild{};
        glm::ivec3 lineStep{};
        int continueFacing = 0;
        glm::dvec3 firstClick{};

        int64_t lastBuildNs = 0;
        int64_t nextBuildNs = 0;
        std::optional<Attempt> attempt;
    };

    int FacingFromVec(glm::vec3 v);
    std::optional<int> BridgeFace(glm::dvec3 look);
    // Whether a block with this state keeps the point of the first click.
    bool TurnsWithClick(std::string_view stateName);

    bool IsSnappable(const std::string& blockName, const std::vector<physics::Box>& shape);

    bool OverlapsBody(glm::ivec3 cell, const std::vector<physics::Box>& shape, const physics::Box& body);

    bool SegmentHitsCell(glm::vec3 a, glm::vec3 b, glm::ivec3 cell);
}
