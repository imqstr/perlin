#include "network/session/handler/Routes.hpp"

#include "network/session/Decode.hpp"
#include "network/session/handler/Handlers.hpp"
#include "server/Server.hpp"

#include <algorithm>
#include <concepts>
#include <functional>
#include <tuple>
#include <type_traits>

namespace perlin::server {
    namespace {
        using State = Session::State;

        // A parameter of a handler: the session, or the part of the server with this type.
        template <class T> T& partOf(Server& s, Session& who) {
            if constexpr (std::same_as<T, Session>) {
                return who;
            } else {
                using Part = std::remove_const_t<T>;
                auto parts =
                    std::tie(s.rate, s.clock, s.players, s.sleep, s.blocks, s.touches, s.actors, s.items,
                             s.windows, s.events, s.content, s.commands, s.digging, s.equipment, s.itemUse,
                             s.attack, s.damage, s.death, s.clicks, s.requests);
                if constexpr (std::same_as<Part, BlockWorld>) {
                    return s.blocks;
                } else {
                    return std::get<Part&>(parts);
                }
            }
        }

        template <class Packet, class... Parts>
        bool call(void (*handler)(const Packet&, Parts&...), const Packet& packet, Server& server,
                  Session& who) {
            handler(packet, partOf<Parts>(server, who)...);
            return true;
        }
        template <class Packet, class... Parts>
        bool call(bool (*handler)(const Packet&, Parts&...), const Packet& packet, Server& server,
                  Session& who) {
            return handler(packet, partOf<Parts>(server, who)...);
        }

        template <class Result, class Packet, class... Parts>
        Packet packetOf(Result (*)(const Packet&, Parts&...));

        using Handle = void (*)(std::span<const uint8_t> body, Server& server, Session& who);

        struct Route {
            uint32_t id;
            Handle handle;
            bool (*accepts)(State);
            bool whilePaused; // also while a private host has paused the game
        };

        bool always(State) {
            return true;
        }
        bool inGame(State state) {
            return state == State::InGame;
        }
        bool inWorld(State state) {
            return state == State::InGame || state == State::Loading;
        }

        // Decodes the packet once and gives it to each handler in turn.
        template <auto First, auto... Rest>
        constexpr Route on(bool (*accepts)(State) = inGame, bool whilePaused = false) {
            using Packet = decltype(packetOf(First));
            return {Packet::kId,
                    [](std::span<const uint8_t> body, Server& server, Session& who) {
                        Packet packet;
                        if (Decode(body, packet)) {
                            (call(First, packet, server, who) && ... && call(Rest, packet, server, who));
                        }
                    },
                    accepts, whilePaused};
        }

        // The steps of the login check the state and the packet themselves.
        template <class Packet, auto Step> constexpr Route login(bool whilePaused = false) {
            return {Packet::kId,
                    [](std::span<const uint8_t> body, Server&, Session& who) {
                        if constexpr (std::invocable<decltype(Step), Session&, std::span<const uint8_t>>) {
                            std::invoke(Step, who, body);
                        } else {
                            std::invoke(Step, who);
                        }
                    },
                    always, whilePaused};
        }

        using namespace handler;

        constexpr Route kRoutes[]{
            login<proto::RequestNetworkSettingsPacket, &Session::OnRequestSettings>(),
            login<proto::LoginPacket, &Session::OnLogin>(),
            login<proto::ClientToServerHandshakePacket, &Session::OnClientHandshake>(),
            login<proto::ResourcePackClientResponsePacket, &Session::OnPackResponse>(),
            login<proto::ResourcePackChunkRequestPacket, &Session::OnPackChunkRequest>(),
            login<proto::RequestChunkRadiusPacket, &Session::OnChunkRadius>(true),
            login<proto::SetLocalPlayerAsInitializedPacket, &Session::OnInitialized>(),

            on<reportViolation>(always, true),
            on<noteDisconnect>(always, true),
            on<answerTickSync>(always, true),
            on<answerLatency>(always, true),
            on<receiveModMessage>(),

            on<chat>(),
            on<runCommand>(),
            on<answerForm>(),
            on<animate>(),
            on<changeSkin>(inGame, true),
            on<emote>(),
            on<makeSound>(),

            on<moveByInput, changeStance, moveAndFall, digByInput, clickByInput, moveItemsByInput>(inWorld),
            on<moveWithoutInput>(inWorld),
            on<confirmDimension, act, digByAction>(inGame, true),
            on<respawn>(),

            on<throwFromSlot, resync, useOnEntity, releaseItem, click>(),
            on<moveItems>(inGame, true),
            on<selectSlot>(),
            on<pickBlock>(),
            on<openInventory>(),
            on<closeWindow>(),
            on<toggleCrafterSlot>(),
        };
    }

    void route(uint32_t id, std::span<const uint8_t> body, Session& who, Server& server) {
        const auto* const found = std::ranges::find(kRoutes, id, &Route::id);
        if (found == std::end(kRoutes) || !found->accepts(who.GetState())) {
            return;
        }
        // A pause stops the game, not the connection. What came before it has been handled in order.
        if (server.rate.Paused() && who.InGame() && !found->whilePaused) {
            return;
        }
        found->handle(body, server, who);
    }
}
