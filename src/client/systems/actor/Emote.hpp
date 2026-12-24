#pragma once

#include "client/systems/actor/EmoteCatalog.hpp"
#include "util/SimClock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <glm/vec3.hpp>
#include <numbers>
#include <optional>

namespace perlin::emotes {
    struct Playback {
        using Time = SimClock::clock::time_point;
        Id id = Id::None;
        Time started{};
        std::optional<Time> stopped;

        float Seconds(Time now) const {
            return std::chrono::duration<float>(now - started).count();
        }

        bool Active(Time now) const {
            const auto* clip = Find(id);
            return clip && now >= started && now - started < std::chrono::milliseconds(clip->ticks * 50) &&
                   Remaining(now) > 0;
        }

        // A stopped emote fades for a tenth of a second.
        float Remaining(Time now) const {
            return stopped ? 1 - std::chrono::duration<float>(now - *stopped).count() / 0.1f : 1.0f;
        }

        bool Start(Id next, Time now) {
            if (!Find(next) || Active(now))
                return false;
            id = next;
            started = now;
            stopped.reset();
            return true;
        }

        // A tick that moves the player to a side ends the emote.
        void Move(glm::dvec3 step, Time now) {
            if (std::max(std::abs(step.x), std::abs(step.z)) >= 0.02)
                Stop(now);
        }

        void Stop(Time now) {
            if (!stopped && Active(now))
                stopped = now;
        }
    };

    struct Pose {
        float weight = 0;
        glm::vec3 rightArm{}, leftArm{}, head{}, body{}, rightLeg{}, leftLeg{};
        float rise = 0;
        bool wave = false;

        void Blend(glm::vec3& right, glm::vec3& left, glm::vec3& look, glm::vec3& torso, glm::vec3& rightFoot,
                   glm::vec3& leftFoot, float unitsPerDegree = 1.f) const {
            const auto blend = [&](glm::vec3& joint, glm::vec3 target) {
                joint += (target * unitsPerDegree - joint) * weight;
            };
            blend(right, rightArm);
            if (wave) {
                look.z += head.z * unitsPerDegree * weight;
                return;
            }
            blend(left, leftArm);
            blend(look, head);
            blend(torso, body);
            blend(rightFoot, rightLeg);
            blend(leftFoot, leftLeg);
        }
    };

    Pose Sample(const Playback& playback, Playback::Time now);
}
