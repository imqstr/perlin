#pragma once
#include "client/systems/replay/Ffmpeg.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace perlin::replay::ffmpeg {
    inline std::string FilterNumber(double value) {
        // FFmpeg expressions require a decimal point regardless of app locale.
        constexpr long long kScale = 1'000'000;
        const auto scaled = std::llround(std::max(0.0, value) * kScale);
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%lld.%06lld", scaled / kScale, scaled % kScale);
        return buffer;
    }

    inline std::string MediaGraph(const Settings& settings, const std::string& baseFilters,
                                  const std::string& finalFilters, bool& hasAudio) {
        // Input zero is the rendered video. A separate soundtrack, if
        // present, precedes the timeline clips in the FFmpeg input list.
        std::string graph = "[0:v]" + baseFilters + "[base0]";
        std::string video = "[base0]";
        std::vector<std::string> audio;
        for (size_t i = 0; i < settings.media.size(); ++i) {
            const auto& clip = settings.media[i];
            const std::string inputIndex = std::to_string(i + 1 + (!settings.audioPath.empty() ? 1 : 0));
            const std::string tag = std::to_string(i + 1);
            constexpr double kMinDurationSeconds = 0.000001;
            const double duration = std::max(kMinDurationSeconds, clip.end - clip.start);
            const std::string start = FilterNumber(clip.start), end = FilterNumber(clip.end),
                              offset = FilterNumber(clip.offset), length = FilterNumber(duration);
            if (clip.kind != MediaInput::Kind::Audio) {
                const int width =
                    std::clamp(static_cast<int>(std::lround(clip.width * settings.width)), 1, settings.width);
                const int height = std::clamp(static_cast<int>(std::lround(clip.height * settings.height)), 1,
                                              settings.height);
                const int x = std::clamp(static_cast<int>(std::lround(clip.x * settings.width)), 0,
                                         settings.width - width);
                const int y = std::clamp(static_cast<int>(std::lround(clip.y * settings.height)), 0,
                                         settings.height - height);
                const bool image = clip.kind == MediaInput::Kind::Image;
                graph += ";[" + inputIndex + ":v]";
                if (!image)
                    graph += "trim=start=" + offset + ":duration=" + length + ",";
                graph += "setpts=PTS-STARTPTS+" + start + "/TB,scale=" + std::to_string(width) + ":" +
                         std::to_string(height) +
                         ":force_original_aspect_ratio=decrease,format=rgba,pad=" + std::to_string(width) +
                         ":" + std::to_string(height) + ":(ow-iw)/2:(oh-ih)/2:color=black@0,setsar=1[clip" +
                         tag + "]";
                graph += ";" + video + "[clip" + tag + "]overlay=x=" + std::to_string(x) +
                         ":y=" + std::to_string(y) +
                         (image ? ":eof_action=repeat:repeatlast=1" : ":eof_action=pass:repeatlast=0") +
                         ":enable='gte(t," + start + ")*lt(t," + end + ")'[base" + tag + "]";
                video = "[base" + tag + "]";
            }
            if (clip.kind == MediaInput::Kind::Audio || clip.hasAudio) {
                const std::string audioLabel = "[audio" + tag + "]";
                graph += ";[" + inputIndex + ":a]atrim=start=" + offset + ":duration=" + length +
                         ",asetpts=PTS-STARTPTS,aresample=48000,volume=" +
                         FilterNumber(std::clamp(clip.volume, 0.0f, 2.0f)) + ",adelay=" +
                         std::to_string(static_cast<long long>(std::llround(clip.start * 1000))) +
                         ":all=1,apad" + audioLabel;
                audio.push_back(audioLabel);
            }
        }
        graph += ";" + video + (finalFilters.empty() ? "null" : finalFilters) + "[vout]";
        if (!settings.audioPath.empty()) {
            graph += ";[1:a]asetpts=PTS-STARTPTS,aresample=48000,apad[originalAudio]";
            audio.push_back("[originalAudio]");
        }
        hasAudio = !audio.empty();
        if (hasAudio) {
            graph += ";";
            for (const auto& audioLabel : audio)
                graph += audioLabel;
            graph +=
                "amix=inputs=" + std::to_string(audio.size()) +
                ":normalize=0,alimiter=limit=0.95:level=0,atrim=duration=" + FilterNumber(settings.duration) +
                "[aout]";
        }
        return graph;
    }
}
