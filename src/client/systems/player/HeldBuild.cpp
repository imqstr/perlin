#include "client/systems/player/HeldBuild.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace perlin::heldbuild {
    namespace {
        const glm::ivec3 kFaceNormal[6] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                           {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};

        bool Contains(const std::string& s, const char* part) {
            return s.contains(part);
        }
    }

    std::optional<int> BridgeFace(glm::dvec3 look) {
        if (look.y >= -0.7 || std::max(std::abs(look.x), std::abs(look.z)) < 1e-6)
            return std::nullopt;
        if (std::abs(look.x) > std::abs(look.z))
            return look.x < 0 ? 4 : 5;
        return look.z < 0 ? 2 : 3;
    }

    glm::dvec3 FaceCenter(const Target& target) {
        const auto normal = kFaceNormal[std::clamp(target.face, 0, 5)];
        return glm::dvec3(target.support) + glm::dvec3(0.5) + glm::dvec3(normal) * 0.5;
    }

    int FacingFromVec(glm::vec3 v) {
        const float ax = std::fabs(v.x), ay = std::fabs(v.y), az = std::fabs(v.z);

        if (ay > ax && ay > az)
            return v.y > 0.0f ? 1 : 0;
        if (ax > ay && ax > az)
            return v.x > 0.0f ? 5 : 4;
        return v.z > 0.0f ? 3 : 2;
    }

    bool IsSnappable(const std::string& name, const std::vector<physics::Box>& shape) {
        if (Contains(name, "stairs") || Contains(name, "slab") || Contains(name, "fence") ||
            Contains(name, "_wall") || Contains(name, "glass_pane") || Contains(name, "iron_bars"))
            return true;
        return shape.size() == 1 && shape[0].x0 <= 1e-6 && shape[0].y0 <= 1e-6 && shape[0].z0 <= 1e-6 &&
               shape[0].x1 >= 1.0 - 1e-6 && shape[0].y1 >= 1.0 - 1e-6 && shape[0].z1 >= 1.0 - 1e-6;
    }

    bool SegmentHitsCell(glm::vec3 a, glm::vec3 b, glm::ivec3 cell) {
        const glm::vec3 lo(cell), hi = lo + 1.0f;
        const glm::vec3 d = (b - a) * 0.5f;
        const glm::vec3 c = (a + d) - (hi + lo) * 0.5f;
        const glm::vec3 e = (hi - lo) * 0.5f;
        const glm::vec3 ad = glm::abs(d);
        if (std::fabs(c.x) > ad.x + e.x || std::fabs(c.y) > ad.y + e.y || std::fabs(c.z) > ad.z + e.z)
            return false;
        constexpr float kSlack = 0.0001f;
        if (std::fabs(d.y * c.z - c.y * d.z) > (ad.y * e.z + e.y * ad.z) + kSlack)
            return false;
        if (std::fabs(d.z * c.x - d.x * c.z) > (ad.z * e.x + ad.x * e.z) + kSlack)
            return false;
        return std::fabs(d.x * c.y - d.y * c.x) <= (ad.x * e.y + ad.y * e.x) + kSlack;
    }

    bool OverlapsBody(glm::ivec3 cell, const std::vector<physics::Box>& shape, const physics::Box& body) {

        constexpr double kEpsilon = 1e-4;
        const physics::Box inner{body.x0 + kEpsilon, body.y0 + kEpsilon, body.z0 + kEpsilon,
                                 body.x1 - kEpsilon, body.y1 - kEpsilon, body.z1 - kEpsilon};
        for (const physics::Box& b : shape)
            if (b.Offset(cell.x, cell.y, cell.z).Intersects(inner))
                return true;
        return false;
    }

    void HeldBuild::Start(uint64_t simulationTick, bool reachedBlock) {

        lastAttemptTick = simulationTick;
        pendingLine = replacedSupport = false;
        if (!reachedBlock)
            return;
        lastInteractive = lastSnappable = false;
        hasDirection = hasLastBuilt = false;
    }

    void HeldBuild::Stop() {
        hasDirection = hasLastBuilt = false;
        pendingLine = replacedSupport = false;
    }

    namespace {

        float SpeedSquared(glm::vec3 moved) {
            const float x = 20.0f * moved.x, y = moved.y * 20.0f, z = moved.z * 20.0f;
            const float xy = y * y + x * x;
            return z * z + xy;
        }
    }

    int64_t HeldBuild::DelayNs(glm::vec3 moved, bool sneaking, bool advancing) const {
        const float speedSq = SpeedSquared(moved);
        const bool lineless = lastSnappable && !hasDirection && !advancing;
        float delay = 300.0f;
        if (!sneaking && !lastInteractive && !lineless)
            delay = speedSq > 0.0f ? std::min(900.0f / std::sqrt(speedSq), 180.0f) : 200.0f;

        // The first repeat after a click waits longer, so a click held a little past the repeat
        // interval places one block rather than two.
        if (afterClick && !advancing)
            delay = std::max(delay, 350.0f);
        return static_cast<int64_t>(static_cast<int>(delay)) * 1000000;
    }

    std::optional<Target> HeldBuild::Next(const Hit& hit, glm::vec3 eye, glm::vec3 velocity, glm::vec3 moved,
                                          bool sneaking, int64_t nowNs, uint64_t simulationTick,
                                          const std::function<bool(glm::ivec3)>& canBuildOver) {
        pendingLine = replacedSupport = false;
        if (lastAttemptTick == simulationTick)
            return std::nullopt;
        lastAttemptTick = simulationTick;

        Target click;
        if (hit.block && hit.assist) {
            // The ray misses the world by design. The supporting block advances under the player.
            click = hit.target;
            if (hasLastBuilt && click.support + kFaceNormal[std::clamp(click.face, 0, 5)] == lastBuilt)
                return std::nullopt;
            if (hasDirection && (click.support != lastBuilt || click.face != continueFacing))
                hasDirection = false;
        } else if (hasDirection && lastSnappable) {
            if (!SegmentHitsCell(eye, hit.point, nextBuild))
                return std::nullopt;
            click = {nextBuild - direction, continueFacing};
        } else if (hit.block) {
            click = hit.target;
            const float xy = velocity.x * velocity.x + velocity.y * velocity.y;
            if (lastSnappable && !hasDirection && hasLastBuilt &&
                velocity.z * velocity.z + xy > 0.0099999998f) {

                const int face = FacingFromVec(velocity);
                click = {sneaking ? hit.target.support : lastBuilt, face};
            }
        } else {
            return std::nullopt;
        }

        const bool replaces = canBuildOver(click.support);
        if (replaces)
            click.face = 1;
        const glm::ivec3 cell =
            replaces ? click.support : click.support + kFaceNormal[std::clamp(click.face, 0, 5)];
        // Once we have walked onto the last block, waiting out the initial click delay
        // can take longer than walking across the entire block.
        const bool advancing = hit.assist && hit.block && hasLastBuilt && lastSnappable &&
                               click.support == lastBuilt && !sneaking && !replaces &&
                               (moved.x != 0.0f || moved.z != 0.0f);
        const int64_t deadline = lastBuildNs + DelayNs(moved, sneaking, advancing);
        if (deadline >= nowNs)
            return std::nullopt;

        nextBuildNs = SpeedSquared(moved) > 0.0f ? std::max(deadline, nowNs - 180000000) : nowNs;
        replacedSupport = replaces;
        if (sneaking || !lastSnappable)
            return click;

        if (!hasDirection && hasLastBuilt) {
            const glm::ivec3 d = cell - lastBuilt;
            if (std::abs(d.x) + std::abs(d.y) + std::abs(d.z) == 1) {
                hasDirection = true;
                nextBuild = cell;
                direction = d;
                continueFacing = FacingFromVec(glm::vec3(d));
            }
        }
        pendingLine = hasDirection && cell == nextBuild;
        return click;
    }

    void HeldBuild::Built(const Target& clicked, glm::ivec3 cell, bool snappable, bool interactive,
                          int64_t nowNs, bool fromRepeat) {
        if (fromRepeat && pendingLine)
            nextBuild += direction;
        lastInteractive = interactive;
        lastSnappable = !interactive && snappable;

        lastBuilt = fromRepeat && replacedSupport ? clicked.support + glm::ivec3(0, 1, 0) : cell;
        hasLastBuilt = true;
        lastBuildNs = fromRepeat ? nextBuildNs : nowNs;
        afterClick = !fromRepeat;
        pendingLine = replacedSupport = false;
    }
}
