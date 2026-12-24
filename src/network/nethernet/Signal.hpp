#pragma once
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::nethernet {

    inline constexpr const char* kConnectRequest = "CONNECTREQUEST";
    inline constexpr const char* kConnectResponse = "CONNECTRESPONSE";
    inline constexpr const char* kCandidateAdd = "CANDIDATEADD";
    inline constexpr const char* kConnectError = "CONNECTERROR";

    struct Signal {
        std::string command;
        std::string payload;
        std::string connection;
    };

    std::string StripIdentityLines(const std::string& sdp);
    // The offer of the peer library, written as the game writes it.
    std::string GameOffer(std::string_view sdp, uint64_t session);
    // An answer has to choose: a peer that leaves it open is refused.
    bool PicksHandshakeRole(std::string_view answer);
    // A candidate on its own names the credentials that it belongs to.
    std::string CandidateWithUfrag(std::string candidate, std::string_view ufrag);
    std::optional<Signal> ParseSignal(std::string_view text);
    std::string SignalText(std::string_view command, std::string_view connection, std::string_view payload);

    class CandidateLog {
    public:
        void Add(std::string candidate);
        std::vector<std::string> Snapshot() const;

    private:
        mutable std::mutex m;
        std::vector<std::string> items;
    };

    class SignalInbox {
    public:
        SignalInbox(std::string hostNetworkId, std::string connectionId);

        void Receive(const std::string& from, const std::string& text);
        std::optional<Signal> Next(std::chrono::milliseconds wait);
        // Switch from polling to ordered live delivery without dropping queued signals.
        void Forward(std::function<void(Signal)> handler);

    private:
        const std::string host;
        const std::string connection;
        std::mutex m;
        std::condition_variable cv;
        std::deque<Signal> items;
        std::function<void(Signal)> liveHandler;
        bool draining = false;
        void Drain(std::unique_lock<std::mutex>& lock);
    };

}
