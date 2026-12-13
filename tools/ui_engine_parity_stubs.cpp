// The parity harness supplies its own services, so the client-specific bindings and
// asset factory are never called. These definitions let the harness link the host
// runtime without the whole client.
#include "client/ui/engine_host/EngineHost.hpp"

namespace perlin::ui::engine_host {
    void bindPerlinItemIcons(EngineItemIcons&, ::perlin::ui::UiAssets&, EngineAssets&) {}
    void bindPerlinPreviews(EnginePreviewService&, ::perlin::ui::UiAssets&, EngineAssets&) {}
} // namespace perlin::ui::engine_host
