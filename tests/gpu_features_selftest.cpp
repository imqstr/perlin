#include "client/systems/renderer/gpu/device/GpuFeatures.hpp"

#include <cstdio>

using perlin::gpu::GpuFeatures;

namespace {
    int failures = 0;
    void Check(bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
            failures++;
    }

    GpuFeatures::Profile Desktop() {
        GpuFeatures::Profile p;
        p.type = conduit::adapter_type::discrete;
        p.api = conduit::api::vulkan;
        p.vendor = 0x10DE;
        p.name = "NVIDIA GeForce RTX 4070";
        p.gpuDriven = p.multiDraw = p.firstInstance = true;
        return p;
    }
}

int main() {
    using conduit::api;
    using perlin::gpu::RendererLabel;
    conduit::device_caps caps;
    Check(RendererLabel(api::vulkan, caps) == "Vulkan (version unavailable)", "unknown version");
    caps.adapter.api_version = (1u << 22) | (3u << 12) | 296;
    Check(RendererLabel(api::vulkan, caps) == "Vulkan 1.3.296", "Vulkan patch");
    caps.adapter.api_version = (4u << 22) | (6u << 12);
    Check(RendererLabel(api::opengl, caps) == "OpenGL 4.6.0", "desktop GL");
    caps.adapter.api_version = 0xc200;
    Check(RendererLabel(api::d3d12, caps) == "Direct3D 12 (FL 12_2)", "D3D12 feature level");
    caps.adapter.api_version = 0xb100;
    Check(RendererLabel(api::d3d11, caps) == "Direct3D 11 (FL 11_1)", "D3D11 feature level");
    caps.adapter.api_version = 1008;
    Check(RendererLabel(api::metal, caps) == "Metal (Apple8)", "Metal GPU family");
#ifndef __EMSCRIPTEN__
    caps.adapter.api_version = 0x19000202;
    Check(RendererLabel(api::webgpu, caps) == "WebGPU (wgpu-native 25.0.2.2)", "WebGPU native version");
#endif
    caps.adapter.api_version = 0;
    caps.limits.max_texture2d = 8192;
    Check(RendererLabel(api::webgpu, caps) == "WebGPU (max 2D 8192)", "WebGPU device limit");
    std::array<bool, GpuFeatures::kFeatureCount> on{};
    GpuFeatures::Profile p = Desktop();
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::GpuDrivenOcclusion,
          "discrete gpu gets every feature");
    Check(on[GpuFeatures::GpuCull] && on[GpuFeatures::Occlusion] && on[GpuFeatures::EntityCull] &&
              on[GpuFeatures::GpuUi],
          "discrete gpu features on");

    p = Desktop();
    p.type = conduit::adapter_type::integrated;
    p.vendor = 0x8086;
    p.name = "Intel(R) UHD Graphics 620";
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::GpuDriven,
          "intel integrated avoids the depth pyramid by default");
    Check(on[GpuFeatures::GpuCull] && !on[GpuFeatures::Occlusion] && on[GpuFeatures::FaceCull] &&
              on[GpuFeatures::EntityCull] && on[GpuFeatures::GpuUi],
          "other culling remains available");
    p.type = conduit::adapter_type::discrete;
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::GpuDrivenOcclusion,
          "Intel discrete remains eligible for occlusion");

    p = Desktop();
    p.type = conduit::adapter_type::integrated;
    p.vendor = 0x5143;
    p.api = conduit::api::vulkan;
    p.name = "Adreno (TM) 740";
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::Basic, "tile-based mobile gpu draws directly");
    Check(!on[GpuFeatures::GpuCull] && !on[GpuFeatures::Occlusion] && !on[GpuFeatures::GpuUi],
          "tile-based mobile gpu skips gpu-driven work");

    p = Desktop();
    p.type = conduit::adapter_type::cpu;
    p.name = "llvmpipe (LLVM 20.1.2, 256 bits)";
    GpuFeatures::Choose(p, on);
    Check(GpuFeatures::Software(p), "llvmpipe is software");
    Check(on[GpuFeatures::GpuCull] && !on[GpuFeatures::Occlusion] && !on[GpuFeatures::EntityCull],
          "software renderer keeps cheap culling only");

    p = Desktop();
    p.gpuDriven = false;
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::MultiDraw,
          "no indirect count falls back to multi-draw");
    Check(!on[GpuFeatures::GpuCull] && !on[GpuFeatures::Occlusion] && on[GpuFeatures::GpuUi],
          "multi-draw features");

    p = Desktop();
    p.multiDraw = false;
    p.gpuDriven = false;
    Check(GpuFeatures::Choose(p, on) == GpuFeatures::Level::Basic, "no multi-draw is basic");
    Check(!on[GpuFeatures::GpuUi], "basic has no batched ui");

    p = Desktop();
    p.safeMode = 1;
    GpuFeatures::Choose(p, on);
    Check(!on[GpuFeatures::GpuCull] && on[GpuFeatures::GpuUi], "safe mode 1 drops gpu-driven terrain");
    p.safeMode = 2;
    GpuFeatures::Choose(p, on);
    Check(!on[GpuFeatures::GpuUi], "safe mode 2 drops batched ui");

    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
