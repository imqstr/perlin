// Replays sessions recorded from the 1.8.9 client (tools/java189_reference) through the real
// session, player and interaction code, and compares every outgoing packet and the raw bits of
// the player's position and motion after each tick.
#include "client/selftest/InteractionFixture.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/selftest/MovementProtocolFixtures.hpp"
#include "client/selftest/SelfTests.hpp"
#include "util/EnvVar.hpp"

#include <algorithm>
#include <bit>
#include <bitset>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>

namespace perlin::selftest {
    namespace {
        java::Bytes FromHex(std::string_view text) {
            const auto digit = [](char c) {
                return static_cast<uint8_t>(c <= '9' ? c - '0' : c - 'a' + 10);
            };
            java::Bytes out;
            out.reserve(text.size() / 2);
            for (size_t i = 0; i + 1 < text.size(); i += 2)
                out.push_back(static_cast<uint8_t>(digit(text[i]) << 4 | digit(text[i + 1])));
            return out;
        }

        std::string Hex(const java::Bytes& bytes) {
            static constexpr char digits[] = "0123456789abcdef";
            std::string out;
            for (const uint8_t b : bytes) {
                out += digits[b >> 4];
                out += digits[b & 15];
            }
            return out;
        }

        class TraceReplay {
        public:
            TraceReplay() {
                MovementProtocolTestAccess::OpenJava(
                    session, [this](uint32_t id, std::span<const uint8_t> body) {
                        java::Writer raw;
                        raw.Var(id);
                        raw.bytes.insert(raw.bytes.end(), body.begin(), body.end());
                        sent.push_back(Hex(raw.bytes));
                        return true;
                    });
                rig.input.SetCaptured(true);
            }

            // Returns the number of ticks that matched, or nullopt after a difference.
            std::optional<int> Run(std::istream& in, const std::string& name) {
                std::string line;
                std::vector<std::string> expected;
                bool pending = false;
                int ticks = 0;
                size_t number = 0;
                while (std::getline(in, line)) {
                    ++number;
                    const std::string_view body =
                        std::string_view(line).substr(std::min<size_t>(2, line.size()));
                    switch (line.empty() ? ' ' : line[0]) {
                    case 'S': {
                        const auto raw = FromHex(body);
                        java::Reader reader{raw};
                        const uint32_t id = reader.Var();
                        if (!MovementProtocolTestAccess::ReceiveJava(session, id, reader)) {
                            std::fprintf(stderr, "%s:%zu: packet 0x%02x was rejected\n", name.c_str(), number,
                                         id);
                            return std::nullopt;
                        }
                        break;
                    }
                    case 'L': {
                        // Mouse look follows the packets of an earlier frame, which had no tick.
                        Frame(0.0f);
                        float dx = 0, dy = 0;
                        std::istringstream(std::string(body)) >> dx >> dy;
                        rig.player.JavaLook(rig.camera, dx * 0.15f, dy * 0.15f, 0.15f);
                        session.javaPlayer.SetRotation(rig.player.JavaYaw(), rig.player.JavaPitch());
                        break;
                    }
                    case 'K':
                        SetKeys(std::stoi(std::string(body)));
                        break;
                    case 'I':
                        if (body == "1") {
                            session.Inventory().Open();
                            rig.input.SetCaptured(false);
                        } else {
                            session.Inventory().Close();
                            rig.input.SetCaptured(true);
                        }
                        break;
                    case 'H':
                        slotKey = std::stoi(std::string(body));
                        break;
                    case 'T':
                        Frame(0.05f);
                        expected.clear();
                        pending = true;
                        break;
                    case 'C':
                        expected.emplace_back(body);
                        break;
                    case 'P':
                        if (!pending || !Compare(expected, std::string(body), name, number))
                            return std::nullopt;
                        pending = false;
                        ++ticks;
                        break;
                    default:
                        break;
                    }
                }
                return ticks;
            }

        private:
            void SetKeys(int mask) {
                static constexpr Action actions[] = {Action::Forward, Action::Back,   Action::Left,
                                                     Action::Right,   Action::Jump,   Action::Sneak,
                                                     Action::Sprint,  Action::Attack, Action::Use};
                held.reset();
                for (size_t i = 0; i < std::size(actions); ++i)
                    if (mask >> i & 1)
                        held.set(static_cast<size_t>(actions[i]));
            }

