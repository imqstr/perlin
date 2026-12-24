#include "client/systems/renderer/gpu/device/MetalPresentation.hpp"

int main() {
    using perlin::gpu::MetalPresentation;
    struct Legacy {
    } legacy;
    MetalPresentation::Configure(legacy);
    if (MetalPresentation::TakeDisplayed() != -1)
        return 1;

    struct Swapchain {
        bool async_acquire = false;
        void (*on_presented)(bool) noexcept = nullptr;
    } sc;
    MetalPresentation::Configure(sc);
    if (!sc.async_acquire || !sc.on_presented)
        return 2;
    sc.on_presented(false);
    if (MetalPresentation::TakeDisplayed() != 0)
        return 3;
    sc.on_presented(true);
    sc.on_presented(false);
    sc.on_presented(true);
    if (MetalPresentation::TakeDisplayed() != 2 || MetalPresentation::TakeDisplayed() != -1)
        return 4;
    return 0;
}
