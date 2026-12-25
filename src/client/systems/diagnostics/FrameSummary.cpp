#include "client/systems/diagnostics/FrameSummary.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <numeric>

namespace perlin::frame {
    namespace {
        constexpr double kSlowMs = 8;    // more than usual, and twice as long: a slow frame
        constexpr double kLineMs = 25;   // more than usual: worth a line of its own
        constexpr int kLines = 2;        // between two summaries
        constexpr size_t kParts = 5;     // named stages
        constexpr double kShare = 0.05;  // of the frame, below that a stage counts as other
        constexpr double kLongest = 0.2; // of the frame, above that a single piece of work is named

        std::string Number(double ms, int digits) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.*f", digits, ms);
            return text;
        }
    }

    std::string FrameSummary::Parts(double frameMs, std::span<const double> own, int digits) const {
        std::vector<size_t> order(own.size());
        std::iota(order.begin(), order.end(), size_t{0});
        const size_t most = std::min(kParts, order.size());
        std::ranges::partial_sort(order, order.begin() + static_cast<std::ptrdiff_t>(most),
                                  std::ranges::greater{}, [&](size_t stage) {
                                      return own[stage];
                                  });
        std::string out;
        double other = frameMs;
        const auto add = [&](std::string_view name, double ms) {
            if (ms < frameMs * kShare)
                return;
            if (!out.empty())
                out += ", ";
            out.append(name).append(" ").append(Number(ms, digits));
        };
        for (const size_t stage : std::span(order).first(most)) {
            add(stages[stage], own[stage]);
            if (own[stage] >= frameMs * kShare)
                other -= own[stage];
        }
        add("other", other);
        return out;
    }

    std::optional<std::string> FrameSummary::Add(double frameMs, std::span<const double> own,
                                                 NamedWork longest, std::string_view detail) {
        frames++;
        totalMs += frameMs;
        std::ranges::transform(total, own, total.begin(), std::plus<>{});
        const double usual = usualMs;
        usualMs = usual <= 0 ? frameMs : usual * 0.95 + std::min(frameMs, usual * 3) * 0.05;
        if (usual <= 0 || frameMs < usual * 2 || frameMs < usual + kSlowMs)
            return {};
        slow++;
        const bool tell = frameMs >= usual + kLineMs && lines < kLines;
        if (!tell && frameMs <= worstMs)
            return {};
        std::string text =
            Number(frameMs, 1) + " ms, usually " + Number(usual, 1) + ": " + Parts(frameMs, own, 1);
        if (longest.ms >= frameMs * kLongest)
            text.append("; longest ").append(longest.name).append(" ").append(Number(longest.ms, 1));
        if (!detail.empty())
            text.append("; ").append(detail);
        if (frameMs > worstMs) {
            worstMs = frameMs;
            worst = tell ? Number(frameMs, 1) + " ms" : text;
        }
        if (!tell)
            return {};
        lines++;
        return text;
    }

    std::string FrameSummary::Take() {
        if (frames == 0)
            return "no frames";
        std::string out = slow == 0   ? "no slow frame"
                          : slow == 1 ? "1 slow frame"
                                      : std::to_string(slow) + " slow frames";
        if (slow > 0)
            out += ", the worst " + worst;
        for (double& ms : total)
            ms /= frames;
        out += "; average " + Parts(totalMs / frames, total, 2);
        std::ranges::fill(total, 0.0);
        totalMs = worstMs = 0;
        frames = slow = lines = 0;
        worst.clear();
        return out;
    }
}
