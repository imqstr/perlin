#pragma once
#include "client/systems/renderer/gpu/pack/PackVertex.hpp"

namespace perlin::gpu::sky {

    struct StarField {
        PackMesh mesh;
        uint32_t starVertices = 0;
    };

    PackMesh EndBox();
    StarField Stars();
    // An existing dome only gets the new colour.
    void Dome(PackMesh& mesh, const float skyColor[3]);
    PackMesh SunriseFan(const float sunrise[4], float sunAngle);
    PackMesh MoonQuad(float moonPhase);
    PackMesh DarkDisc();
}
