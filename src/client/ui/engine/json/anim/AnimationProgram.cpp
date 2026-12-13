#include "client/ui/engine/json/anim/AnimationProgram.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutAxis.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec4.hpp>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    std::string animationText(const DefValue& value) {
        return value.string() ? *value.string() : std::string{};
    }
    double animationSeconds(const DefValue& value, double fallback) {
        double n{};
        if (auto i = std::get_if<std::int64_t>(value.scalar()))
            n = static_cast<double>(*i);
        else if (auto d = std::get_if<double>(value.scalar()))
            n = *d;
        else
            return fallback;
        return std::isfinite(n) && std::abs(n) <= std::numeric_limits<float>::max() ? n : fallback;
    }
    float animationNumber(const DefValue& value, float fallback) {
        return static_cast<float>(animationSeconds(value, fallback));
    }
    std::optional<UiCurve> animationCurve(std::string_view name, const UiBehaviourSwitches& switches) {
        if (name.size() > 32) return UiCurve::Linear;
        std::string lower(name);
        for (char& c : lower)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (lower == "spring") return switches.mSpringElasticApproximation ? UiCurve::Spring : UiCurve::Linear;
        constexpr std::array<std::string_view, 10> families{ "sine", "cubic", "quart",  "quint", "expo",
                                                             "circ", "back",  "bounce", "quad",  "elastic" };
        constexpr std::array<std::string_view, 3> forms{ "in_", "out_", "in_out_" };
        std::string_view normalized = lower;
        for (unsigned i = 0; i < families.size(); ++i)
            for (unsigned j = 0; j < forms.size(); ++j)
                if (normalized.starts_with(forms[j]) && normalized.substr(forms[j].size()) == families[i])
                    return static_cast<UiCurve>(1 + 3 * i + j);
        return UiCurve::Linear;
    }
    namespace {
        bool flag(const DefValue& value, bool fallback = false) {
            auto b = std::get_if<bool>(value.scalar());
            return b ? *b : fallback;
        }
        glm::vec4 values(const DefValue& value, glm::vec4 fallback = {}) {
            if (auto a = value.array()) {
                for (std::size_t i = 0; i < std::min(a->size(), std::size_t{ 4 }); ++i)
                    fallback[i] = animationNumber((*a)[i], fallback[i]);
            } else
                fallback.x = animationNumber(value, fallback.x);
            return fallback;
        }
        std::uint32_t eventId(const DefValue& fields, std::string_view key) {
            const auto field = fields.get(key);
            return field.string() && !field.string()->empty() ? fnv1a32Hash(*field.string()) : 0;
        }
        bool sheet(AnimationProgram& out, const DefValue& fields) {
            auto& s = out.mSlot;
            double fps = animationSeconds(fields.get("fps"), 1);
            s.mFps = static_cast<float>(fps);
            const auto count = animationNumber(fields.get("frame_count"), 1);
            if (s.mFps <= 0 || s.mFps > 10000 || count < 1 || count > 65535 || std::floor(count) != count) return false;
            s.mFrames = static_cast<unsigned>(count);
            auto step = fields.get("frame_step");
            s.mTo = values(step, { 1.f / s.mFrames, 0, 0, 0 });
            if (!step.array() && animationText(fields.get("orientation")) == "vertical") std::swap(s.mTo.x, s.mTo.y);
            const auto dimensions = values(fields.get("base_size"), { 1, 1, 1, 1 });
            if (dimensions.x <= 0 || dimensions.y <= 0) return false;
            s.mFrom.x /= dimensions.x;
            s.mFrom.y /= dimensions.y;
            if (!step.isNull()) {
                s.mTo.x /= dimensions.x;
                s.mTo.y /= dimensions.y;
            }
            for (unsigned i = 0; i < 2; ++i)
                if (!std::isfinite(s.mFrom[i]) || !std::isfinite(s.mTo[i])) return false;
            if (flag(fields.get("looping"))) s.mFlags |= LoopBit;
            if (flag(fields.get("reversible"))) s.mFlags |= ReverseBit;
            auto frames = fields.get("frames");
            if (frames.array()) {
                constexpr unsigned MaxSheetRecords{ 4096 };
                if (frames.array()->empty() || frames.array()->size() > MaxSheetRecords) return false;
                std::vector<std::pair<UiAnimationSlot, unsigned>> records;
                unsigned quantum = 0;
                for (const auto& frame : *frames.array()) {
                    const auto rect = frame.array() ? frame : frame.get("uv");
                    if (!rect.array() || rect.array()->size() != 4) return false;
                    UiAnimationSlot entry{};
                    entry.mKind = UiAnimKind::SheetFrame;
                    entry.mFrom = values(rect) / glm::vec4(dimensions.x, dimensions.y, dimensions.x, dimensions.y);
                    for (unsigned i = 0; i < 4; ++i)
                        if (!std::isfinite(entry.mFrom[i])) return false;
                    const float ms = animationNumber(frame.get("duration"), 1000.f / s.mFps);
                    if (ms <= 0 || ms > 86400000) return false;
                    const unsigned hold = std::max(1u, static_cast<unsigned>(std::round(ms)));
                    quantum = std::gcd(quantum, hold);
                    records.emplace_back(entry, hold);
                }
                for (const auto& [entry, hold] : records) {
                    if (hold / quantum > MaxSheetRecords - out.mFrames.size()) return false;
                    out.mFrames.insert(out.mFrames.end(), hold / quantum, entry);
                }
                fps = 1000. / quantum;
                s.mFps = static_cast<float>(fps);
                s.mFrames = static_cast<unsigned>(out.mFrames.size());
            }
            if (fields.get("duration").isNull()) {
                out.mLoopForever = (s.mFlags & LoopBit) != 0;
                out.mDuration =
                    static_cast<double>((s.mFlags & ReverseBit) && s.mFrames > 1 ? 2 * (s.mFrames - 1) : s.mFrames) / fps;
                if (out.mDuration > std::numeric_limits<float>::max()) return false;
                s.mDuration = static_cast<float>(out.mDuration);
            }
            return true;
        }
    } // namespace
    std::optional<AnimationProgram> compileAnimation(
        const DefValue& fields, std::string space, const UiBehaviourSwitches& switches, std::optional<UiAnimKind> fallback
    ) {
        constexpr std::array<std::string_view, 9> names{ "wait", "alpha",     "offset",
                                                         "size", "color",     "uv",
                                                         "clip", "flip_book", "aseprite_flip_book" };
        const auto typeField = fields.get("anim_type");
        if (!typeField.string()) return {};
        const auto& type = *typeField.string();
        auto found = std::find(names.begin(), names.end(), type);
        if (found == names.end() && (!fallback || *fallback > UiAnimKind::AsepriteFlipBook)) return {};
        auto curve = animationCurve(animationText(fields.get("easing")), switches);
        if (!curve) return {};
        AnimationProgram out{};
        auto& slot = out.mSlot;
        slot.mKind = found == names.end() ? *fallback : static_cast<UiAnimKind>(found - names.begin());
        slot.mCurve = *curve;
        const auto duration = fields.get("duration");
        out.mDuration = std::max(0., animationSeconds(duration, duration.isNull() ? 1. : 0.));
        slot.mDuration = static_cast<float>(out.mDuration);
        const glm::vec4 defaults = slot.mKind == UiAnimKind::Color ? glm::vec4(1) : glm::vec4(0);
        slot.mFrom = values(fields.get("from"), defaults);
        slot.mTo = values(fields.get("to"), slot.mFrom);
        if (slot.mKind == UiAnimKind::Size || slot.mKind == UiAnimKind::Offset) {
            auto axes = [&](const DefValue& input, auto& outAxes) {
                const auto* a = input.array();
                if (!a || a->size() != 2 || (!(*a)[0].string() && !(*a)[1].string())) return true;
                std::array<LayoutAxis, 2> pair{};
                for (unsigned i = 0; i < 2; ++i) {
                    const auto& value = (*a)[i];
                    if (value.string()) {
                        auto axis = parseLayoutAxis(*value.string());
                        if (!axis) return false;
                        pair[i] = *axis;
                    } else
                        pair[i].mUnits = animationNumber(value, 0);
                }
                outAxes = pair;
                return true;
            };
            if (!axes(fields.get("from"), out.mFromAxes) || !axes(fields.get("to"), out.mToAxes)) return {};
            if (fields.get("to").isNull()) out.mToAxes = out.mFromAxes;
        }
        if (slot.mKind == UiAnimKind::FlipBook || slot.mKind == UiAnimKind::AsepriteFlipBook) {
            if (!sheet(out, fields)) return {};
        }
        for (unsigned i = 0; i < 4; ++i)
            if (!std::isfinite(slot.mTo[i] - slot.mFrom[i])) return {};
        if (slot.mKind == UiAnimKind::Wait)
            out.mDuration *= animationSeconds(
                fields.get("property_bag").get("wait_duration_scaler"), animationSeconds(fields.get("wait_duration_scaler"), 1.)
            );
        out.mDuration = std::clamp(out.mDuration, .01, static_cast<double>(std::numeric_limits<float>::max()));
        slot.mDuration = static_cast<float>(out.mDuration);
        out.mNext = fields.get("next");
        out.mSpace = std::move(space);
        out.mDestroy = animationText(fields.get("destroy_at_end"));
        out.mPlay = eventId(fields, "play_event");
        out.mStart = eventId(fields, "start_event");
        out.mEnd = eventId(fields, "end_event");
        out.mReset = eventId(fields, "reset_event");
        out.mResetName = eventId(fields, "animation_reset_name");
        out.mResettable = flag(fields.get("resettable"), true);
        out.mWaitVisible = flag(fields.get("wait_until_rendered_to_play"));
        out.mNoFastForward = flag(fields.get("disable_anim_fast_forward"));
        return out;
    }
} // namespace perlin::ui::engine::json
