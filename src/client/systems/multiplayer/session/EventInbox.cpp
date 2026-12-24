#include "client/systems/multiplayer/session/EventInbox.hpp"

#include <utility>

namespace perlin::session {
    void EventInbox::PushChat(const std::string& line) {
        PushRichChat({line, {}});
    }

    void EventInbox::PushSound(SoundRequest request) {
        // A stalled frame may skip new sounds, but losing a stop would leave a looping one playing.
        const bool control =
            request.kind == SoundRequest::Kind::Control || request.kind == SoundRequest::Kind::Stop;
        const size_t limit = control ? 4096 : 256;
        if (sounds.size() < limit)
            sounds.push_back(std::move(request));
    }

    std::vector<SoundRequest> EventInbox::TakeSounds() {
        return std::exchange(sounds, {});
    }

    void EventInbox::PushParticle(ParticleEvent event) {
        if (particles.size() < 512)
            particles.push_back(std::move(event));
    }

    std::vector<ParticleEvent> EventInbox::TakeParticles() {
        return std::exchange(particles, {});
    }

    void EventInbox::PushRichChat(java::RichChat line) {
        if (chat.size() < 256)
            chat.push_back(std::move(line));
    }

    std::vector<java::RichChat> EventInbox::TakeChat() {
        return std::exchange(chat, {});
    }
}
