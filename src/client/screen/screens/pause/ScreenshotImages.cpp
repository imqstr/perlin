#include "ScreenshotGallery.hpp"
#include "util/PackPath.hpp"
#include <stb_image_write.h>
#include <algorithm>
#include <chrono>
#include <cstring>

namespace perlin::screen::screenshots {
    namespace {
        Picture Decode(int index, const std::string& path, bool full) {
            Picture result;
            result.index = index;
            result.full = full;
            int w = 0, h = 0;
            Texture src;
            if (!ProbeTextureSize(path, w, h) || w <= 0 || h <= 0 || static_cast<int64_t>(w) * h > 40000000 ||
                !LoadTexture(path, src))
                return result;
            result.width = src.width;
            result.height = src.height;
            const int limit = full ? 4096 : 320;
            const int side = std::max(src.width, src.height);
            if (side <= limit) {
                result.pixels = std::move(src);
                return result;
            }
            auto& out = result.pixels;
            out.width = std::max(1, int(int64_t(src.width) * limit / side));
            out.height = std::max(1, int(int64_t(src.height) * limit / side));
            out.pixels.resize(size_t(out.width) * out.height * 4);
            for (int y = 0; y < out.height; ++y) {
                const size_t sy = size_t(y) * src.height / out.height;
                for (int x = 0; x < out.width; ++x) {
                    const size_t sx = size_t(x) * src.width / out.width;
                    std::memcpy(&out.pixels[(size_t(y) * out.width + x) * 4],
                                &src.pixels[(sy * src.width + sx) * 4], 4);
                }
            }
            return result;
        }

        template <class F> auto Schedule(const Run& run, F work) {
            using Result = std::invoke_result_t<F>;
            auto task = std::make_shared<std::packaged_task<Result()>>(std::move(work));
            auto result = task->get_future();
            if (!run || !run([task] {
                    (*task)();
                }))
                (*task)();
            return result;
        }
    }

    void Gallery::Clear() {
        *this = Gallery{};
    }

    void Gallery::Poll(const Run& run) {
        using namespace std::chrono_literals;
        if (exporting.valid() && exporting.wait_for(0s) == std::future_status::ready) {
            auto png = exporting.get();
            if (!png.empty())
                saved = platform::DownloadScreenshot(exportName, std::move(png));
            else
                message = "Could not export image";
        }
        if (saved && saved->load() != platform::SkinSave::Pending) {
            const auto state = saved->load();
            message = state == platform::SkinSave::Failed      ? "Save failed"
                      : state == platform::SkinSave::Cancelled ? ""
                                                               : "Image exported";
            saved.reset();
        }
        const bool full = preview >= 0;
        std::erase_if(ready, [&](const auto& pair) {
            return !visible.contains(pair.first) || pair.second.full != full;
        });
        if (loading.valid()) {
            if (loading.wait_for(0s) != std::future_status::ready)
                return;
            auto pic = loading.get();
            if (pic.full == full && visible.contains(pic.index))
                ready.emplace(pic.index, std::move(pic));
        }
        // One in-flight decode. A worker only owns the path, never a screen or renderer pointer.
        for (int index : visible) {
            if (ready.contains(index))
                continue;
            const auto path = paths::PackName(directory / paths::PackPath(shots[index].name));
            loading = Schedule(run, [index, path, full] {
                return Decode(index, path, full);
            });
            break;
        }
    }

    void Gallery::Export(const Run& run) {
        if (exporting.valid() || saved || preview < 0)
            return;
        auto name = paths::PackPath(shots[filtered[preview]].name);
        const auto path = paths::PackName(directory / name);
        exportName = paths::PackName(name.replace_extension(".png"));
        message = "Exporting...";
        exporting = Schedule(run, [path] {
            int w = 0, h = 0;
            Texture image;
            std::string png;
            if (ProbeTextureSize(path, w, h) && static_cast<int64_t>(w) * h <= 40000000 &&
                LoadTexture(path, image)) {
                const auto append = [](void* dst, void* data, int bytes) {
                    static_cast<std::string*>(dst)->append(static_cast<const char*>(data), bytes);
                };
                if (!stbi_write_png_to_func(append, &png, image.width, image.height, 4, image.pixels.data(),
                                            image.width * 4))
                    png.clear();
            }
            return png;
        });
    }
}
