#pragma once
namespace perlin::test::handler {
    template <class P> void Inject(perlin::GameSession& s, const P& packet) {
        s.InjectIncoming(P::kId, perlin::net::Encode(packet));
    }
}
