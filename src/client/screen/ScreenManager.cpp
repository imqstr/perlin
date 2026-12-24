#include "client/screen/ScreenManager.hpp"

#include <algorithm>
#include <entt/entity/registry.hpp>
#include <span>
#include <bit>
#include <stdexcept>

namespace perlin::screen {

    struct Manager::Registry {
        struct Controller {
            static constexpr std::size_t page_size = std::bit_ceil(kScreenCount);
            std::unique_ptr<Screen> screen;
        };
        struct CoversGame {};
        struct InWorld {};

        entt::registry world;
        std::array<Screen*, kScreenCount> covering{};
        std::array<Screen*, kScreenCount> inWorld{};
        std::size_t coveringCount = 0;
        std::size_t inWorldCount = 0;

        // Registration is infrequent. Build ordered lists once and keep EnTT lookups out of the frame loop.
        void rebuild() {
            coveringCount = inWorldCount = 0;
            for (auto [entity, controller] : world.view<Controller, CoversGame>().each()) {
                covering[coveringCount++] = controller.screen.get();
            }
            for (auto [entity, controller] : world.view<Controller, InWorld>().each()) {
                inWorld[inWorldCount++] = controller.screen.get();
            }
            const auto rank = [](Screen* screen) {
                return std::ranges::find(kUpdateOrder, screen->GetId()) - kUpdateOrder.begin();
            };
            std::ranges::sort(std::span{inWorld}.first(inWorldCount), {}, rank);
        }
    };

    Manager::Manager() : registry(std::make_unique<Registry>()) {}
    Manager::~Manager() = default;

    Screen& Manager::Adopt(std::unique_ptr<Screen> screen) {
        if (!screen) {
            throw std::invalid_argument("null screen");
        }
        const Id id = screen->GetId();
        Screen*& slot = byId.at(std::to_underlying(id));
        if (slot) {
            throw std::invalid_argument("screen id registered twice");
        }
        auto& world = registry->world;
        const auto entity = world.create();
        try {
            if (screen->GetTraits().coversGame) {
                world.emplace<Registry::CoversGame>(entity);
            }
            switch (id) {
            case Id::Credits:
            case Id::Death:
            case Id::Form:
            case Id::Inventory:
            case Id::Pause:
            case Id::Bed:
            case Id::Chat:
            case Id::Emotes:
                world.emplace<Registry::InWorld>(entity);
                break;
            default:
                break;
            }
            auto& controller = world.emplace<Registry::Controller>(entity, std::move(screen));
            registry->rebuild();
            slot = controller.screen.get();
        } catch (...) {
            world.destroy(entity);
            registry->rebuild();
            throw;
        }
        return *slot;
    }

    bool Manager::Open(Screen& screen) {
        const bool changed = !screen.open;
        screen.open = true;
        return changed;
    }

    bool Manager::Close(Screen& screen) {
        const bool changed = screen.open;
        screen.open = false;
        return changed;
    }

    bool Manager::LeaveWorld(GameSession* live) {
        bool left = false;
        for (Screen* screen : std::span{registry->inWorld}.first(registry->inWorldCount)) {
            if (!screen->IsOpen())
                continue;
            screen->Leave(live);
            Close(*screen);
            left = true;
        }
        return left;
    }

    bool Manager::IsOpen(Id id) const {
        const Screen* screen = Find(id);
        return screen && screen->IsOpen();
    }

    bool Manager::AnyOpen(std::initializer_list<Id> ids) const {
        return std::ranges::any_of(ids, [this](Id id) {
            return IsOpen(id);
        });
    }

    bool Manager::AnyOpen() const {
        return std::ranges::any_of(byId, [](const Screen* screen) {
            return screen && screen->IsOpen();
        });
    }

    bool Manager::AnyCoveringOpen() const {
        const auto candidates = std::span{registry->covering}.first(registry->coveringCount);
        return std::ranges::any_of(candidates, &Screen::IsOpen);
    }

    Screen* Manager::Find(Id id) const {
        return byId.at(std::to_underlying(id));
    }

    std::optional<Id> Manager::notificationTarget() const {
        if (IsOpen(Id::Asset)) {
            return Id::Asset;
        }
        if (owner) {
            return owner;
        }
        for (const Screen* screen : std::span{registry->inWorld}.first(registry->inWorldCount)) {
            if (screen->IsOpen()) {
                return screen->GetId();
            }
        }
        return std::nullopt;
    }
}
