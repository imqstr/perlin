#include "client/services/discord/DiscordRpc.hpp"
#include "client/services/discord/DiscordLaunch.hpp"
#include "util/UrlHandlerRegistration.hpp"

#include <cctype>

#include "util/Json.hpp"
#include "util/Log.hpp"
#include "util/FileIo.hpp"
#include "util/JsonText.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>

#if defined(_WIN32) && !defined(PERLIN_UWP)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define PERLIN_DISCORD_IPC 1
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE
#define PERLIN_DISCORD_UNIX 1
#endif
#elif (defined(__linux__) && !defined(__ANDROID__)) || defined(__FreeBSD__) || defined(__OpenBSD__) ||       \
    defined(__NetBSD__)
#define PERLIN_DISCORD_UNIX 1
#endif

#ifdef PERLIN_DISCORD_UNIX
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#define PERLIN_DISCORD_IPC 1
#endif

namespace perlin::discord {
    namespace {
        enum Opcode : uint32_t { Handshake = 0, Frame = 1, Close = 2, Ping = 3, Pong = 4 };

        constexpr int kIpcSlotCount = 10;
        constexpr size_t kMaxActivityJoins = 4;
        constexpr size_t kMaxAcceptedRequests = 8;
        constexpr size_t kMaxUserIdBytes = 32;

        std::string Field(std::string text, size_t maxBytes = 128) {
            if (text.size() > maxBytes) {
                size_t cut = maxBytes;
                while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80)
                    cut--;
                text.resize(cut);
            }
            if (!text.empty() && text.size() < 2)
                text += ' ';
            return text;
        }

        int ProcessId() {
#if defined(_WIN32) && !defined(PERLIN_UWP)
            return static_cast<int>(GetCurrentProcessId());
#elif defined(PERLIN_DISCORD_IPC)
            return static_cast<int>(getpid());
#else
            return 0;
#endif
        }
    }

#if defined(_WIN32) && !defined(PERLIN_UWP)
    struct Client::Pipe {
        HANDLE handle = INVALID_HANDLE_VALUE;
        bool Open() {
            for (int i = 0; i < kIpcSlotCount; i++) {
                const std::string name = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
                handle = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0,
                                     nullptr);
                if (handle != INVALID_HANDLE_VALUE)
                    return true;
            }
            return false;
        }
        void Shut() {
            if (handle != INVALID_HANDLE_VALUE)
                CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
        bool Write(const void* data, size_t len) {
            DWORD wrote = 0;
            return WriteFile(handle, data, static_cast<DWORD>(len), &wrote, nullptr) && wrote == len;
        }
        int Available(int timeoutMs) {
            constexpr int pollIntervalMs = 20;
            for (int waited = 0;; waited += pollIntervalMs) {
                DWORD avail = 0;
                if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &avail, nullptr))
                    return -1;
                if (avail > 0)
                    return 1;
                if (waited >= timeoutMs)
                    return 0;
                Sleep(pollIntervalMs);
            }
        }
        bool Read(void* data, size_t len) {
            auto* p = static_cast<uint8_t*>(data);
            while (len > 0) {
                DWORD got = 0;
                if (!ReadFile(handle, p, static_cast<DWORD>(len), &got, nullptr) || got == 0)
                    return false;
                p += got;
                len -= got;
            }
            return true;
        }
        ~Pipe() {
            Shut();
        }
    };
#elif defined(PERLIN_DISCORD_IPC)
    struct Client::Pipe {
        int fd = -1;
        bool Open() {
            std::vector<std::string> roots;
            for (const char* env : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
                if (const char* v = std::getenv(env); v && *v)
                    roots.emplace_back(v);
            roots.emplace_back("/tmp");
            static const char* kSubdirs[] = {"",
                                             "app/com.discordapp.Discord/",
                                             "app/com.discordapp.DiscordCanary/",
                                             "snap.discord/",
                                             "snap.discord-canary/",
                                             ".flatpak/dev.vencord.Vesktop/xdg-run/"};
            for (const std::string& root : roots)
                for (const char* sub : kSubdirs)
                    for (int i = 0; i < kIpcSlotCount; i++) {
                        std::string path = root;
                        if (!path.empty() && path.back() != '/')
                            path += '/';
                        path += std::string(sub) + "discord-ipc-" + std::to_string(i);
                        sockaddr_un addr{};
                        if (path.size() >= sizeof addr.sun_path)
                            continue;
                        addr.sun_family = AF_UNIX;
                        std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
                        const int s = socket(AF_UNIX, SOCK_STREAM, 0);
                        if (s < 0)
                            return false;
#ifdef SO_NOSIGPIPE
                        const int one = 1;
                        setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
                        if (connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0) {
                            fd = s;
                            return true;
                        }
                        close(s);
                    }
            return false;
        }
        void Shut() {
            if (fd >= 0)
                close(fd);
            fd = -1;
        }
        bool Write(const void* data, size_t len) {
            const auto* p = static_cast<const uint8_t*>(data);
            while (len > 0) {
#ifdef MSG_NOSIGNAL
                const ssize_t n = send(fd, p, len, MSG_NOSIGNAL);
#else
                const ssize_t n = send(fd, p, len, 0);
#endif
                if (n <= 0)
                    return false;
                p += n;
                len -= static_cast<size_t>(n);
            }
            return true;
        }
        int Available(int timeoutMs) {
            pollfd pfd{fd, POLLIN, 0};
            const int r = poll(&pfd, 1, timeoutMs);
            if (r < 0 || (r > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) && !(pfd.revents & POLLIN)))
                return -1;
            return r > 0 ? 1 : 0;
        }
        bool Read(void* data, size_t len) {
            auto* p = static_cast<uint8_t*>(data);
            while (len > 0) {
                const ssize_t n = recv(fd, p, len, 0);
                if (n <= 0)
                    return false;
                p += n;
                len -= static_cast<size_t>(n);
            }
            return true;
        }
        ~Pipe() {
            Shut();
        }
    };
