#include "client/systems/diagnostics/report/CrashMarker.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <charconv>

namespace perlin::crash {
    namespace {
        constexpr std::string_view kMarkerTitle = "perlin crash 1\n";
        constexpr std::string_view kTracePrefix = "[crash] ";
        constexpr std::string_view kNamePrefix = "[crash] name #";

        std::string_view TakeLine(std::string_view& text) {
            const size_t end = text.find('\n');
            const std::string_view line = text.substr(0, end);
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
            return line;
        }

        std::string_view TakeFrameNumber(std::string_view& line) {
            const size_t space = line.find(' ');
            const std::string_view number = line.substr(0, space);
            line.remove_prefix(space == std::string_view::npos ? line.size() : space + 1);
            return number;
        }

        std::string TraceStart(const Marker& marker) {
            return str::Cat(kTracePrefix, marker.reason, " in run ", marker.run);
        }
    }

    void Frame::SetModule(std::string_view path) {
        const size_t slash = path.find_last_of("/\\");
        const std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
        const size_t length = std::min(name.size(), module.size() - 1);
        for (size_t i = 0; i < length; ++i) {
            const char c = name[i];
            module[i] = c > ' ' && c < 127 && c != '+' ? c : '_';
        }
        module[length] = '\0';
    }

    FixedText& FixedText::Put(std::string_view text) {
        const size_t length = std::min(text.size(), data.size() - size);
        std::copy_n(text.data(), length, data.data() + size);
        size += length;
        return *this;
    }

    FixedText& FixedText::Put(const Frame& frame) {
        return Put(frame.module.data()).Put("+").Hex(frame.offset);
    }

    FixedText& FixedText::Hex(uint64_t value) {
        std::array<char, 16> digits;
        const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16).ptr;
        return Put("0x").Put({digits.data(), static_cast<size_t>(end - digits.data())});
    }

    FixedText& FixedText::Number(int64_t value) {
        std::array<char, 24> digits;
        const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value).ptr;
        return Put({digits.data(), static_cast<size_t>(end - digits.data())});
    }

    std::string LogOpening(std::string_view run) {
        return str::Cat("[perlin] log opened, run ", run, "\n");
    }

    void PutTrace(FixedText& out, std::string_view run, std::string_view reason, std::string_view details,
                  std::span<const Frame> frames) {
        out.Put("\n").Put(kTracePrefix).Put(reason).Put(" in run ").Put(run).Put(details).Put("\n");
        for (size_t i = 0; i < frames.size(); ++i)
            out.Put(kTracePrefix).Put("#").Number(static_cast<int64_t>(i)).Put(" ").Put(frames[i]).Put("\n");
        out.Put(kTracePrefix).Put("end of run ").Put(run).Put("\n");
    }

    void PutName(FixedText& out, size_t frame, std::string_view name, uint64_t offset) {
        out.Put(kNamePrefix).Number(static_cast<int64_t>(frame)).Put(" ").Put(name).Put("+").Hex(offset);
        out.Put("\n");
    }

    void PutMarker(FixedText& out, std::string_view run, std::string_view reason,
                   std::span<const Frame> frames) {
        out.Put(kMarkerTitle).Put(run).Put("\n").Put(reason).Put("\n");
        for (const Frame& frame : frames.first(std::min(frames.size(), kMarkerFrames)))
            out.Put(frame).Put("\n");
        out.Put("end ").Put(run).Put("\n");
    }

    std::optional<Marker> ReadMarker(std::string_view text) {
        if (!text.starts_with(kMarkerTitle))
            return std::nullopt;
        text.remove_prefix(kMarkerTitle.size());
        Marker marker;
        marker.run = TakeLine(text);
        marker.reason = TakeLine(text);
        if (marker.run.empty() || marker.reason.empty())
            return std::nullopt;
        const std::string end = str::Cat("end ", marker.run, "\n");
        while (!text.empty() && text != end) {
            const std::string_view frame = TakeLine(text);
            if (!frame.contains("+0x"))
                return std::nullopt;
            marker.frames.emplace_back(frame);
        }
        if (text != end || marker.frames.empty())
            return std::nullopt;
        return marker;
    }

    std::optional<Trace> FindTrace(std::string_view log, const Marker& marker) {
        const std::string start = TraceStart(marker);
        const size_t at = log.rfind(start);
        if (at == std::string_view::npos)
            return std::nullopt;
        log.remove_prefix(at);

        Trace trace;
        trace.heading = TakeLine(log).substr(kTracePrefix.size());
        const std::string end = str::Cat(kTracePrefix, "end of run ", marker.run);
        bool ended = false;
        while (!log.empty()) {
            std::string_view line = TakeLine(log);
            if (line == end) {
                ended = true;
                trace.names.resize(trace.frames.size());
            } else if (!ended && line.starts_with("[crash] #")) {
                line.remove_prefix(kTracePrefix.size());
                TakeFrameNumber(line);
                trace.frames.emplace_back(line);
            } else if (ended && line.starts_with(kNamePrefix)) {
                line.remove_prefix(kNamePrefix.size());
                size_t frame = 0;
                if (str::Parse(TakeFrameNumber(line), frame) && frame < trace.names.size())
                    trace.names[frame] = line;
            }
        }
        const bool same =
            trace.frames.size() >= marker.frames.size() &&
            std::ranges::equal(marker.frames, std::span(trace.frames).first(marker.frames.size()));
        if (!ended || !same)
            return std::nullopt;
        return trace;
    }
}
