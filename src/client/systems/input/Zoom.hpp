#pragma once
#include "client/systems/config/Options.hpp"
#include "client/systems/input/LookDelta.hpp"

#include <algorithm>
#include <cmath>

namespace perlin {
    class Zoom {
    public:
        explicit Zoom(const ZoomSettings& settings) : cfg(settings), level(settings.level) {}

        void SetConfig(const ZoomSettings& settings) {
            if (settings.level != cfg.level)
                level = settings.level;
            cfg = settings;
        }

        LookDelta Update(float frameSeconds, bool held, float scroll, LookDelta raw) {
            UpdateMagnification(frameSeconds, held, scroll);
            // At normal FOV, flush pending motion immediately to avoid input lag.
            const bool magnified = active && factor < kCinematicThreshold;
            if (!magnified || !cfg.cinematic || cfg.smoothing <= 0.0f) {
                const float scale = active ? SensitivityScale() : 1.0f;
                LookDelta out{raw.yaw * scale + poolYaw, raw.pitch * scale + poolPitch};
                poolYaw = poolPitch = 0.0f;
                return out;
            }
            const float scale = SensitivityScale();
            poolYaw += raw.yaw * scale;
            poolPitch += raw.pitch * scale;
            const float fraction = 1.0f - std::exp(-frameSeconds * cfg.smoothing);
            LookDelta out{poolYaw * fraction, poolPitch * fraction};
            poolYaw -= out.yaw;
            poolPitch -= out.pitch;
            return out;
        }

        float Fov(float baseDegrees) const {
            constexpr float unzoomedThreshold = 0.999f;
            if (factor >= unzoomedThreshold)
                return baseDegrees;
            constexpr float radiansPerDegree = 0.017453292519943295f;
            constexpr float degreesPerRadian = 57.29577951308232f;
            const float half = baseDegrees * 0.5f * radiansPerDegree;
            return 2.0f * std::atan(std::tan(half) * factor) * degreesPerRadian;
        }
        bool Active() const {
            return active;
        }

    private:
        static constexpr float kWidestScrollLevel = 0.9f;
        static constexpr float kLevelResponsePerSecond = 16.0f;
        static constexpr float kInstantSeconds = 0.0001f;
        static constexpr float kCinematicThreshold = 0.97f;

        float SensitivityScale() const {
            return cfg.scaleSensitivity ? std::clamp(factor, 0.05f, 1.0f) : 1.0f;
        }

        void UpdateMagnification(float frameSeconds, bool held, float scroll) {
            // Limit scroll-out to avoid cinematic smoothing without magnification.
            const float widest = std::max(cfg.minLevel, std::min(cfg.maxLevel, kWidestScrollLevel));
            if (held && !wasHeld && cfg.resetOnPress)
                level = cfg.level;
            level = std::clamp(level, cfg.minLevel, widest);
            wasHeld = held;
            if (held && scroll != 0.0f)
                level = std::clamp(level * std::pow(1.0f - cfg.scrollStep, scroll), cfg.minLevel, widest);
            shownLevel += (level - shownLevel) * (1.0f - std::exp(-frameSeconds * kLevelResponsePerSecond));
            if (!active)
                shownLevel = level;

            const float seconds = held ? cfg.inSeconds : cfg.outSeconds;
            const float step = seconds <= kInstantSeconds ? 1.0f : frameSeconds / seconds;
            progress = std::clamp(progress + (held ? step : -step), 0.0f, 1.0f);
            const float eased = Ease(progress);
            factor = std::exp(std::log(std::max(shownLevel, 1e-4f)) * eased);
            active = progress > 0.0f;
        }

        float Ease(float t) const {
            const std::string& easing = cfg.easing;
            if (easing == "linear")
                return t;
            if (easing == "cubic")
                return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.0f) / 2;
            if (easing == "quint")
                return t < 0.5f ? 16 * t * t * t * t * t : 1 - std::pow(-2 * t + 2, 5.0f) / 2;
            if (easing == "sine")
                return -(std::cos(3.14159265f * t) - 1) / 2;
            return t * t * (3 - 2 * t);
        }

        ZoomSettings cfg;
        float level;
        float shownLevel = 1.0f;
        float progress = 0.0f;
        float factor = 1.0f;
        bool wasHeld = false;
        bool active = false;
        float poolYaw = 0.0f, poolPitch = 0.0f;
    };
}