#else
    struct Client::Pipe {
        bool Open() {
            return false;
        }
        void Shut() {}
        bool Write(const void*, size_t) {
            return false;
        }
        int Available(int) {
            return -1;
        }
        bool Read(void*, size_t) {
            return false;
        }
    };
#endif

    namespace {
        template <class P> bool Send(P& pipe, uint32_t op, const std::string& json) {
            constexpr size_t headerBytes = 2 * sizeof(uint32_t);
            std::vector<uint8_t> frame(headerBytes + json.size());
            const uint32_t len = static_cast<uint32_t>(json.size());
            std::memcpy(frame.data(), &op, sizeof(op));
            std::memcpy(frame.data() + sizeof(op), &len, sizeof(len));
            std::memcpy(frame.data() + headerBytes, json.data(), json.size());
            return pipe.Write(frame.data(), frame.size());
        }

        template <class P> bool Receive(P& pipe, uint32_t& op, std::string& json) {
            uint32_t header[2];
            if (!pipe.Read(header, sizeof header))
                return false;
            constexpr uint32_t maxPayloadBytes = 1u << 20;
            const auto payloadBytes = header[1];
            if (payloadBytes > maxPayloadBytes)
                return false;
            op = header[0];
            json.resize(payloadBytes);
            return payloadBytes == 0 || pipe.Read(json.data(), payloadBytes);
        }
    }

    bool Supported() {
#if defined(PERLIN_DISCORD_IPC)
        return true;
#else
        return false;
#endif
    }

    Client::Client(std::string applicationId) : appId(std::move(applicationId)) {
        if (Supported())
            worker = std::thread([this] {
                Run();
            });
    }

    Client::~Client() {
        stop = true;
        wake.notify_all();
        if (worker.joinable())
            worker.join();
    }

    void Client::Set(std::optional<Presence> presence) {
        std::lock_guard lock(mutex);
        if (presence == wanted)
            return;
        wanted = std::move(presence);
        wantedGeneration++;
        wake.notify_all();
    }

    std::optional<std::string> Client::TakeJoin() {
        std::lock_guard lock(mutex);
        if (joins.empty())
            return std::nullopt;
        std::string s = std::move(joins.front());
        joins.pop_front();
        return s;
    }

    std::optional<JoinRequest> Client::TakeAccepted() {
        std::lock_guard lock(mutex);
        if (accepted.empty())
            return std::nullopt;
        JoinRequest r = std::move(accepted.front());
        accepted.pop_front();
        return r;
    }

    std::string Client::User() const {
        std::lock_guard lock(mutex);
        return user;
    }

    std::string Client::Nonce() {
        return std::to_string(++nonce);
    }

    std::string Client::ActivityJson(const std::optional<Presence>& presence) const {
        if (!presence)
            return "null";
        std::string activity = "{";
        bool first = true;
        const auto add = [&](const std::string& key, const std::string& value) {
            activity += (first ? "\"" : ",\"") + key + "\":" + value;
            first = false;
        };
        if (!presence->details.empty())
            add("details", json::Quote(Field(presence->details)));
        if (!presence->state.empty())
            add("state", json::Quote(Field(presence->state)));
        if (presence->startUnix > 0)
            add("timestamps", "{\"start\":" + std::to_string(presence->startUnix) + "}");
        constexpr size_t maxAssetBytes = 256;
        std::string assets;
        const auto asset = [&](const char* key, const std::string& value) {
            if (!value.empty())
                assets += (assets.empty() ? "\"" : ",\"") + std::string(key) +
                          "\":" + json::Quote(Field(value, maxAssetBytes));
        };
        asset("large_image", presence->largeImage);
        asset("large_text", presence->largeText);
        asset("small_image", presence->smallImage);
        asset("small_text", presence->smallText);
        if (!assets.empty())
            add("assets", "{" + assets + "}");
        if (!presence->partyId.empty()) {
            std::string party = "{\"id\":" + json::Quote(Field(presence->partyId));
            if (presence->partyMax > 0)
                party += ",\"size\":[" + std::to_string(std::max(1, presence->partySize)) + "," +
                         std::to_string(std::max({1, presence->partySize, presence->partyMax})) + "]";
            add("party", party + "}");
        }
        if (!presence->joinSecret.empty()) {
            add("secrets", "{\"join\":" + json::Quote(Field(presence->joinSecret)) + "}");
        } else if (!presence->buttons.empty()) {
            constexpr size_t maxButtons = 2;
            constexpr size_t maxLabelBytes = 32;
            constexpr size_t maxUrlBytes = 512;
            std::string buttons = "[";
            for (size_t i = 0; i < presence->buttons.size() && i < maxButtons; i++)
                buttons += (i ? ",{\"label\":" : "{\"label\":") +
                           json::Quote(Field(presence->buttons[i].first, maxLabelBytes)) +
                           ",\"url\":" + json::Quote(Field(presence->buttons[i].second, maxUrlBytes)) + "}";
            add("buttons", buttons + "]");
        }
        add("instance", "false");
        return activity + "}";
    }

    void Client::Handle(Pipe& pipe, const std::string& text) {
        const auto doc = json::Document::Parse(text);
        if (!doc)
            return;
        const json::View root = doc->root();
        const std::string evt = root["evt"].str();
        const std::string cmd = root["cmd"].str();
        if (evt == "READY") {
            std::lock_guard lock(mutex);
            user = root["data"]["user"]["username"].str();
            return;
        }
        if (evt == "ERROR") {
            Log("discord", "{} failed: {}", cmd, root["data"]["message"].str());
            return;
        }
        if (cmd != "DISPATCH")
            return;
        if (evt == "ACTIVITY_JOIN") {
            std::lock_guard lock(mutex);
            if (joins.size() < kMaxActivityJoins)
                joins.push_back(root["data"]["secret"].str());
        } else if (evt == "ACTIVITY_JOIN_REQUEST") {
            JoinRequest r{root["data"]["user"]["id"].str(), root["data"]["user"]["username"].str()};
            if (r.userId.empty() || r.userId.size() > kMaxUserIdBytes ||
                !std::ranges::all_of(r.userId, [](char c) {
                    return c >= '0' && c <= '9';
                }))
                return;
            const bool yes = autoAccept.load();
            Send(pipe, Frame,
                 std::string("{\"cmd\":\"") + (yes ? "SEND_ACTIVITY_JOIN_INVITE" : "CLOSE_ACTIVITY_REQUEST") +
                     "\",\"args\":{\"user_id\":\"" + r.userId + "\"},\"nonce\":\"" + Nonce() + "\"}");
            if (yes) {
                std::lock_guard lock(mutex);
                if (accepted.size() < kMaxAcceptedRequests)
                    accepted.push_back(std::move(r));
            }
        }
    }

    bool Client::Session(Pipe& pipe) {
        if (!Send(pipe, Handshake, "{\"v\":1,\"client_id\":\"" + json::Escape(appId) + "\"}"))
            return false;
        uint32_t op = 0;
        std::string text;
        constexpr int handshakeTimeoutMs = 5000;
        if (pipe.Available(handshakeTimeoutMs) <= 0 || !Receive(pipe, op, text) || op != Frame)
            return false;
        Handle(pipe, text);
        connected = true;
        const std::string name = User();
        Log("discord", "connected to Discord{}", name.empty() ? std::string() : " as " + name);
        for (const char* evt : {"ACTIVITY_JOIN", "ACTIVITY_JOIN_REQUEST"})
            if (!Send(pipe, Frame,
                      std::string("{\"cmd\":\"SUBSCRIBE\",\"evt\":\"") + evt + "\",\"nonce\":\"" + Nonce() +
                          "\"}"))
                return false;
        uint64_t sentGeneration = 0;
        constexpr auto initialActivityAge = std::chrono::seconds(10);
        constexpr auto activityInterval = std::chrono::seconds(4);
        constexpr int pollTimeoutMs = 250;
        auto lastSent = std::chrono::steady_clock::now() - initialActivityAge;
        while (!stop) {
            std::optional<Presence> presence;
            uint64_t generation = 0;
            {
                std::lock_guard lock(mutex);
                generation = wantedGeneration;
                presence = wanted;
            }
            const auto now = std::chrono::steady_clock::now();
            if (generation != sentGeneration && now - lastSent >= activityInterval) {
                const std::string body =
                    "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(ProcessId()) +
                    ",\"activity\":" + ActivityJson(presence) + "},\"nonce\":\"" + Nonce() + "\"}";
                if (!Send(pipe, Frame, body))
                    return false;
                sentGeneration = generation;
                lastSent = now;
            }
            const int ready = pipe.Available(pollTimeoutMs);
            if (ready < 0)
                return false;
            if (ready == 0)
                continue;
            if (!Receive(pipe, op, text))
                return false;
            if (op == Ping) {
                if (!Send(pipe, Pong, text))
                    return false;
            } else if (op == Close) {
                Log("discord", "Discord closed the connection: {}", text.substr(0, 200));
                return false;
            } else if (op == Frame) {
                Handle(pipe, text);
            }
        }
        return true;
    }

    void Client::Run() {
        constexpr int maxBackoffSeconds = 30;
        constexpr int reconnectSeconds = 5;
        int delaySeconds = 2;
        while (!stop) {
            Pipe pipe;
            if (pipe.Open()) {
                Session(pipe);
                pipe.Shut();
                if (connected.exchange(false))
                    Log("discord", "disconnected from Discord");
                delaySeconds = reconnectSeconds;
            } else {
                delaySeconds = std::min(delaySeconds * 2, maxBackoffSeconds);
            }
            std::unique_lock lock(mutex);
            wake.wait_for(lock, std::chrono::seconds(delaySeconds), [this] {
                return stop.load();
            });
        }
    }

    std::string ServerFromUrl(const std::string& url) {
        if (url.size() <= kLaunchUrlPrefix.size() || !url.starts_with(kLaunchUrlPrefix))
            return {};
        std::string rest = url.substr(kLaunchUrlPrefix.size());
        if (const size_t querySeparator = rest.find_first_of("?#"); querySeparator != std::string::npos) {
            const std::string query = rest.substr(querySeparator + 1);
            rest.erase(querySeparator);
            if (rest.empty() || rest == "join" || rest == "connect") {
                constexpr std::string_view serverKey = "server=";
                const size_t keyPosition = query.find(serverKey);
                if (keyPosition == std::string::npos)
                    return {};
                rest = query.substr(keyPosition + serverKey.size());
                rest = rest.substr(0, rest.find('&'));
            }
        }
        for (const char* verb : {"join/", "connect/", "server/"})
            if (rest.starts_with(verb))
                rest.erase(0, std::char_traits<char>::length(verb));
        while (!rest.empty() && rest.back() == '/')
            rest.pop_back();
        std::string address;
        for (size_t i = 0; i < rest.size(); i++) {
            if (rest[i] == '%' && i + 2 < rest.size() &&
                std::isxdigit(static_cast<unsigned char>(rest[i + 1])) &&
                std::isxdigit(static_cast<unsigned char>(rest[i + 2]))) {
                address += static_cast<char>(std::stoi(rest.substr(i + 1, 2), nullptr, 16));
                i += 2;
            } else
                address += rest[i];
        }

        for (char c : address)
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == ':' ||
                  c == '_' || c == '[' || c == ']'))
                return {};
        return address;
    }

    bool RegisterUrlScheme(const std::string& scheme, const std::string& executable) {
        if (scheme.empty() || executable.empty())
            return false;
#if defined(_WIN32) && !defined(PERLIN_UWP)
        return platform::RegisterWindowsProtocol("Software\\Classes\\" + scheme, "URL:Perlin", executable);
#elif defined(PERLIN_HAS_XDG_URL_HANDLER)
        return platform::RegisterXdgHandler("perlin-url-" + scheme + ".desktop", "Game;",
                                            "x-scheme-handler/" + scheme, executable);
#else
        return false;
#endif
    }

    bool RegisterLaunch(const std::string& applicationId, const std::string& executable) {
        if (applicationId.empty() || executable.empty())
            return false;
#if defined(_WIN32) && !defined(PERLIN_UWP)
        return platform::RegisterWindowsProtocol("Software\\Classes\\discord-" + applicationId,
                                                 "URL:Run game " + applicationId + " protocol", executable);
#elif defined(__APPLE__) && defined(PERLIN_DISCORD_UNIX)
        const char* home = std::getenv("HOME");
        if (!home)
            return false;
        std::error_code ec;
        const std::filesystem::path dir =
            std::filesystem::path(home) / "Library/Application Support/discord/games";
        std::filesystem::create_directories(dir, ec);
        std::ofstream(dir / (applicationId + ".json"), std::ios::trunc)
            << "{\"command\": \"" << json::Escape(executable) << "\"}";
        return !ec;
#elif defined(PERLIN_HAS_XDG_URL_HANDLER)
        return platform::RegisterXdgHandler("discord-" + applicationId + ".desktop", "Discord;Games;",
                                            "x-scheme-handler/discord-" + applicationId, executable);
#else
        return false;
#endif
    }
}
