#include "client/ui/PanoramaBackdrop.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/TexturePack.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <array>
#include <iterator>

namespace perlin::ui {
    bool PanoramaBackdrop::Draw(int fbW, int fbH, bool wantBlurred) {
        const auto now = Clock::now();
        const uint64_t stamp = (texturePack.Generation() << 32) ^ serverPacks.Generation();
        if (stamp != packStamp) {
            // Keep the current sharp and blurred faces on screen until the new pack's faces are
            // ready: destroying them first made the next frame wait for a decode and blur.
            packStamp = stamp;
            facesStale = true;
            blurKey = -1;
            retryAt = {};
            blurRetryAt = {};
        }
        PollFaces(now);
        const bool wantBlur = wantBlurred && options.menuBlur > 0;
        if (!ready && !(wantBlur && blurTextures[0]))
            return false;
        const uint32_t* faceTextures = textures;

        if (options.menuBlur > 0 && PollBlurred(fbH, wantBlur) && wantBlur)
            faceTextures = blurTextures;
        else if (!ready)
            return false;
        const double seconds = std::chrono::duration<double>(now - clock).count();
        ui::PanoramaFace faces[6];
        ui::BuildPanorama(ui::PanoramaViewAt(seconds), fbW, fbH, faces);
        std::vector<UiVertex> vertices;
        for (int i = 0; i < 6; i++) {
            const ui::PanoramaFace& f = faces[i];
            if (f.indices.empty())
                continue;
            vertices.clear();
            vertices.reserve(f.vertices.size());
            for (const ui::PanoramaVertex& v : f.vertices)
                vertices.push_back({v.x, v.y, 0.0f, 0xFFFFFFFFu, v.u, v.v});
            const uint32_t mesh =
                renderer->UiCreateFrameMesh(vertices.data(), static_cast<uint32_t>(vertices.size()),
                                            f.indices.data(), static_cast<uint32_t>(f.indices.size()));
            if (!mesh)
                continue;
            UiDraw draw;
            draw.mesh = mesh;
            draw.texture = faceTextures[i];
            draw.premultiplied = true;
            renderer->UiSubmit(UiLayer::Gui, draw);
            renderer->UiDestroyMesh(mesh);
        }
        return true;
    }

    void PanoramaBackdrop::PollFaces(TimePoint now) {
        // With nothing on screen yet (first use), wait for the decode as before so the backdrop
        // never shows a frame without its panorama; afterwards the old faces cover the wait.
        const auto launch = [&] {
            retryAt = now + std::chrono::milliseconds(150);
            faceJobStamp = packStamp;
            facesStale = false;
            faceJob = std::async(std::launch::async, [root = assets.VanillaRoot()] {
                std::array<Texture, 6> faces;
                for (int i = 0; i < 6; i++)
                    if (!UiAssets::DecodeDetached(root, "textures/ui/panorama_" + std::to_string(i),
                                                  faces[static_cast<size_t>(i)]))
                        faces[static_cast<size_t>(i)] = {};
                return faces;
            });
        };
        if (!faceJob.valid() && (facesStale || !ready) && now >= retryAt)
            launch();
        if (!faceJob.valid())
            return;
        if (ready && faceJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        std::array<Texture, 6> faces = faceJob.get();
        const bool current = faceJobStamp == packStamp;
        if (std::ranges::all_of(faces, [](const Texture& t) {
                return t.width > 0;
            })) {
            for (int i = 0; i < 6; i++) {
                if (textures[i])
                    renderer->UiDestroyTexture(textures[i]);
                const Texture& t = faces[static_cast<size_t>(i)];
                textures[i] = renderer->UiCreateTexture(t.width, t.height, t.pixels.data(), true);
            }
            ready = std::ranges::all_of(textures, [](uint32_t id) {
                return id != 0;
            });
            if (ready && !clock.time_since_epoch().count())
                clock = now;
        } else if (current) {
            // The current packs have no complete panorama: stop showing the previous one.
            for (uint32_t& id : textures) {
                if (id)
                    renderer->UiDestroyTexture(id);
                id = 0;
            }
            ready = false;
        }
    }

    bool PanoramaBackdrop::PollBlurred(int fbH, bool wait) {
        const auto now = Clock::now();
        const auto take = [&] {
            std::vector<ui::PanoramaImage> faces = blurJob.get();
            if (faces.size() != 6) {
                blurRetryAt = now + std::chrono::milliseconds(150);
                if (blurJobStamp == packStamp) // the current packs have no panorama to blur
                    for (uint32_t& id : blurTextures) {
                        if (id)
                            renderer->UiDestroyTexture(id);
                        id = 0;
                    }
                return;
            }
            for (int i = 0; i < 6; i++) {
                if (blurTextures[i])
                    renderer->UiDestroyTexture(blurTextures[i]);
                const ui::PanoramaImage& img = faces[static_cast<size_t>(i)];
                blurTextures[i] = renderer->UiCreateTexture(img.width, img.height, img.rgba.data(), true);
            }

            blurKey = blurJobStamp == packStamp ? blurJobKey : -1;
            Log("ui", "blurred panorama ready: {}px faces, radius {}", faces[0].width, blurJobKey);
        };
        const bool needNow = wait && !blurTextures[0];
        if (blurJob.valid() &&
            (needNow || blurJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready))
            take();

        const int radius = ui::PanoramaBlurRadius(options.menuBlur, 512, fbH);
        if (!blurJob.valid() && radius != blurKey && now >= blurRetryAt) {
            blurJobKey = radius;
            blurJobStamp = packStamp;

            blurJob = std::async(std::launch::async, [radius, root = assets.VanillaRoot()]() {
                // Decoding runs here too, so the main thread never decodes the six faces.
                ui::PanoramaImage src[6];
                int size = 512;
                for (int i = 0; i < 6; i++) {
                    Texture t;
                    if (!UiAssets::DecodeDetached(root, "textures/ui/panorama_" + std::to_string(i), t) ||
                        t.width <= 0)
                        return std::vector<ui::PanoramaImage>{};
                    size = std::min(size, std::max(t.width, t.height));
                    src[i].width = t.width;
                    src[i].height = t.height;
                    src[i].rgba = std::move(t.pixels);
                }
                ui::PanoramaImage out[6];
                if (!ui::BlurPanorama(src, size, std::max(1, radius * size / 512), out))
                    return std::vector<ui::PanoramaImage>{};
                return std::vector<ui::PanoramaImage>(std::make_move_iterator(std::begin(out)),
                                                      std::make_move_iterator(std::end(out)));
            });
            if (needNow)
                take();
        }
        return blurTextures[0] != 0;
    }
}
