#include "client/systems/replay/ReplayHttpCodec.hpp"
#include "util/JsonValue.hpp"
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace perlin::replay::http {
    namespace {
        constexpr size_t kMaxActionBytes = 64 * 1024;
        constexpr size_t kMaxKeysPerTrack = 10'000;
        constexpr int kMaxEnumInput = 1024;

        using J = json::Value;
        struct FieldReader {
            const J& j;
            bool ok = true;
            template <class T> void Number(const char* key, T& out) {
                if (const auto* v = j.Find(key)) {
                    double n = v->NumberOr();
                    if (!v->IsNumber() || !std::isfinite(n)) {
                        ok = false;
                        return;
                    }
                    if constexpr (std::is_enum_v<T>) {
                        if (std::trunc(n) != n || n < 0 || n > kMaxEnumInput) {
                            ok = false;
                            return;
                        }
                    } else if constexpr (std::is_integral_v<T>) {
                        if (std::trunc(n) != n || n < std::numeric_limits<T>::lowest() ||
                            n > std::numeric_limits<T>::max()) {
                            ok = false;
                            return;
                        }
                    } else if (std::abs(n) > std::numeric_limits<T>::max()) {
                        ok = false;
                        return;
                    }
                    out = static_cast<T>(n);
                }
            }
            void String(const char* key, std::string& out) {
                if (const auto* v = j.Find(key)) {
                    if (!v->IsString() || v->StringOrEmpty().find('\0') != std::string::npos)
                        ok = false;
                    else
                        out = v->StringOrEmpty();
                }
            }
            void Bool(const char* key, bool& out) {
                if (const auto* v = j.Find(key)) {
                    if (!v->IsBool())
                        ok = false;
                    else
                        out = v->BoolOr();
                }
            }
        };
        template <class Key, class F>
        bool ReadTrack(const J& j, const char* name, std::vector<Key>& out, F fields) {
            auto* track = j.Find(name);
            if (!track)
                return true;
            if (!track->IsArray() || track->ArrayOrEmpty().size() > kMaxKeysPerTrack)
                return false;
            for (const auto& item : track->ArrayOrEmpty()) {
                if (!item.IsObject())
                    return false;
                Key k{};
                FieldReader r{item};
                r.Number("timeMs", k.timeMs);
                r.Number("interpolation", k.interpolation);
                fields(r, k);
                if (!r.ok)
                    return false;
                out.push_back(k);
            }
            return true;
        }
        bool ReadTimeline(const J& j, abi::ReplayTimelineData& t) {
            if (!j.IsObject())
                return false;
            FieldReader r{j};
            r.Bool("freezeTimeOfDay", t.freezeTimeOfDay);
            auto scalar = [](FieldReader& a, auto& k) {
                a.Number("value", k.value);
            };
            return r.ok &&
                   ReadTrack(j, "camera", t.camera,
                             [](FieldReader& a, auto& k) {
                                 a.Number("x", k.x);
                                 a.Number("y", k.y);
                                 a.Number("z", k.z);
                                 a.Number("yaw", k.yaw);
                                 a.Number("pitch", k.pitch);
                                 a.Number("roll", k.roll);
                                 a.Number("fov", k.fov);
                             }) &&
                   ReadTrack(j, "speed", t.speed, scalar) && ReadTrack(j, "timeOfDay", t.timeOfDay, scalar);
        }
        bool ReadExportSettings(const J& object, abi::ReplayExportSettings& settings) {
            if (!object.IsObject())
                return false;
            FieldReader reader{object};
            reader.String("container", settings.container);
            reader.String("codec", settings.codec);
            reader.Number("width", settings.width);
            reader.Number("height", settings.height);
            reader.Number("fps", settings.fps);
            reader.Number("crf", settings.crf);
            reader.Number("bitrateKbps", settings.bitrateKbps);
            reader.Number("ssaa", settings.ssaa);
            reader.Bool("hideGui", settings.hideGui);
            reader.Bool("transparent", settings.transparent);
            reader.Number("startMs", settings.startMs);
            reader.Number("endMs", settings.endMs);
            reader.String("outputDir", settings.outputDir);
            reader.String("nameTemplate", settings.nameTemplate);
            reader.String("preset", settings.preset);
            reader.String("pixelFormat", settings.pixelFormat);
            reader.Bool("screenshot", settings.screenshot);
            return reader.ok;
        }

        template <class T> void Put(J& j, const char* key, T val) {
            if constexpr (std::is_same_v<T, bool>)
                j.Set(key, J(val));
            else if constexpr (std::is_same_v<T, std::string>)
                j.Set(key, J(std::move(val)));
            else
                j.Set(key, J(static_cast<double>(val)));
        }
    }
    bool ReadAction(std::string_view text, abi::ReplayActionData& out) {
        J object;
        std::string error;
        if (text.size() > kMaxActionBytes || !J::Parse(text, object, error) || !object.IsObject() ||
            !object.Has("action"))
            return false;
        abi::ReplayActionData action;
        FieldReader reader{object};
        reader.Number("action", action.action);
        reader.String("path", action.path);
        reader.Number("timeMs", action.timeMs);
        reader.Bool("paused", action.paused);
        reader.Number("speed", action.speed);
        reader.Number("cameraMode", action.cameraMode);
        reader.String("marker", action.marker);
        if (!reader.ok || action.action < abi::ReplayAction::RecordStart ||
            action.action > abi::ReplayAction::MarkerAdd)
            return false;
        if (const auto* timeline = object.Find("timeline"))
            if (!ReadTimeline(*timeline, action.timeline))
                return false;
        if (const auto* settings = object.Find("exportSettings");
            settings && !ReadExportSettings(*settings, action.exportSettings))
            return false;
        out = std::move(action);
        return true;
    }
    std::string WriteResult(const abi::ReplayCommandInfo& s) {
        J j = J::MakeObject();
        Put(j, "ticket", s.ticket);
        Put(j, "done", s.done);
        Put(j, "success", s.success);
        Put(j, "message", s.message);
        Put(j, "outputPath", s.outputPath);
        return j.Dump();
    }
    std::string WriteState(const abi::ReplayStateInfo& s) {
        J j = J::MakeObject();
        Put(j, "recording", s.recording);
        Put(j, "recordingMs", s.recordingMs);
        Put(j, "recordingBytes", s.recordingBytes);
        Put(j, "playing", s.playing);
        Put(j, "path", s.path);
        Put(j, "timeMs", s.timeMs);
        Put(j, "durationMs", s.durationMs);
        Put(j, "speed", s.speed);
        Put(j, "paused", s.paused);
        Put(j, "seeking", s.seeking);
        Put(j, "atEnd", s.atEnd);
        Put(j, "cameraMode", s.cameraMode);
        Put(j, "exportState", s.exportState);
        Put(j, "framesWritten", s.framesWritten);
        Put(j, "framesTotal", s.framesTotal);
        Put(j, "exportPath", s.exportPath);
        Put(j, "exportError", s.exportError);
        Put(j, "lastRecordingPath", s.lastRecordingPath);
        Put(j, "recordingError", s.recordingError);
        return j.Dump();
    }
    std::string WriteTimeline(const abi::ReplayTimelineData& t) {
        J j = J::MakeObject();
        Put(j, "freezeTimeOfDay", t.freezeTimeOfDay);
        auto common = [](const auto& k) {
            J o = J::MakeObject();
            Put(o, "timeMs", k.timeMs);
            Put(o, "interpolation", k.interpolation);
            return o;
        };
        J cam = J::MakeArray();
        for (const auto& k : t.camera) {
            auto o = common(k);
            Put(o, "x", k.x);
            Put(o, "y", k.y);
            Put(o, "z", k.z);
            Put(o, "yaw", k.yaw);
            Put(o, "pitch", k.pitch);
            Put(o, "roll", k.roll);
            Put(o, "fov", k.fov);
            cam.Push(std::move(o));
        }
        auto scalar = [&](const auto& keys) {
            J a = J::MakeArray();
            for (const auto& k : keys) {
                auto o = common(k);
                Put(o, "value", k.value);
                a.Push(std::move(o));
            }
            return a;
        };
        j.Set("camera", std::move(cam));
        j.Set("speed", scalar(t.speed));
        j.Set("timeOfDay", scalar(t.timeOfDay));
        return j.Dump();
    }
}
