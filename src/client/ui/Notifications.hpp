#pragma once
#include "client/systems/config/UiExperiments.hpp"
#include <algorithm>
#include <optional>
#include <iterator>
#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>

namespace perlin::screen {
    enum class Id : uint8_t;
}

namespace perlin::ui {
    enum class NoticeKind { Info, Warning, Social, Plugin };
    struct Notification {
        std::string title, body;
        NoticeKind kind = NoticeKind::Info;
        static constexpr int DefaultDurationMs = 5000;
        int durationMs = DefaultDurationMs;
        uint64_t serial = 0;
    };

    // A missing screen denotes the gameplay HUD. Pages distinguish screens
    // sharing the same controller, such as the title and server list.
    struct NoticeScope {
        std::optional<screen::Id> screenId;
        int page = 0;
        uint32_t detail = 0;
        bool inWorld = false;
        bool operator==(const NoticeScope&) const = default;
        bool Hud() const {
            return !screenId;
        }
    };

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
            if (!dismiss.Contains(x, y) || dismiss.serial != active)
                return false;
            auto it = std::find_if(queue.begin(), queue.end(), [&](const Entry& e) {
                return e.card.serial == active;
            });
            if (it == queue.end() || !it->scope || it->scope->Hud())
                return false;
            dismiss = {};
            erase(it);
            active = 0;
            return true;
        }
        bool Full() const {
            return hudCount >= maxHud;
        }
        void Push(std::string title, std::string body, NoticeKind kind = NoticeKind::Info,
                  int ms = Notification::DefaultDurationMs) {
            if (title.empty() && body.empty())
                return;
            const bool server = kind == NoticeKind::Warning || kind == NoticeKind::Info;
            // Server messages always belong to gameplay, even when a menu covers it.
            // Other producers run before screen selection finishes for this frame.
            if (server && Full()) {
                const auto first = std::find_if(queue.begin(), queue.end(), OnHud);
                erase(std::find_if(std::next(first), queue.end(), OnHud));
            }
            if (queue.size() >= maxCards)
                erase(queue.begin() + (queue.front().card.serial == active ? 1 : 0));
            queue.push_back({{std::move(title), std::move(body), kind, std::clamp(ms, 100, 30000), ++serial},
                             server ? std::optional{NoticeScope{}} : std::nullopt,
                             {}});
            hudCount += server;
            pending |= !server;
        }
        void ResetServer() {
            hudCount = 0;
            activeIndex = 0;
            std::erase_if(queue, [](const Entry& e) {
                return e.scope && (e.scope->Hud() || e.scope->inWorld);
            });
        }
        bool Empty() const {
            return queue.empty();
        }
        Frame Tick(Clock::time_point now, NoticeScope scope = {}, bool visible = true,
                   int defaultMs = Notification::DefaultDurationMs) {
            const auto durationMs = [defaultMs](const Notification& notification) {
                return notification.durationMs == Notification::DefaultDurationMs
                           ? std::clamp(defaultMs, 100, 30000)
                           : notification.durationMs;
            };
            dismiss = {};
            if (pending) {
                for (auto& e : queue)
                    if (!e.scope) {
                        e.scope = scope;
                        hudCount += scope.Hud();
                    }
                pending = false;
            }
            // Erasing an earlier card can shift the active index. Its serial remains stable.
            auto entry = queue.end();
            if (active) {
                auto prior = activeIndex < queue.size() && queue[activeIndex].card.serial == active
                                 ? queue.begin() + activeIndex
                                 : std::find_if(
                                       queue.begin(), queue.end(),
                                       [&](const Entry& e) {
                                           return e.card.serial == active;
                                       });
                if (prior != queue.end()) {
                    prior->elapsed += std::max(now - last, Clock::duration::zero());
                    if (prior->elapsed >= std::chrono::milliseconds(durationMs(prior->card))) {
                        erase(prior);
                        entry = queue.end();
                    } else if (prior->scope == scope) {
                        entry = prior;
                    }
                }
                active = 0;
            }
            if (!visible)
                return {};
            if (entry == queue.end()) {
                entry = std::find_if(queue.begin(), queue.end(), [&](const Entry& e) {
                    return e.scope == scope;
                });
                if (entry == queue.end()) {
                    return {};
                }
            }
            activeIndex = static_cast<std::size_t>(entry - queue.begin());
            const auto& card = entry->card;
            active = card.serial;
            last = now;
            const float elapsed = std::chrono::duration<float, std::milli>(entry->elapsed).count();
            const float duration = static_cast<float>(durationMs(card));
            const float enter = std::min(240.f, duration * .25f);
            const float exit = std::min(170.f, duration * .2f);
            const float travel = std::max({0.f, 1.f - elapsed / enter, 1.f - (duration - elapsed) / exit});
            return {&card, travel * travel * travel, std::clamp(1.f - elapsed / duration, 0.f, 1.f)};
        }

    private:
        struct Entry {
            Notification card;
            std::optional<NoticeScope> scope;
            Clock::duration elapsed{};
        };
        static bool OnHud(const Entry& e) {
            return e.scope && e.scope->Hud();
        }
        void erase(std::deque<Entry>::iterator entry) {
            hudCount -= OnHud(*entry);
            queue.erase(entry);
        }

        static constexpr std::size_t maxHud = 8;
        static constexpr std::size_t maxCards = 32;
        std::size_t hudCount = 0;
        std::size_t activeIndex = 0;
        std::deque<Entry> queue;
        Clock::time_point last{};
        uint64_t serial = 0, active = 0;
        bool pending = false;
    };
}
