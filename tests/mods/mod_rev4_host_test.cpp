#include "client/systems/mods/ModInternal.hpp"
#include "client/systems/mods/GfxGeometry.hpp"
#include "client/systems/resources/RuntimeAssetValidation.hpp"
#include <gtest/gtest.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace perlin::mods {
    struct WasmInstance::Impl {};
    WasmInstance::~WasmInstance() = default;
    ModManager::ModManager() = default;
    ModManager::~ModManager() = default;
    int32_t Reply(abi::Status status, const abi::Writer& response, uint8_t* out, uint64_t capacity) {
        if (status != abi::Status::Ok)
            return static_cast<int32_t>(status);
        if (response.Size() > capacity)
            return -(abi::kNeedMoreBase + static_cast<int32_t>(response.Size()));
        if (response.Size())
            std::memcpy(out, response.Data(), response.Size());
        return static_cast<int32_t>(response.Size());
    }
    struct ModApiTestAccess {
        static void Run() {
            using namespace abi;
            ModManager mgr;
            ModManager::Plugin mod;
            mod.name = "test";
            mod.owner = &mgr;
            mgr.RegisterBatchOps();
            mgr.RegisterGfxOps();
            mgr.RegisterExtensionOps();
            int lookCalls = 0;
            mgr.Register(Op::Look, [&](CallContext&, Reader&, Writer&) {
                ++lookCalls;
                return Status::Ok;
            });
            mgr.Register(Op::ResourceLayerList, [](CallContext&, Reader&, Writer& w) {
                w.write(ResourceLayerSnapshot{});
                return Status::Ok;
            });
            mgr.Register(Op::Clock, [](CallContext&, Reader&, Writer& w) {
                w.put<int64_t>(42);
                return Status::Ok;
            });
            const auto run = [&](Op op, const Writer& req, uint32_t cap = 4096) {
                std::vector<uint8_t> out(cap);
                const int32_t rc = mgr.HostCall(mod, static_cast<uint32_t>(op), req.Data(),
                                                static_cast<uint32_t>(req.Size()), out.data(), cap);
                if (rc >= 0)
                    out.resize(static_cast<size_t>(rc));
                else
                    out.clear();
                return std::pair{rc, std::move(out)};
            };
            std::array<GfxVertex, 6> verts{};
            verts[1].x = 10;
            verts[2].y = 10;
            verts[4].x = 20;
            const std::array<uint16_t, 6> indices{0, 1, 2, 0, 1, 2};
            GfxCmd first{{0, 0, 100, 100}, 0, 0, 3, 0};
            GfxCmd second{{0, 0, 100, 100}, 0, 3, 3, 3};
            GfxHeader header{6, 6, 2, 0};
            Writer blob;
            blob.raw(&header, sizeof(header))
                .raw(verts.data(), sizeof(verts))
                .raw(indices.data(), sizeof(indices))
                .raw(&first, sizeof(first))
                .raw(&second, sizeof(second));
            gfx_detail::Geometry geo;
            EXPECT_TRUE(gfx_detail::Decode(blob.data, &geo));
            ASSERT_EQ(geo.ranges.size(), 1);
            EXPECT_EQ(geo.ranges[0].count, 6);
            EXPECT_EQ(geo.indices[3], 3);
            EXPECT_EQ(geo.indices[5], 5);
            Writer submit;
            submit.str("hud").put<int32_t>(1).bytes(blob.Data(), blob.Size());
            EXPECT_EQ(run(Op::GfxSubmit, submit).first, 0);
            auto& layer = mod.reg.gfxLayers.at("hud");
            const auto originalVersion = layer.serial;
            EXPECT_EQ(run(Op::GfxSubmit, submit).first, 0);
            EXPECT_EQ(layer.serial, originalVersion);
            EXPECT_EQ(mod.reg.gfxUnchanged, 1);
            Writer cfg;
            cfg.write(GfxLayerConfig{"hud", 101, false, true, 20, 30, 2, 3});
            EXPECT_EQ(run(Op::GfxLayerConfigure, cfg).first, 0);
            EXPECT_FALSE(layer.visible);
            EXPECT_TRUE(layer.streaming);
            EXPECT_EQ(layer.z, 101);
            EXPECT_EQ(layer.serial, originalVersion);
            Writer patch;
            patch.write(GfxLayerPatchVerticesRequest{"hud", 1, {{12, 14, 0, 0, 0xffffffff}}});
            EXPECT_EQ(run(Op::GfxLayerPatchVertices, patch).first, 0);
            EXPECT_NE(layer.serial, originalVersion);
            EXPECT_TRUE(gfx_detail::Decode(*layer.data, &geo));
            EXPECT_EQ(geo.vertices[1].x, 12);
            EXPECT_EQ(geo.vertices[1].y, 14);
            const auto patched = layer.serial;
            patch.Clear();
            patch.write(GfxLayerPatchVerticesRequest{"hud", 6, {{}}});
            EXPECT_EQ(run(Op::GfxLayerPatchVertices, patch).first, int32_t(Status::BadArguments));
            EXPECT_EQ(layer.serial, patched);
            patch.Clear();
            patch.write(GfxLayerPatchVerticesRequest{"hud", 0, {{std::numeric_limits<float>::infinity()}}});
            EXPECT_EQ(run(Op::GfxLayerPatchVertices, patch).first, int32_t(Status::BadArguments));
            EXPECT_EQ(layer.serial, patched);
            second.texture = 7;
            patch.Clear();
            patch.write(GfxLayerPatchCommandsRequest{"hud", 1, {second}});
            EXPECT_EQ(run(Op::GfxLayerPatchCommands, patch).first, 0);
            EXPECT_TRUE(gfx_detail::Decode(*layer.data, &geo));
            EXPECT_EQ(geo.ranges.size(), 2);
            const auto commandVersion = layer.serial;
            second.vertexOffset = 6;
            patch.Clear();
            patch.write(GfxLayerPatchCommandsRequest{"hud", 1, {second}});
            EXPECT_EQ(run(Op::GfxLayerPatchCommands, patch).first, int32_t(Status::BadArguments));
            EXPECT_EQ(layer.serial, commandVersion);
            EXPECT_EQ(gfx_detail::ClipEdge(10, 2, 5, 100, false), 25);
            EXPECT_EQ(gfx_detail::ClipEdge(1e30f, 1024, 0, 100, true), 100);
            EXPECT_EQ(gfx_detail::ClipEdge(-1e30f, 1024, 0, 100, false), 0);
            auto malformed = blob.data;
            malformed.pop_back();
            EXPECT_FALSE(gfx_detail::Decode(malformed));
            Writer look;
            look.put<float>(0).put<float>(0);
            Writer batch;
            batch.write(BatchApplyRequest{{{static_cast<uint32_t>(Op::Look), look.data},
                                           {static_cast<uint32_t>(Op::GfxLayerConfigure), cfg.data}}});
            EXPECT_EQ(run(Op::BatchApply, batch, 1).first, -(kNeedMoreBase + 12));
            EXPECT_EQ(lookCalls, 0);
            auto [rc, response] = run(Op::BatchApply, batch);
            EXPECT_EQ(rc, 12);
            EXPECT_EQ(lookCalls, 0);
            Reader reply(response.data(), response.size());
            auto statuses = reply.read<BatchApplyResponse>().statuses;
            EXPECT_EQ(statuses, std::vector<Status>({Status::Denied, Status::Ok}));
            mod.permissions |= static_cast<uint32_t>(Permission::Control);
            EXPECT_EQ(run(Op::BatchApply, batch, 1).first, -(kNeedMoreBase + 12));
            EXPECT_EQ(lookCalls, 0);
            EXPECT_EQ(run(Op::BatchApply, batch).first, 12);
            EXPECT_EQ(lookCalls, 1);
            batch.data.push_back(0);
            EXPECT_EQ(run(Op::BatchApply, batch).first, int32_t(Status::BadArguments));
            EXPECT_EQ(lookCalls, 1);
            batch.Clear();
            batch.write(BatchReadRequest{{{static_cast<uint32_t>(Op::Clock), {}},
                                          {static_cast<uint32_t>(Op::ResourceLayerList), {}},
                                          {static_cast<uint32_t>(Op::BatchApply), {}},
                                          {static_cast<uint32_t>(Op::Clock), {0}}}});
            auto [readRc, readResponse] = run(Op::BatchRead, batch);
            EXPECT_GT(readRc, 0);
            Reader rr(readResponse.data(), readResponse.size());
            auto results = rr.read<BatchReadResponse>().results;
            EXPECT_TRUE(rr.Ok());
            EXPECT_EQ(rr.Remaining(), 0);
            ASSERT_EQ(results.size(), 4);
            EXPECT_EQ(results[0].status, Status::Ok);
            EXPECT_EQ(results[1].status, Status::Denied);
            EXPECT_EQ(results[2].status, Status::Denied);
            EXPECT_EQ(results[3].status, Status::BadArguments);
            Reader clock(results[0].response.data(), results[0].response.size());
            EXPECT_EQ(clock.get<int64_t>(), 42);
            Writer usage;
            auto [usageRc, usageReply] = run(Op::GfxUsageGet, usage);
            EXPECT_GT(usageRc, 0);
            Reader ur(usageReply.data(), usageReply.size());
            auto stats = ur.read<GfxUsage>();
            EXPECT_EQ(stats.layers, 1);
            EXPECT_EQ(stats.acceptedSubmissions, 3);
            EXPECT_EQ(stats.unchangedSubmissions, 1);
            auto serviceOwner = std::make_unique<ModManager::Plugin>();
            serviceOwner->name = "service-owner";
            serviceOwner->owner = &mgr;
            serviceOwner->loaded = true;
            mgr.mods.push_back(std::move(serviceOwner));
            Writer service;
            service.write(PluginService{"example.render", 2, "render", "Test service"});
            uint8_t empty[1]{};
            auto& provider = *mgr.mods.front();
            EXPECT_EQ(mgr.HostCall(provider, static_cast<uint32_t>(Op::ServicePublish), service.Data(),
                                   service.Size(), empty, 0),
                      0);
            Writer query;
            query.write(ServiceListRequest{"example.render"});
            auto [serviceRc, serviceBytes] = run(Op::ServiceList, query);
            EXPECT_GT(serviceRc, 0);
            Reader sr(serviceBytes.data(), serviceBytes.size());
            auto services = sr.read<ServiceListResponse>();
            EXPECT_TRUE(sr.Ok());
            ASSERT_EQ(services.services.size(), 1);
            EXPECT_EQ(services.services[0].plugin, "service-owner");
            EXPECT_EQ(services.services[0].service.version, 2);
            service.data.push_back(0);
            EXPECT_EQ(mgr.HostCall(provider, static_cast<uint32_t>(Op::ServicePublish), service.Data(),
                                   service.Size(), empty, 0),
                      int32_t(Status::BadArguments));
            Writer enable;
            enable.write(PluginProfileEnableRequest{true});
            EXPECT_EQ(run(Op::PluginProfileEnable, enable).first, 0);
            EXPECT_EQ(run(Op::Clock, Writer{}).first, 8);
            auto [prc, prbytes] = run(Op::PluginProfileGet, Writer{});
            EXPECT_GT(prc, 0);
            Reader pr(prbytes.data(), prbytes.size());
            auto profile = pr.read<PluginProfile>();
            EXPECT_TRUE(profile.enabled);
            EXPECT_EQ(profile.hostCalls, 1);
            EXPECT_EQ(profile.responseBytes, 8);
            EXPECT_EQ(run(Op::PluginProfileReset, Writer{}).first, 0);
            EXPECT_EQ(mod.hostCalls, 0);
            EXPECT_EQ(run(Op::PluginReloadSelf, Writer{}).first, int32_t(Status::Unavailable));
            EXPECT_TRUE(runtime_assets::Path("textures/example.png"));
            EXPECT_FALSE(runtime_assets::Path("../escape"));
            EXPECT_FALSE(runtime_assets::Path("a//b"));
            EXPECT_FALSE(runtime_assets::Path("a\\b"));
            EXPECT_FALSE(runtime_assets::Path("C:/x"));
            runtime_assets::Files assets{{"textures/example.png", {1, 2, 3}}};
            EXPECT_TRUE(runtime_assets::Valid(assets));
            assets["/abs"] = {};
            EXPECT_FALSE(runtime_assets::Valid(assets));
        }
    };
}
TEST(ModHost, ServesRevision4) {
    perlin::mods::ModApiTestAccess::Run();
}
