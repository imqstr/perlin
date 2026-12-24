#include "network/nethernet/Signal.hpp"

#include "util/Strings.hpp"

#include <map>
#include <sstream>

namespace perlin::nethernet {

    std::string StripIdentityLines(const std::string& sdp) {
        std::istringstream in(sdp);
        std::string line, out;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.starts_with("a=identity"))
                continue;
            out += line + "\r\n";
        }
        return out;
    }

    namespace {
        struct Destination {
            std::string address = "0.0.0.0", port = "9";
            int preference = 0;
            bool ipv6 = false;
        };

        // The most reachable UDP candidate, and any IPv4 address before IPv6.
        void Consider(Destination& best, const std::string& candidate) {
            std::istringstream in(candidate);
            std::string foundation, component, transport, priority, address, port, typ, type;
            in >> foundation >> component >> transport >> priority >> address >> port >> typ >> type;
            const int preference = type == "relay" ? 3 : type == "srflx" ? 2 : type == "host" ? 1 : 0;
            const bool ipv6 = address.contains(':');
            if (component != "1" || str::Lower(transport) != "udp" || preference == 0)
                return;
            if (best.preference && (ipv6 == best.ipv6 ? preference <= best.preference : ipv6))
                return;
            best = {address, port, preference, ipv6};
        }
    }

    std::string GameOffer(std::string_view sdp, uint64_t session) {
        std::map<std::string, std::string> values;
        std::string candidates;
        Destination destination;
        std::istringstream in{std::string(sdp)};
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && line.back() == '\r')
                line.pop_back();
            const size_t colon = line.find(':');
            if (!line.starts_with("a=") || colon == std::string::npos)
                continue;
            const std::string name = line.substr(2, colon - 2), value = line.substr(colon + 1);
            if (name == "candidate") {
                Consider(destination, value);
                candidates += line + "\r\n";
            } else {
                values.insert_or_assign(name, value);
            }
        }
        std::ostringstream out;
        out << "v=0\r\no=- " << session << " 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\n"
            << "a=group:BUNDLE 0\r\na=extmap-allow-mixed\r\na=msid-semantic: WMS\r\n"
            << "m=application " << destination.port << " UDP/DTLS/SCTP webrtc-datachannel\r\n"
            << "c=IN " << (destination.ipv6 ? "IP6 " : "IP4 ") << destination.address << "\r\n"
            << candidates << "a=ice-ufrag:" << values["ice-ufrag"] << "\r\na=ice-pwd:" << values["ice-pwd"]
            << "\r\na=ice-options:trickle\r\na=fingerprint:" << values["fingerprint"]
            << "\r\na=setup:" << values["setup"] << "\r\na=mid:0\r\na=sctp-port:" << values["sctp-port"]
            << "\r\na=max-message-size:" << values["max-message-size"] << "\r\n";
        return out.str();
    }

    bool PicksHandshakeRole(std::string_view answer) {
        return !answer.contains("a=setup:actpass");
    }

    std::string CandidateWithUfrag(std::string candidate, std::string_view ufrag) {
        constexpr std::string_view generation = " generation 0";
        const size_t at = candidate.find(generation);
        if (at != std::string::npos && !ufrag.empty() && !candidate.contains(" ufrag "))
            candidate.insert(at + generation.size(), " ufrag " + std::string(ufrag));
        return candidate;
    }

    std::optional<Signal> ParseSignal(std::string_view text) {
        const size_t a = text.find(' ');
        const size_t b = a == std::string_view::npos ? a : text.find(' ', a + 1);
        if (b == std::string_view::npos)
            return std::nullopt;
        return Signal{std::string(text.substr(0, a)), std::string(text.substr(b + 1)),
                      std::string(text.substr(a + 1, b - a - 1))};
    }

    std::string SignalText(std::string_view command, std::string_view connection, std::string_view payload) {
        std::string text(command);
        text.append(1, ' ').append(connection).append(1, ' ').append(payload);
        return text;
    }

    void CandidateLog::Add(std::string candidate) {
        std::lock_guard lock(m);
        items.push_back(std::move(candidate));
    }

    std::vector<std::string> CandidateLog::Snapshot() const {
        std::lock_guard lock(m);
        return items;
    }

    SignalInbox::SignalInbox(std::string hostNetworkId, std::string connectionId)
        : host(str::Lower(std::move(hostNetworkId))), connection(std::move(connectionId)) {}

    void SignalInbox::Receive(const std::string& from, const std::string& text) {
        if (str::Lower(from) != host)
            return;
        auto signal = ParseSignal(text);
        if (!signal || signal->connection != connection)
            return;
        std::unique_lock lock(m);
        items.push_back(std::move(*signal));
        cv.notify_all();
        Drain(lock);
    }

    void SignalInbox::Forward(std::function<void(Signal)> handler) {
        std::unique_lock lock(m);
        liveHandler = std::move(handler);
        Drain(lock);
    }

    void SignalInbox::Drain(std::unique_lock<std::mutex>& lock) {
        if (draining || !liveHandler)
            return;
        draining = true;
        while (!items.empty()) {
            auto handler = liveHandler;
            auto signal = std::move(items.front());
            items.pop_front();
            lock.unlock();
            try {
                handler(std::move(signal));
            } catch (...) {
                lock.lock();
                draining = false;
                throw;
            }
            lock.lock();
        }
        draining = false;
    }

    std::optional<Signal> SignalInbox::Next(std::chrono::milliseconds wait) {
        std::unique_lock lock(m);
        cv.wait_for(lock, wait, [&] {
            return !items.empty();
        });
        if (items.empty())
            return std::nullopt;
        Signal s = std::move(items.front());
        items.pop_front();
        return s;
    }

}
