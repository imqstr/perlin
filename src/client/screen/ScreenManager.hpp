#pragma once
#include "client/screen/Screen.hpp"

#include <initializer_list>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <array>
#include <concepts>

namespace perlin::screen {

    class Manager {
    public:
        Manager();
        ~Manager();
        Manager(const Manager&) = delete;
        Manager& operator=(const Manager&) = delete;

        template <class T, class... Args> T& Emplace(Args&&... args) {
            auto screen = std::make_unique<T>(std::forward<Args>(args)...);
            T& ref = *screen;
            Adopt(std::move(screen));
            return ref;
        }

        Screen& Adopt(std::unique_ptr<Screen> screen);

        bool Open(Screen& screen);
        bool Close(Screen& screen);
        // Closes every screen that belongs to the world and says whether one was open.
        bool LeaveWorld(GameSession* live);

        bool IsOpen(Id id) const;
        bool AnyOpen(std::initializer_list<Id> ids) const;
        bool AnyOpen() const;
        bool AnyCoveringOpen() const;
        Screen* Find(Id id) const;

        [[nodiscard]] std::optional<Id> notificationTarget() const;

        void Update(Frame& frame, const std::function<bool(Id)>& replace = {}) {
            if (replace) {
                dispatch(
                    frame,
                    [](Id) {
                        return true;
                    },
                    replace);
            } else {
                dispatch(frame, nullptr, nullptr);
            }
        }

        template <std::predicate<Id> Eligible, std::predicate<Id> Replace>
        void Update(Frame& frame, Eligible eligible, Replace replace) {
            dispatch(frame, eligible, replace);
        }

        std::optional<Id> FrameOwner() const {
            return owner;
        }
        bool TookFrame(Id id) const {
            return owner == id;
        }

    private:
        template <class Eligible, class Replace>
        void dispatch(Frame& frame, Eligible&& eligible, Replace&& replace) {
            owner.reset();
            // Closed screens can open in Update. Test visibility only for plugin interception.
            for (const Id id : kUpdateOrder) {
                Screen* screen = byId[std::to_underlying(id)];
                if (!screen) {
                    continue;
                }
                if constexpr (!std::same_as<Replace, std::nullptr_t>) {
                    if (eligible(id) && screen->IsOpen() && replace(id)) {
                        owner = id;
                        return;
                    }
                }
                if (screen->Update(frame) == Claim::Frame) {
                    owner = id;
                    return;
                }
            }
        }

        struct Registry;
        std::unique_ptr<Registry> registry;
        std::array<Screen*, kScreenCount> byId{};
        std::optional<Id> owner;
    };
}
