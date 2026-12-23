#pragma once
#include "network/bedrock/ClientIdentity.hpp"
#include "network/Transport.hpp"
#include "util/ServerAddress.hpp"
#include <algorithm>
#include <atomic>
#include "network/ReceiveQueue.hpp"
#include "network/NetherNetFraming.hpp"
#include "network/NetherNetJoin.hpp"
#include <cstdint>
#include <expected>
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

        static void SetIceServers(const std::string& servers);

        // Tries the signaling addresses in the game's order: HTTPS on the
        // port (and on 443 for the default port), then plain HTTP on the same
        // ports. The route that answers is kept for the join.
        static bool Probe(const std::string& host, SignalingRoute& route, NetherNetServerInfo& info,
                          std::string& error, int timeoutSecs, const std::string& registration = {},
                          bool* registered = nullptr, http::Session* signaling = nullptr,
                          nethernet::JoinGate* gate = nullptr) {
            const auto candidates = SignalingCandidates(route);
            std::string firstError;
            for (size_t i = 0; i < candidates.size(); ++i) {
                const SignalingRoute candidate = candidates[i];
                const bool last = i + 1 == candidates.size();
                if (ProbeAt(host, candidate, info, error, last ? timeoutSecs : std::min(timeoutSecs, 3),
                            registration, registered, signaling, gate)) {
                    route = candidate;
                    return true;
                }
                if (gate && gate->rejected)
                    return false;
                if (firstError.empty())
                    firstError = error;
            }
            error = firstError;
            return false;
        }
        static bool ProbeLocal(const std::string& host, uint16_t port, NetherNetServerInfo& info,
                               std::string& error, int timeoutSecs) {
            return ProbeAt(host, {port, 0, false}, info, error, timeoutSecs);
        }

        using ResolveIdentity = std::function<const ClientIdentity*()>;
        bool Connect(const std::string& host, SignalingRoute route, const ResolveIdentity& resolveIdentity,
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
                            std::string& error, int timeoutSecs, const std::string& registration = {},
                            bool* registered = nullptr, http::Session* signaling = nullptr,
                            nethernet::JoinGate* gate = nullptr);
        void OnReliableMessage(const uint8_t* data, size_t size);
        void OnUnreliableMessage(const uint8_t* data, size_t size);

        bool Fail(std::string why);
        std::expected<void, std::string> BuildPeer(const rtc::Configuration& config);
        std::shared_ptr<nethernet::CandidateLog> WirePeerCallbacks();
        std::expected<void, std::string> OpenChannels();
        std::expected<std::string, std::string> BuildPeerOffer(const friendworld::Lease& lease,
                                                               const ClientIdentity& identity);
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
            std::vector<uint8_t> reassembly;
            std::mutex reassemblyMutex;
            void Reliable(const uint8_t* data, size_t size) {
                if (!size)
                    return;
                std::lock_guard lock(reassemblyMutex);
                if (data[0] == 0 && reassembly.empty()) {
                    queue.Push(std::vector<uint8_t>(data + 1, data + size));
                    return;
                }
                reassembly.insert(reassembly.end(), data + 1, data + size);
                if (data[0] == 0) {
                    queue.Push(std::move(reassembly));
                    reassembly.clear();
                }
            }
            void Unreliable(const uint8_t* data, size_t size) {
                if (size)
                    queue.Push(std::vector<uint8_t>(data + 1, data + size));
            }
        };
        std::shared_ptr<ReceiveState> receive = std::make_shared<ReceiveState>();
    };

}
