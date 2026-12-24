#pragma once
#include "network/bedrock/ClientIdentity.hpp"
#include "network/Transport.hpp"
#include "util/ServerAddress.hpp"
#include <algorithm>
#include <atomic>
#include "network/nethernet/ReceiveQueue.hpp"
#include "network/nethernet/Framing.hpp"
#include "network/nethernet/Join.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rtc {
    struct Configuration;
}

namespace perlin {

    namespace http {
        class Session;
    }

    namespace friendworld {
        struct Lease;
        class Signaling;
        struct IceServerInfo;
    }

    namespace nethernet {
        class SignalInbox;
        class CandidateLog;
    }

    class NetherNet : public Transport {
    public:
        static constexpr size_t kFragmentSize = nethernet::kFragmentSize;

        NetherNet();
        ~NetherNet() override;

        NetherNet(const NetherNet&) = delete;
        NetherNet& operator=(const NetherNet&) = delete;

        // Before the first connection. Joins by address use no ICE server otherwise.
        static void SetIceServers(const std::string& servers);

        struct ProbeRequest {
            std::string path;
            int timeoutSecs = 0;
            // The connection of a join, which carries the offer afterwards.
            http::Session* join = nullptr;
        };
        // Asks the addresses of a server one after the other. The route that answers is kept.
        static bool Probe(const std::string& host, SignalingRoute& route, NetherNetServerInfo& info,
                          std::string& error, const ProbeRequest& request) {
            const auto candidates = SignalingCandidates(route);
            std::string firstError;
            uint16_t deadPort = 0;
            for (size_t i = 0; i < candidates.size(); ++i) {
                const SignalingRoute candidate = candidates[i];
                if (candidate.port == deadPort)
                    continue;
                auto attempt = request;
                if (i + 1 != candidates.size())
                    attempt.timeoutSecs = std::min(request.timeoutSecs, 3);
                bool unreachable = false;
                if (ProbeAt(host, candidate, info, error, attempt, unreachable)) {
                    route = candidate;
                    return true;
                }
                if (unreachable)
                    deadPort = candidate.port;
                if (firstError.empty())
                    firstError = error;
            }
            error = firstError;
            return false;
        }
        // For the server list.
        static bool Ping(const std::string& host, SignalingRoute route, NetherNetServerInfo& info,
                         std::string& error, int timeoutSecs) {
            return Probe(host, route, info, error,
                         {nethernet::JoinRegistrationPath({}, nethernet::NetworkId()), timeoutSecs});
        }

        using ResolveIdentity = std::function<const ClientIdentity*()>;
        // The route that answers is left in `route`.
        bool Connect(const std::string& host, SignalingRoute& route, const ResolveIdentity& resolveIdentity,
                     int probeTimeout, const nethernet::JoinPreference& preference = {},
                     const std::atomic<bool>* cancelled = nullptr);
        bool ConnectFriend(friendworld::Lease& lease, const ClientIdentity& identity);
        void Disconnect() override;

        bool SendReliable(const std::vector<uint8_t>& data) override;
        bool SendUnreliable(const std::vector<uint8_t>& data) override;
        bool SendPacket(const std::vector<uint8_t>& data) {
            return SendReliable(data);
        }

        bool TryReceive(std::vector<uint8_t>& out) override;
        bool TryReceiveTimed(ReceivedBatch& out) override {
            return receive->queue.Pop(out);
        }
#ifndef __EMSCRIPTEN__
        bool SupportsReceiveWait() const override {
            return true;
        }
        bool WaitForData(std::chrono::milliseconds timeout) override {
            return receive->queue.Wait(timeout);
        }
#endif
        TransportStats Stats() const override;

#ifdef __EMSCRIPTEN__
        void OnWebMessage(bool reliable, const uint8_t* data, size_t size);
        void OnWebClosed();
#endif

        bool IsConnected() const override;
        std::string LastError() const override;
        const NetherNetServerInfo& Info() const override {
            return serverInfo;
        }

    private:
        static bool ProbeAt(const std::string& host, SignalingRoute route, NetherNetServerInfo& info,
                            std::string& error, const ProbeRequest& request, bool& unreachable);
        void OnReliableMessage(const uint8_t* data, size_t size);
        void OnUnreliableMessage(const uint8_t* data, size_t size);

        bool Fail(std::string why);
        std::expected<void, std::string> BuildPeer(const rtc::Configuration& config);
        std::shared_ptr<nethernet::CandidateLog> WirePeerCallbacks();
        std::expected<void, std::string> PrepareOffer();
        // Without an identity the offer carries no assertion.
        std::expected<std::string, std::string> BuildPeerOffer(const ClientIdentity* identity,
                                                               const std::string& issuer);
        std::expected<void, std::string> SendOffer(friendworld::Lease& lease, const std::string& connectionId,
                                                   const std::string& offer,
                                                   const nethernet::CandidateLog& candidates);
        void AddRemoteCandidate(const std::string& text);
        std::expected<void, std::string> AwaitChannelOpen(const friendworld::Lease& lease,
                                                          nethernet::SignalInbox& inbox);
        std::expected<void, std::string> NegotiateWithHost(friendworld::Lease& lease,
                                                           const ClientIdentity& identity,
                                                           const nethernet::CandidateLog& candidates);

        // Keeps listening to the host after the channel opens: Bedrock hosts trickle
        // further ICE candidates (relay routes in particular) after their answer.
        void ListenAfterConnect(friendworld::Lease& lease,
                                const std::shared_ptr<nethernet::SignalInbox>& inbox);
        std::string connectionId;
        std::weak_ptr<friendworld::Signaling> lateSignaling;

        std::shared_ptr<int> life = std::make_shared<int>(0);
        std::atomic<bool> connected{false};
        std::string lastError;
        NetherNetServerInfo serverInfo;

        struct Signals;
        struct Impl;
        std::unique_ptr<Impl> impl;

        struct ReceiveState {
            ReceiveQueue queue;
            nethernet::FragmentAssembler assembler;
            std::mutex assemblerMutex;
            // False when the peer broke the framing.
            bool Reliable(const uint8_t* data, size_t size) {
                std::vector<uint8_t> whole;
                std::lock_guard lock(assemblerMutex);
                if (assembler.Push({data, size}, whole))
                    queue.Push(std::move(whole));
                return !assembler.Malformed();
            }
            void Unreliable(const uint8_t* data, size_t size) {
                if (size)
                    queue.Push(std::vector<uint8_t>(data + 1, data + size));
            }
        };
        std::shared_ptr<ReceiveState> receive = std::make_shared<ReceiveState>();
    };

}
