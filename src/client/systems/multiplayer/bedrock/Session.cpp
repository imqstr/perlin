#include "client/systems/multiplayer/bedrock/Session.hpp"
#include "protocol/Packets.hpp"

namespace perlin::bedrock {
    Session::Session(GameSession& owner) : game(owner) {}

    Session::SendResult Session::SendLocked(uint32_t packetId, const std::vector<uint8_t>& body,
                                            bool reliable) {
        if (!net || !net->IsConnected())
            return SendResult::Failed;
        if (net->CarriesPackets())
            return net->SendPacket({packetId, body}) ? SendResult::Sent : SendResult::Failed;
        // Send immediately on the caller; no additional queue or batching timer.
        std::vector<uint8_t> content;
        content.reserve(body.size() + 8);
        BatchCodec::AppendPacket(content, packetId, body);
        std::vector<uint8_t> batch = batchCodec.Seal(content);
        if (cipher && cipher->Active()) {
            if (!cipher->EncryptInPlace(batch))
                return SendResult::CipherError;
        }
        const bool sent = reliable ? net->SendReliable(batch) : net->SendUnreliable(batch);
        return sent ? SendResult::Sent : SendResult::Failed;
    }

    bool Session::StartReceive() {
        batchPipelineAttempted = true;
        if (!net || net->CarriesPackets() || !batchCodec.Compressing() || cipher ||
            !net->SupportsReceiveWait())
            return false;
        return batchPipeline.Start(*net, [codec = batchCodec](ReceivedBatch&& incoming) {
            constexpr uint32_t barriers[] = {proto::NetworkSettingsPacket::kId,
                                             proto::ServerToClientHandshakePacket::kId,
                                             proto::TransferPacket::kId, proto::DisconnectPacket::kId};
            return PrepareBatch(std::move(incoming), codec, nullptr, barriers);
        });
    }

    void Session::StopReceive() {
        batchPipeline.Stop();
    }

    bool Session::Receive(PreparedBatch& out) {
        if (batchPipeline.Active()) {
            if (batchPipeline.PopOrDecode(*net, out))
                return true;
            if (!batchPipeline.Drained())
                return false;
            // After a codec barrier, only the owner can read subsequent packets.
        }
        ReceivedBatch received;
        if (!net || !net->TryReceiveTimed(received))
            return false;
        out = PrepareBatch(std::move(received), batchCodec, cipher.get());
        out.ready = NetworkClock::now();
        return true;
    }

    void Session::ConfigureCompression(uint16_t threshold, uint16_t algorithm) {
        std::lock_guard lock(txMutex);
        batchCodec.EnableCompression(threshold, algorithm);
    }

    void Session::Disconnect() {
        StopReceive();
        std::lock_guard lock(txMutex);
        if (net)
            net->Disconnect();
        batchCodec = {};
    }
}