            void Frame(float seconds) {
                // The order of one frame in ClientApplication::frame.
                auto actions = held;
                if (slotKey >= 0)
                    actions.set(static_cast<size_t>(Action::Hotbar1) + static_cast<size_t>(slotKey));
                slotKey = -1;
                rig.inputManager.SetControlActions(actions, std::numeric_limits<uint64_t>::max());
                rig.inputManager.Poll();
                FrameContext frame;
                frame.live = &session;
                frame.dt = seconds;
                rig.interactionPlayer.UpdateEatingAndDrinking(frame, session);
                rig.player.Update(session, rig.inputManager, rig.camera, blocks, seconds, [this] {
                    rig.interactionPlayer.TickCreativeBreaking(session);
                });
                session.Entities().Snapshot(rig.entities);
                rig.interactionPlayer.UpdateGameInput(frame, rig.View(false));
            }

            bool Compare(const std::vector<std::string>& expected, const std::string& text,
                         const std::string& name, size_t line) {
                std::istringstream fields(text);
                std::array<uint64_t, 6> want{};
                for (auto& v : want)
                    fields >> std::hex >> v;
                int flags = 0;
                fields >> std::dec >> flags;
                const auto& s = rig.player.State();
                const std::array<double, 6> have{s.x, s.y, s.z, s.vx, s.vy, s.vz};
                bool same = true;
                static constexpr const char* labels[] = {"x", "y", "z", "vx", "vy", "vz"};
                std::ostringstream report;
                report.precision(17);
                for (size_t i = 0; i < have.size(); ++i) {
                    const double wanted = std::bit_cast<double>(want[i]);
                    // Positive and negative zero are the same motion.
                    if (std::bit_cast<uint64_t>(have[i]) != want[i] && !(have[i] == 0 && wanted == 0)) {
                        same = false;
                        report << "  " << labels[i] << ": " << have[i] << ", 1.8.9 has " << wanted << '\n';
                    }
                }
                const int got = (s.onGround ? 1 : 0) | (rig.player.Sprinting() ? 2 : 0) |
                                (rig.player.Sneaking() ? 4 : 0) | (rig.player.Flying() ? 8 : 0);
                if (got != flags) {
                    same = false;
                    report << "  flags: " << got << ", 1.8.9 has " << flags << '\n';
                }
                if (sent != expected) {
                    same = false;
                    report << "  sent:";
                    for (const auto& p : sent)
                        report << ' ' << p;
                    report << "\n  1.8.9:";
                    for (const auto& p : expected)
                        report << ' ' << p;
                    report << '\n';
                }
                sent.clear();
                if (!same)
                    std::fprintf(stderr, "%s:%zu: differs from the reference\n%s", name.c_str(), line,
                                 report.str().c_str());
                return same;
            }

            InteractionRig rig;
            java::GameSession session{java::Version::Release189};
            BlockLibrary blocks;
            std::vector<std::string> sent;
            std::bitset<kActionCount> held;
            int slotKey = -1;
        };
    }

    int JavaTrace() {
        Checker t("java_trace_test");
        const char* directory = std::getenv("PERLIN_JAVA_TRACES");
        if (!directory) {
            std::fprintf(stderr, "PERLIN_JAVA_TRACES is not set\n");
            return 2;
        }
        std::vector<std::filesystem::path> files;
        if (std::filesystem::is_directory(directory)) {
            for (const auto& entry : std::filesystem::directory_iterator(directory))
                if (entry.path().extension() == ".trace")
                    files.push_back(entry.path());
        } else
            files.emplace_back(directory);
        std::ranges::sort(files);
        int ticks = 0;
        for (const auto& file : files) {
            std::ifstream in(file, std::ios::binary);
            TraceReplay replay;
            const auto matched = replay.Run(in, file.filename().string());
            t.Check(matched.has_value(), file.filename().string().c_str());
            ticks += matched.value_or(0);
        }
        t.Check(!files.empty(), "traces were found");
        std::printf("%zu sessions, %d identical ticks in complete sessions\n", files.size(), ticks);
        return t.Finish();
    }
}
