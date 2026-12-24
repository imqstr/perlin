#include "client/systems/gfx/Frustum.hpp"
#include "client/systems/renderer/gpu/context/RenderContextRhi.hpp"
#include "client/systems/renderer/gpu/pack/JavaPack.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace perlin;

static bool PackNormalWinding() {
    const UiVertex triangle[] = {
        {0, 0, 0, 0xFFFFFFFFu, 0, 0}, {1, 0, 0, 0xFFFFFFFFu, 1, 0}, {0, 1, 0, 0xFFFFFFFFu, 0, 1}};
    const uint32_t indices[] = {0, 1, 2};
    const glm::mat4 identity(1.0f);
    const auto normalZ = [&](const float* faceToward) {
        std::vector<uint8_t> packed;
        gpu::JavaPack::BuildVertices(triangle, 3, indices, 3, glm::value_ptr(identity), 0, 15, packed,
                                     nullptr, faceToward);
        uint16_t z = 0;
        if (packed.size() >= gpu::kPackVertexBytes)
            std::memcpy(&z, packed.data() + gpu::kNormal + 2 * sizeof(z), sizeof(z));
        return z;
    };
    constexpr uint16_t positiveOne = 0x3c00, negativeOne = 0xbc00;
    const char* setting = std::getenv("PERLIN_PACK_NORMALS");
    const bool usesOriginalWinding =
        setting && (std::strcmp(setting, "centre") == 0 || std::strcmp(setting, "winding") == 0);
    const float inFront[] = {0, 0, 1};
    return normalZ(nullptr) == (usesOriginalWinding ? positiveOne : negativeOne) &&
           normalZ(inFront) == positiveOne;
}

namespace {
    constexpr int worldDrawCount = 200;
    constexpr int guiDrawCount = 100;

    void SubmitWorld(RenderContext_rhi& context, uint32_t mesh, uint32_t texture) {
        constexpr int entityCount = 150;
        for (int i = 0; i < worldDrawCount; i++) {
            UiDraw draw;
            draw.material = i < entityCount ? DrawMaterial::Entity : DrawMaterial::Particle;
            draw.mesh = mesh;
            draw.texture = texture;
            draw.depth = true;
            const glm::mat4 model =
                glm::translate(glm::mat4(1.0f), glm::vec3((i % 20) - 10.0f, 0.0f, i < 100 ? 5.0f : -60.0f));
            std::memcpy(draw.model, glm::value_ptr(model), sizeof(draw.model));
            context.UiSubmit(UiLayer::World, draw);
        }
    }

    void SubmitGui(RenderContext_rhi& context, uint32_t mesh, uint32_t texture) {
        for (int i = 0; i < guiDrawCount; i++) {
            UiDraw draw;
            draw.mesh = mesh;
            draw.texture = texture;
            const glm::mat4 model = glm::scale(
                glm::translate(glm::mat4(1.0f), glm::vec3(i * 3.0f, 10.0f, 0.0f)), glm::vec3(8.0f));
            std::memcpy(draw.model, glm::value_ptr(model), sizeof(draw.model));
            context.UiSubmit(UiLayer::Gui, draw);
        }
    }
}

int main(int argc, char** argv) {
    if (!PackNormalWinding()) {
        std::puts("FAIL shader pack normals follow the selected winding and explicit facing target");
        return 1;
    }
    if (argc < 2)
        return 2;
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<uint8_t> pack{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    gpu::GpuSettings settings;
    settings.api = conduit::api_from_id("null");
    settings.width = 320;
    settings.height = 240;
    settings.offscreen = true;
    settings.validation = true;
    RenderContext_rhi context;
    std::string error;
    if (!context.InitializeOffscreen(settings, pack, &error)) {
        std::printf("no device: %s\n", error.c_str());
        return 77;
    }
    const UiVertex quad[4] = {{0, 0, 0, 0xFFFFFFFFu, 0, 0},
                              {1, 0, 0, 0xFFFFFFFFu, 1, 0},
                              {1, 1, 0, 0xFFFFFFFFu, 1, 1},
                              {0, 1, 0, 0xFFFFFFFFu, 0, 1}};
    const uint32_t indices[6] = {0, 1, 2, 0, 2, 3};
    const uint32_t mesh = context.UiCreateMesh(quad, 4, indices, 6);
    std::vector<uint8_t> pixels(16 * 16 * 4, 255);
    const uint32_t texture = context.UiCreateTexture(16, 16, pixels.data(), false);

    FrameParams params{};
    const glm::mat4 view = glm::lookAt(glm::vec3(0, 2, -10), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    const glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(70.0f), 4.0f / 3.0f, 0.05f, 300.0f);
    const glm::mat4 viewProjection = projection * view;
    std::memcpy(params.viewProjection, glm::value_ptr(viewProjection), sizeof(params.viewProjection));
    std::memcpy(params.skyViewProjection, glm::value_ptr(viewProjection), sizeof(params.skyViewProjection));
    std::memcpy(params.view, glm::value_ptr(view), sizeof(params.view));
    std::memcpy(params.projection, glm::value_ptr(projection), sizeof(params.projection));
    params.renderScale = 1.0f;
    std::memset(params.lightmap, 255, sizeof(params.lightmap));
    uint64_t lastDraws = 0, lastIndirect = 0;
    for (int frame = 0; frame < 3; frame++) {
        context.BeginFrame(params);
        SubmitWorld(context, mesh, texture);
        SubmitGui(context, mesh, texture);
        const auto before = context.Gpu().Dev().stats();
        context.EndFrame();
        const auto after = context.Gpu().Dev().stats();
        lastDraws = after.draws - before.draws;
        lastIndirect = after.indirect_draws - before.indirect_draws;
    }
    std::printf("draws %llu, indirect %llu\n", static_cast<unsigned long long>(lastDraws),
                static_cast<unsigned long long>(lastIndirect));
    const bool batching = std::getenv("PERLIN_NO_GPU_UI") == nullptr;
    const bool ok = batching ? lastIndirect >= 3 : lastDraws >= worldDrawCount + guiDrawCount;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL",
                batching ? "ui draws batch into multi draws" : "fallback draws one by one");
    return ok ? 0 : 1;
}
