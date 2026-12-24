#include "client/systems/renderer/gpu/mods/ModGpuHub.hpp"

#include <cstdio>
#include <vector>

int main() {
    using namespace perlin::gpu;
    namespace S = perlin::gpu::stream;
    int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                             \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)
    auto& hub = ModGpuHub::Instance();
    hub.RendererUp({});
    const std::string plugin = "test";
    S::Writer writer;
    writer.add(S::Cmd::Draw, S::Draw{3, 1, 0, 0});
    const auto view = writer.finish();
    const std::vector<uint8_t> commands(view.begin(), view.end());
    CHECK(hub.Submit(plugin, "b", ModStage::Overlay, 2, false, commands) == HubStatus::Ok);
    CHECK(hub.Submit(plugin, "a", ModStage::Overlay, 1, false, commands) == HubStatus::Ok);
    auto initial = hub.SnapshotLayers(ModStage::Overlay);
    CHECK(initial->size() == 2);
    if (initial->size() == 2)
        CHECK((*initial)[0].name == "a" && (*initial)[1].name == "b");
    CHECK(initial == hub.SnapshotLayers(ModStage::Overlay));
    CHECK(hub.Submit(plugin, "a", ModStage::Overlay, 1, false, commands) == HubStatus::Ok);
    CHECK(initial == hub.SnapshotLayers(ModStage::Overlay));
    CHECK(hub.Submit(plugin, "a", ModStage::Pre, 1, true, commands) == HubStatus::Ok);
    auto once = hub.SnapshotLayers(ModStage::Pre);
    CHECK(once->size() == 1);
    CHECK(hub.SnapshotLayers(ModStage::Pre)->empty());
    auto overlay = hub.SnapshotLayers(ModStage::Overlay);
    CHECK(overlay->size() == 1 && initial->size() == 2);
    CHECK(hub.ClearLayer(plugin, "b") == HubStatus::Ok);
    CHECK(hub.SnapshotLayers(ModStage::Overlay)->empty());
    CHECK(overlay->size() == 1);

    S::Writer depth;
    depth.add(S::Cmd::BindTexture, S::BindTexture{0, kModWorldDepth, 0, 0});
    const auto bytes = depth.finish();
    const std::vector<uint8_t> sample(bytes.begin(), bytes.end());
    CHECK(!hub.NeedsWorldDepth());
    CHECK(hub.Submit(plugin, "depth", ModStage::Overlay, 0, false, sample) == HubStatus::Ok);
    CHECK(!hub.NeedsWorldDepth());
    CHECK(hub.Submit(plugin, "depth", ModStage::UnderHud, 0, true, sample) == HubStatus::Ok);
    CHECK(hub.NeedsWorldDepth());
    CHECK(hub.SnapshotLayers(ModStage::UnderHud)->size() == 1);
    CHECK(!hub.NeedsWorldDepth());

    ModBufferDesc desc;
    desc.size = 128;
    desc.usage = 1;
    uint32_t id = 0;
    CHECK(hub.CreateBuffer(plugin, desc, id) == HubStatus::Ok);
    std::vector<ModOp> ops;
    hub.Drain(ops);
    ops.clear();
    CHECK(hub.WriteBuffer(plugin, id, 4, {1, 2, 3, 4}) == HubStatus::Ok);
    CHECK(hub.WriteBuffer(plugin, id, 0, {5, 6, 7, 8, 9, 10, 11, 12}) == HubStatus::Ok);
    CHECK(hub.WriteBuffer(plugin, id, 6, {13, 14, 15, 16}) == HubStatus::Ok);
    CHECK(hub.ReadBuffer(plugin, id, 0, 8, 1) == HubStatus::Ok);
    CHECK(hub.WriteBuffer(plugin, id, 6, {17, 18, 19, 20}) == HubStatus::Ok);
    hub.Drain(ops);
    CHECK(ops.size() == 4);
    if (ops.size() == 4) {
        CHECK(ops[0].offset == 0 && ops[0].bytes->size() == 8 && (*ops[0].bytes)[0] == 5);
        CHECK(ops[1].offset == 6 && (*ops[1].bytes)[0] == 13);
        CHECK(ops[2].kind == ModOp::Kind::BufferRead);
        CHECK(ops[3].offset == 6 && (*ops[3].bytes)[0] == 17);
    }
    ops.clear();
    CHECK(hub.WriteBatch(plugin, {{id, 0, {1, 2}}, {id, 127, {3, 4}}}) == HubStatus::BadArguments);
    CHECK(hub.Usage(plugin).pendingOps == 0);
    CHECK(hub.WriteBatch("other", {{id, 0, {1, 2}}}) == HubStatus::NotFound);
    CHECK(hub.WriteBatch(plugin, {{id, 0, {1, 2}}, {id, 4, {3, 4}}}) == HubStatus::Ok);
    CHECK(hub.Usage(plugin).pendingOps == 2 && hub.Usage(plugin).pendingUploadBytes == 4);
    CHECK(hub.Usage("other").buffers == 0);
    hub.Drain(ops);
    CHECK(ops.size() == 2);
    ops.clear();
    CHECK(hub.ProfileEnable(plugin, true) == HubStatus::Ok);
    auto profile = hub.Profile(plugin);
    CHECK(profile.epoch != 0 && hub.Profiling());
    profile.drawCommands = 3;
    profile.recordedLayers = 1;
    hub.RecordProfile(plugin, profile);
    CHECK(hub.Profile(plugin).drawCommands == 3 && hub.Profile("other").drawCommands == 0);
    CHECK(hub.ProfileEnable(plugin, false) == HubStatus::Ok);
    CHECK(!hub.Profiling());
    hub.RecordProfile(plugin, profile);
    CHECK(hub.Profile(plugin).drawCommands == 0);
    ModTextureDesc texture;
    texture.width = texture.height = 4;
    texture.usage = 1;
    uint32_t tex = 0;
    CHECK(hub.CreateTexture(plugin, texture, tex) == HubStatus::Ok);
    hub.Drain(ops);
    ops.clear();
    ModTextureWrite write;
    write.width = write.height = 2;
    write.data.assign(16, 1);
    CHECK(hub.WriteTexture(plugin, tex, write) == HubStatus::Ok);
    write.data.assign(16, 2);
    CHECK(hub.WriteTexture(plugin, tex, write) == HubStatus::Ok);
    write.x = 2;
    CHECK(hub.WriteTexture(plugin, tex, write) == HubStatus::Ok);
    hub.Drain(ops);
    CHECK(ops.size() == 2);
    if (ops.size() == 2)
        CHECK(ops[0].textureWrite.data[0] == 2 && ops[1].textureWrite.x == 2);
    CHECK(hub.Submit(plugin, "c", ModStage::Overlay, 0, false, commands) == HubStatus::Ok);
    hub.DropPlugin(plugin);
    CHECK(hub.SnapshotLayers(ModStage::Overlay)->empty());
    hub.RendererDown();
    if (failures == 0)
        std::puts(
            "GPU hub: immutable layer snapshots, one-shot consumption, stage invalidation and upload coalescing passed");
    return failures ? 1 : 0;
}
