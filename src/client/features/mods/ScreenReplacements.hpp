#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace perlin {
    template <auto Last> class ScreenReplacements {
        using Route = decltype(Last);
        static constexpr std::size_t count = std::to_underlying(Last) + 1;
        static_assert(count <= 32);

    public:
        static constexpr bool valid(Route route) noexcept {
            return static_cast<std::size_t>(route) < count;
        }

        [[nodiscard]] bool contains(Route route) const noexcept {
            return valid(route) && (enabled.load(std::memory_order_acquire) & bit(route));
        }

        [[nodiscard]] std::optional<std::string> owner(Route route) const {
            if (!valid(route)) {
                return {};
            }
            std::lock_guard lock(mutex);
            return owners[std::to_underlying(route)];
        }

        bool set(Route route, const std::string& plugin, bool active) {
            if (!valid(route)) {
                return false;
            }
            std::lock_guard lock(mutex);
            auto& current = owners[std::to_underlying(route)];
            if (current && *current != plugin) {
                return false;
            }
            if (active) {
                current = plugin;
            } else {
                current.reset();
            }
            publish();
            return true;
        }

        void removeOwner(const std::string& plugin) {
            std::lock_guard lock(mutex);
            for (auto& current : owners) {
                if (current == plugin) {
                    current.reset();
                }
            }
            publish();
        }

        [[nodiscard]] std::vector<Route> routesFor(const std::string& plugin) const {
            std::lock_guard lock(mutex);
            std::vector<Route> routes;
            for (std::size_t i = 0; i < count; ++i) {
                if (owners[i] == plugin) {
                    routes.push_back(static_cast<Route>(i));
                }
            }
            return routes;
        }

    private:
        static constexpr uint32_t bit(Route route) noexcept {
            return uint32_t{1} << std::to_underlying(route);
        }

        // The mask only skips absent routes. Dispatch rechecks ownership under the lock.
        void publish() noexcept {
            uint32_t mask = 0;
            for (std::size_t i = 0; i < count; ++i) {
                if (owners[i]) {
                    mask |= bit(static_cast<Route>(i));
                }
            }
            enabled.store(mask, std::memory_order_release);
        }

        std::atomic<uint32_t> enabled{0};
        mutable std::mutex mutex;
        std::array<std::optional<std::string>, count> owners{};
    };
}
