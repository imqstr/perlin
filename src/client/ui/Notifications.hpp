#pragma once
#include "client/ui/UiExperiments.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>

namespace perlin::ui {
    enum class NoticeKind { Info, Warning, Social, Plugin };
    struct Notification {
        std::string title, body;
        NoticeKind kind = NoticeKind::Info;
        int durationMs = 4000;
        uint64_t serial = 0;
    };

    // One active card. Waiting messages get their full lifetime when displayed.
    class Notifications {
    public:
        using Clock = std::chrono::steady_clock;
        struct Frame {
            const Notification* card = nullptr;
            float offset = 0, remaining = 0;
        };
        struct Target {
            uint64_t serial = 0;
            float x = 0, y = 0, w = 0, h = 0;
            bool Contains(float px, float py) const {
                return serial && px >= x && px < x + w && py >= y && py < y + h;
            }
        };
        Target dismiss;
        bool DismissAt(float x, float y) {
            if (!dismiss.Contains(x, y) || queue.empty() || queue.front().serial != dismiss.serial)
                return false;
            dismiss = {};
            queue.pop_front();
            started = false;
            return true;
        }
        bool Full() const { return queue.size() >= 8; }
        void Push(std::string title, std::string body, NoticeKind kind = NoticeKind::Info, int ms = 4000) {
            if (title.empty() && body.empty())
                return;
            if (Full())
                queue.erase(queue.begin() + 1);
            queue.push_back({std::move(title), std::move(body), kind, std::clamp(ms, 100, 30000), ++serial});
        }
        void ResetServer() {
            const auto server = [](const Notification& item) {
                return item.kind == NoticeKind::Info || item.kind == NoticeKind::Warning;
            };
            if (!queue.empty() && server(queue.front()))
                started = false;
            std::erase_if(queue, server);
        }
        Frame Tick(Clock::time_point now) {
            if (queue.empty())
                return {};
            if (started && now - start >= std::chrono::milliseconds(queue.front().durationMs)) {
                queue.pop_front();
                started = false;
                if (queue.empty())
                    return {};
            }
            if (!started) {
                start = now;
                started = true;
            }
            const auto& card = queue.front();
            const float elapsed = std::max(0.f, std::chrono::duration<float, std::milli>(now - start).count());
            const float duration = static_cast<float>(card.durationMs);
            const float enter = std::min(240.f, duration * .25f);
            const float exit = std::min(170.f, duration * .2f);
            const float travel = std::max({0.f, 1.f - elapsed / enter, 1.f - (duration - elapsed) / exit});
            return {&card, travel * travel * travel, std::clamp(1.f - elapsed / duration, 0.f, 1.f)};
        }
    private:
        std::deque<Notification> queue;
        Clock::time_point start{};
        uint64_t serial = 0;
        bool started = false;
    };
}
