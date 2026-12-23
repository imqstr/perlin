#include "client/systems/multiplayer/GameSession.hpp"

#include <utility>

namespace perlin {
    std::vector<GameSession::ScriptMessage> GameSession::TakeScriptMessages() {
        return scriptMessages.Take();
    }

    void GameSession::PushChat(const std::string& line) {
        PushRichChat({line, {}});
    }

    void GameSession::PushSound(SoundRequest request) {
        // A stalled frame may skip new sounds, but losing a stop would leave a looping one playing.
        const bool control =
            request.kind == SoundRequest::Kind::Control || request.kind == SoundRequest::Kind::Stop;
        const size_t limit = control ? 4096 : 256;
        if (inbox.sounds.size() < limit)
            inbox.sounds.push_back(std::move(request));
    }

    std::vector<GameSession::SoundRequest> GameSession::TakeSounds() {
        return std::exchange(inbox.sounds, {});
    }

    void GameSession::PushParticle(ParticleEvent event) {
        if (inbox.particles.size() < 512)
            inbox.particles.push_back(std::move(event));
    }

    std::vector<GameSession::ParticleEvent> GameSession::TakeParticles() {
        return std::exchange(inbox.particles, {});
    }

    void GameSession::PushRichChat(java::RichChat line) {
        if (inbox.chat.size() < 256)
            inbox.chat.push_back(std::move(line));
    }

    std::vector<java::RichChat> GameSession::TakeChat() {
        return std::exchange(inbox.chat, {});
    }
}
