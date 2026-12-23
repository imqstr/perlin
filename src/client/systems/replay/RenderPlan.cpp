#include "client/systems/replay/RenderPlan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string_view>
#include <utility>

#include "client/systems/replay/Ffmpeg.hpp"
#include "util/JsonValue.hpp"

namespace perlin::replay {
    namespace {
        using json::Value;

        constexpr double kMaxSeconds = 1e7;
        constexpr double kMaxCoordinate = 3e7;
        constexpr double kDayTicks = 24000;

        // Whole microseconds, so that keys written 0.05 s apart are 50 ms apart.
        double ToMs(double seconds) {
            return std::round(seconds * 1e6) / 1e3;
        }

        bool OnlySettings(const Value& object, std::initializer_list<std::string_view> known,
                          std::string& error) {
            for (const auto& [name, value] : object.ObjectOrEmpty())
                if (!std::ranges::contains(known, name)) {
                    error = "unknown setting \"" + name + "\"";
                    return false;
                }
            return true;
        }

        enum class Need { Optional, Required };
        bool ReadNumber(const Value& object, std::string_view name, double low, double high, Need need,
                        double& out, std::string& error) {
            const Value* value = object.Find(name);
            if (!value && need == Need::Optional)
                return true;
            if (value && value->IsNumber()) {
                const double number = value->NumberOr();
                if (number >= low && number <= high) {
                    out = number;
                    return true;
                }
            }
            char range[80];
            std::snprintf(range, sizeof range, " must be a number from %.10g to %.10g", low, high);
            error = std::string(name) + range;
            return false;
        }

        bool ReadText(const Value& object, std::string_view name, std::string& out, std::string& error) {
            const Value* value = object.Find(name);
            if (value && !value->IsString()) {
                error = std::string(name) + " must be text";
                return false;
            }
            if (value)
                out = value->StringOrEmpty();
            return true;
        }

        bool ReadEase(const Value& key, Interp& out, std::string& error) {
            static constexpr std::array<std::pair<std::string_view, Interp>, 6> eases{{
                {"smooth", Interp::Smooth},
                {"linear", Interp::Linear},
                {"hold", Interp::Hold},
                {"easeIn", Interp::EaseIn},
                {"easeOut", Interp::EaseOut},
                {"easeInOut", Interp::EaseInOut},
            }};
            const Value* value = key.Find("ease");
            if (!value)
                return true;
            for (const auto& [name, interp] : eases)
                if (value->StringOrEmpty() == name) {
                    out = interp;
                    return true;
                }
            error = "ease must be smooth, linear, hold, easeIn, easeOut or easeInOut";
            return false;
        }

        // Reads each key of a track with `read`, which returns the key's time in milliseconds.
        template <class Read>
        bool ReadKeys(const Value& list, const char* track, Read&& read, std::string& error) {
            if (!list.IsArray() || list.ArrayOrEmpty().empty()) {
                error = std::string(track) + " must be a list of keys";
                return false;
            }
            std::vector<double> times;
            for (const Value& key : list.ArrayOrEmpty()) {
                double timeMs = 0;
                if (!key.IsObject() || !read(key, timeMs)) {
                    error = std::string(track) + " key " + std::to_string(times.size() + 1) + ": " +
                            (key.IsObject() ? error : "expected an object");
                    return false;
                }
                times.push_back(timeMs);
            }
            error = CloseKeyError(track, std::move(times));
            return error.empty();
        }

        bool ReadCamera(const Value& shot, RenderShot& out, std::string& error) {
            const Value* list = shot.Find("camera");
            if (!list)
                return true;
            const auto read = [&](const Value& key, double& timeMs) {
                double t = 0, x = 0, y = 0, z = 0, yaw = 0, pitch = 0, roll = 0, fov = CamKey{}.fov;
                Interp ease = Interp::Smooth;
                if (!OnlySettings(key, {"t", "x", "y", "z", "yaw", "pitch", "roll", "fov", "ease"}, error) ||
                    !ReadNumber(key, "t", out.startMs / 1000, out.endMs / 1000, Need::Required, t, error) ||
                    !ReadNumber(key, "x", -kMaxCoordinate, kMaxCoordinate, Need::Required, x, error) ||
                    !ReadNumber(key, "y", -kMaxCoordinate, kMaxCoordinate, Need::Required, y, error) ||
                    !ReadNumber(key, "z", -kMaxCoordinate, kMaxCoordinate, Need::Required, z, error) ||
                    !ReadNumber(key, "yaw", -360, 360, Need::Required, yaw, error) ||
                    !ReadNumber(key, "pitch", -90, 90, Need::Required, pitch, error) ||
                    !ReadNumber(key, "roll", -360, 360, Need::Optional, roll, error) ||
                    !ReadNumber(key, "fov", 1, 170, Need::Optional, fov, error) ||
                    !ReadEase(key, ease, error))
                    return false;
                timeMs = ToMs(t);
                // The file uses the angles the game shows. The camera counts yaw from a quarter turn
                // further and looks up with a positive pitch.
                out.timeline.SetCamera({timeMs, x, y, z, static_cast<float>(yaw + 90),
                                        static_cast<float>(-pitch), static_cast<float>(roll),
                                        static_cast<float>(fov), ease});
                return true;
            };
            return ReadKeys(*list, "camera", read, error);
        }

