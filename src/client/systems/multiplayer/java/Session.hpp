#pragma once

#include "client/systems/multiplayer/java/ProtocolRules.hpp"
#include "network/java/JavaConnection.hpp"
#include "network/java/JavaActorFields.hpp"
#include "network/java/JavaMovement.hpp"
#include "network/java/JavaWindows.hpp"
#include <cmath>
#include <memory>

namespace perlin::java::session {
    struct Packet {
        uint32_t id = 0;
        Writer body;
    };
    struct BlockHit {
        int x, y, z, face;
        std::array<float, 3> cursor;
    };

    struct SignText {
        int x, y, z;
        bool front;
        std::string_view text;
    };

    struct Correction {
        PositionLook pose;
        uint32_t confirmation = 0;
    };

    // 1.20.1 keeps full turns.
    inline void WrapRotation(PositionLook& pose) {
        pose.yaw = std::fmod(pose.yaw, 360.0f);
        pose.pitch = std::fmod(pose.pitch, 360.0f);
    }

    // Owns the connection and version-specific protocol state. GameSession owns
    // the shared world, inventory view, entities and UI-facing session lifetime.
    class Session {
    public:
        using Emit = std::function<bool(const Packet&)>;
        virtual ~Session() = default;
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;

        virtual Version Protocol() const = 0;
        const ProtocolRules& Rules() const {
            return rules;
        }
        virtual uint32_t IncomingHandler(uint32_t id) const = 0;
        virtual std::optional<Packet> EncodeShared(uint32_t id, const Writer& body) const = 0;
        virtual Packet EncodeInteract(uint32_t target, bool offhand,
                                      const std::optional<std::array<float, 3>>& point,
                                      bool sneaking = false) const = 0;
        virtual Packet EncodeSwing(bool offhand) const = 0;
        virtual std::optional<Packet> EncodeSign(const SignText& sign) const = 0;
        virtual std::optional<Packet> EncodeBook(const BookState& book, int slot, bool sign,
                                                 std::string_view author) const = 0;
        virtual Packet EncodeCompletion(uint32_t request, std::string_view text,
                                        const std::optional<std::array<int, 3>>& block) const = 0;
        virtual void ResetMovement() = 0;
        virtual float ReportedYaw() const = 0;
        // History is committed only after the packet was accepted by the transport.
        virtual bool EmitMovement(const PositionLook& pose, bool ground, const Emit& emit, bool& emitted) = 0;
        virtual bool ReadCorrection(Reader& in, const PositionLook& previous, Correction& out) const = 0;
        virtual bool EmitCorrection(const Correction& correction, const Emit& emit) const = 0;
        virtual bool ReadMetadata(Reader& in, const MetadataTarget& target,
                                  std::vector<ActorField>& out) const = 0;

        bool Open(const std::string& host, uint16_t port, const std::string& username,
                  const Connection::Authorize& authorize, const std::string& profile = {});
        void OpenReplay(const std::string& username, const std::string& uuid, Connection::Sink sink = {});
        Connection* Transport() const;
        bool SendShared(uint32_t id, const Writer& body);
        bool SendNative(const Packet& packet);
        bool SendMovement(const PositionLook& pose, bool ground, bool& emitted);
        bool SendCorrection(const Correction& correction);

    protected:
        explicit Session(const ProtocolRules& rules) : rules(rules) {}

    private:
        const ProtocolRules& rules;
        std::unique_ptr<Connection> connection;
    };

    std::optional<Writer> BookPayloadBody(const BookState& book, bool sign, std::string_view author);
    void WriteCompletionTarget(Writer& out, const std::optional<std::array<int, 3>>& block);

    std::unique_ptr<Session> Create(Version version);
}
