#include "client/features/mods/ModHost.hpp"
#include "client/systems/mods/GfxGeometry.hpp"
#include "client/systems/mods/ModManager.hpp"
#include "client/systems/gfx/RenderContext.hpp"

#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace perlin {
    void ModHost::SyncModGfxTextures() {
        std::unordered_set<std::string> seen;
        for (const mods::GfxTexture& texture : deps.manager.GfxTextures()) {
            if (!texture.rgba || texture.rgba->size() != static_cast<size_t>(texture.width) *
                                                             static_cast<size_t>(texture.height) * 4)
                continue;
            const std::string key = texture.plugin + "/" + std::to_string(texture.id);
            seen.insert(key);
            ModGfxTexture& slot = modGfxTextures[key];
            if (slot.gpu == 0 || slot.version != texture.version) {
                const bool partial = slot.gpu != 0 && slot.version == texture.rectFrom &&
                                     slot.width == texture.width && slot.height == texture.height &&
                                     slot.linear == texture.linear && texture.rx1 > texture.rx0 &&
                                     texture.ry1 > texture.ry0;
                bool updated =
                    partial && deps.renderer->UiUpdateTexture(
                                   slot.gpu, texture.rx0, texture.ry0, texture.rx1 - texture.rx0,
                                   texture.ry1 - texture.ry0,
                                   texture.rgba->data() +
                                       (static_cast<size_t>(texture.ry0) * texture.width + texture.rx0) * 4,
                                   texture.width * 4);
                if (!updated && slot.gpu && slot.width == texture.width && slot.height == texture.height &&
                    slot.linear == texture.linear)
                    updated = deps.renderer->UiUpdateTexture(slot.gpu, 0, 0, texture.width, texture.height,
                                                             texture.rgba->data(), texture.width * 4);
                if (!updated) {
                    if (slot.gpu)
                        deps.renderer->UiDestroyTexture(slot.gpu);
                    slot.gpu = deps.renderer->UiCreateTexture(texture.width, texture.height,
                                                              texture.rgba->data(), texture.linear);
                    slot.width = texture.width;
                    slot.height = texture.height;
                    slot.linear = texture.linear;
                }
                slot.version = texture.version;
            }
        }
        for (auto it = modGfxTextures.begin(); it != modGfxTextures.end();) {
            if (seen.contains(it->first)) {
                ++it;
                continue;
            }
            if (it->second.gpu)
                deps.renderer->UiDestroyTexture(it->second.gpu);
            it = modGfxTextures.erase(it);
        }
    }

    void ModHost::RefreshModGfxLayers() {
        // Both bands draw from the same snapshot, including layers that changed bands.
        modGfxLayerSnapshot = deps.manager.GfxLayers();
        std::unordered_set<std::string> live;
        for (const auto& layer : modGfxLayerSnapshot)
            live.insert(layer.plugin + "/" + layer.name);
        for (auto it = modGfxCache.begin(); it != modGfxCache.end();) {
            if (!live.contains(it->first)) {
                if (it->second.mesh)
                    deps.renderer->UiDestroyMesh(it->second.mesh);
                it = modGfxCache.erase(it);
            } else
                ++it;
        }
    }

    void ModHost::DrawModGfx(int fbW, int fbH, bool hudBand) {
        if (!deps.renderer)
            return;
        if (hudBand) {
            SyncModGfxTextures();
            RefreshModGfxLayers();
        }
        if (fbW <= 0 || fbH <= 0 || deps.replayHidesHud())
            return;
        for (const auto& layer : modGfxLayerSnapshot) {
            if ((layer.z < abi::kGfxScreenZ) != hudBand || !layer.visible || !layer.data)
                continue;
            auto& cached = modGfxCache[layer.plugin + "/" + layer.name];
            if (cached.serial != layer.serial || cached.streaming != layer.streaming) {
                mods::gfx_detail::Geometry next;
                if (!mods::gfx_detail::Decode(*layer.data, &next))
                    continue;
                if (cached.mesh) {
                    const bool reuse =
                        !layer.streaming && !next.vertices.empty() && !next.indices.empty() &&
                        deps.renderer->UiUpdateMesh(
                            cached.mesh, next.vertices.data(), static_cast<uint32_t>(next.vertices.size()),
                            next.indices.data(), static_cast<uint32_t>(next.indices.size()));
                    if (reuse) {
                        std::vector<UiVertex>().swap(next.vertices);
                        std::vector<uint32_t>().swap(next.indices);
                    } else {
                        deps.renderer->UiDestroyMesh(cached.mesh);
                        cached.mesh = 0;
                    }
                }
                cached.geometry = std::move(next);
                cached.serial = layer.serial;
                cached.streaming = layer.streaming;
            }
            auto& geometry = cached.geometry;
            if (geometry.ranges.empty())
                continue;
            uint32_t mesh = cached.mesh;
            if (!mesh) {
                if (geometry.vertices.empty() || geometry.indices.empty())
                    continue;
                const auto vertexCount = static_cast<uint32_t>(geometry.vertices.size()),
                           indexCount = static_cast<uint32_t>(geometry.indices.size());
                if (layer.streaming)
                    mesh = deps.renderer->UiCreateFrameMesh(geometry.vertices.data(), vertexCount,
                                                            geometry.indices.data(), indexCount);
                else {
                    mesh = deps.renderer->UiCreateMesh(geometry.vertices.data(), vertexCount,
                                                       geometry.indices.data(), indexCount);
                    if (mesh) {
                        cached.mesh = mesh;
                        // The static GPU mesh owns its own backing; keep only draw ranges.
                        std::vector<UiVertex>().swap(geometry.vertices);
                        std::vector<uint32_t>().swap(geometry.indices);
                    }
                }
            }
            if (!mesh)
                continue;
            for (const auto& range : geometry.ranges) {
                const int x0 =
                    mods::gfx_detail::ClipEdge(range.clip[0], layer.scaleX, layer.translateX, fbW, false);
                const int y0 =
                    mods::gfx_detail::ClipEdge(range.clip[1], layer.scaleY, layer.translateY, fbH, false);
                const int x1 =
                    mods::gfx_detail::ClipEdge(range.clip[2], layer.scaleX, layer.translateX, fbW, true);
                const int y1 =
                    mods::gfx_detail::ClipEdge(range.clip[3], layer.scaleY, layer.translateY, fbH, true);
                if (x1 <= x0 || y1 <= y0)
                    continue;
                UiDraw draw;
                draw.mesh = mesh;
                draw.firstIndex = range.first;
                draw.indexCount = range.count;
                if (range.texture) {
                    const auto it = modGfxTextures.find(layer.plugin + "/" + std::to_string(range.texture));
                    if (it != modGfxTextures.end())
                        draw.texture = it->second.gpu;
                }
                draw.model[0] = layer.scaleX;
                draw.model[5] = layer.scaleY;
                draw.model[12] = layer.translateX;
                draw.model[13] = layer.translateY;
                draw.premultiplied = false;
                draw.blend = 1;
                draw.scissor = true;
                draw.scissorRect[0] = x0;
                draw.scissorRect[1] = y0;
                draw.scissorRect[2] = x1 - x0;
                draw.scissorRect[3] = y1 - y0;
                deps.renderer->UiSubmit(hudBand ? UiLayer::Gui : UiLayer::Top, draw);
            }
        }
    }
}