        // A track of values, or a single number for the whole shot.
        bool ReadTrack(const Value& shot, const char* name, double low, double high,
                       void (Timeline::*set)(const ValueKey&), RenderShot& out, std::string& error) {
            const Value* track = shot.Find(name);
            if (!track)
                return true;
            double value = 0;
            if (track->IsNumber()) {
                if (!ReadNumber(shot, name, low, high, Need::Required, value, error))
                    return false;
                (out.timeline.*set)({out.startMs, static_cast<float>(value)});
                return true;
            }
            const auto read = [&](const Value& key, double& timeMs) {
                double t = 0;
                Interp ease = Interp::Linear;
                if (!OnlySettings(key, {"t", "value", "ease"}, error) ||
                    !ReadNumber(key, "t", out.startMs / 1000, out.endMs / 1000, Need::Required, t, error) ||
                    !ReadNumber(key, "value", low, high, Need::Required, value, error) ||
                    !ReadEase(key, ease, error))
                    return false;
                timeMs = ToMs(t);
                (out.timeline.*set)({timeMs, static_cast<float>(value), ease});
                return true;
            };
            return ReadKeys(*track, name, read, error);
        }

        bool ReadShot(const Value& shot, RenderShot& out, std::string& error) {
            double start = 0, end = 0;
            if (!OnlySettings(shot, {"name", "start", "end", "camera", "speed", "timeOfDay"}, error) ||
                !ReadText(shot, "name", out.name, error) ||
                !ReadNumber(shot, "start", 0, kMaxSeconds, Need::Required, start, error) ||
                !ReadNumber(shot, "end", 0, kMaxSeconds, Need::Required, end, error))
                return false;
            if (end <= start) {
                error = "end must be after start";
                return false;
            }
            out.startMs = ToMs(start);
            out.endMs = ToMs(end);
            return ReadCamera(shot, out, error) &&
                   ReadTrack(shot, "speed", 0.01, 64, &Timeline::SetSpeed, out, error) &&
                   ReadTrack(shot, "timeOfDay", 0, kDayTicks, &Timeline::SetTimeOfDay, out, error);
        }

        bool ReadShots(const Value& file, std::vector<RenderShot>& out, std::string& error) {
            const Value* shots = file.Find("shots");
            if (!shots)
                return true;
            if (!shots->IsArray() || shots->ArrayOrEmpty().empty()) {
                error = "shots must be a list";
                return false;
            }
            for (const Value& shot : shots->ArrayOrEmpty()) {
                char number[16];
                std::snprintf(number, sizeof number, "%02zu", out.size() + 1);
                RenderShot read;
                read.name = std::string("shot_") + number;
                if (!shot.IsObject())
                    error = "expected an object";
                else if (ReadShot(shot, read, error)) {
                    out.push_back(std::move(read));
                    continue;
                }
                error = "shot " + std::to_string(out.size() + 1) + " (" + read.name + "): " + error;
                return false;
            }
            // Settings a shot does not use would otherwise be dropped without a word.
            const Value output = [] {
                Value known;
                std::string ignored;
                Value::Parse(ExportConfig{}.ToJson(), known, ignored);
                for (const char* unused : {"range", "customStart", "customEnd", "nameTemplate"})
                    known.Erase(unused);
                return known;
            }();
            for (const auto& [name, value] : file.ObjectOrEmpty())
                if (!output.Has(name) && name != "replay" && name != "shader" && name != "renderDistance" &&
                    name != "shots") {
                    error = "setting \"" + name + "\" is unknown or not used with shots";
                    return false;
                }
            return true;
        }
    }

    bool ParseRenderPlan(const std::string& text, RenderPlan& plan, std::string& error) {
        plan = {};
        Value file;
        if (!Value::Parse(text, file, error))
            return false;
        if (!file.IsObject()) {
            error = "expected an object";
            return false;
        }
        std::string container = plan.output.container;
        if (!ReadText(file, "container", container, error) || !ReadText(file, "replay", plan.replay, error))
            return false;
        if (!ffmpeg::FindContainer(container)) {
            error = "unknown container \"" + container + "\"";
            return false;
        }
        if (file.Has("shader") && !ReadText(file, "shader", plan.shader.emplace(), error))
            return false;
        if (file.Has("renderDistance")) {
            double chunks = 0;
            if (!ReadNumber(file, "renderDistance", 2, 128, Need::Required, chunks, error))
                return false;
            plan.renderDistance = static_cast<int>(chunks);
        }
        plan.output = ExportConfig::FromJson(text);
        return ReadShots(file, plan.shots, error);
    }
}
