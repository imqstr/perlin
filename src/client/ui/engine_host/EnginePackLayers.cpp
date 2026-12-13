#include "client/ui/engine_host/EngineHost.hpp"

#include "client/systems/resources/TexturePack.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine_host {
    namespace {
        constexpr std::size_t MaxFileBytes{ 8U << 20 };
        constexpr std::size_t MaxFilesPerLayer{ 8192 };
        constexpr std::size_t MaxTotalFiles{ 24576 };
        constexpr std::size_t MaxPackLayers{ 32 };

        bool fontFile(std::string_view path) {
            return path.starts_with("font/");
        }
        bool languageFile(std::string_view path) {
            return path.starts_with("texts/") && path.ends_with(".lang");
        }
        bool uiDocument(std::string_view path) {
            return path.starts_with("ui/") && path.ends_with(".json");
        }
    } // namespace

    std::vector<PackLayer> collectPackLayers(::perlin::TexturePack& pack) {
        std::vector<PackLayer> layers;
        const auto [generation, assets] = pack.AssetLayers();
        if (!generation || assets.size() > MaxPackLayers) return layers;
        // AssetLayers reports highest priority first; the content readers want
        // lowest first so that later inputs override earlier ones.
        layers.resize(assets.size());
        std::size_t total{};
        for (std::size_t i{}; i < assets.size(); ++i) {
            const auto layer = assets.size() - 1 - i;
            auto& out = layers[i];
            out.mName = assets[layer].name;
            for (const auto folder : { std::string_view("ui"), std::string_view("font"),
                                       std::string_view("font/smooth"), std::string_view("texts") }) {
                std::vector<std::string> files;
                if (!pack.AssetFiles(generation, static_cast<std::uint32_t>(layer), std::string(folder), "", files))
                    continue;
                for (const auto& rel : files) {
                    if (out.mFiles.size() >= MaxFilesPerLayer || total >= MaxTotalFiles) break;
                    if (!(uiDocument(rel) || fontFile(rel) || languageFile(rel))) continue;
                    std::vector<std::uint8_t> bytes;
                    if (!pack.AssetRead(generation, static_cast<std::uint32_t>(layer), rel, bytes, MaxFileBytes))
                        continue;
                    out.mFiles.emplace_back(
                        rel,
                        std::vector<std::byte>{
                            reinterpret_cast<const std::byte*>(bytes.data()),
                            reinterpret_cast<const std::byte*>(bytes.data()) + bytes.size()
                        }
                    );
                    ++total;
                }
            }
            // Drop empty layers so the content readers do not count them against
            // their layer budget.
            if (out.mFiles.empty()) {
                layers.erase(layers.begin() + static_cast<std::ptrdiff_t>(i));
                --i;
            }
        }
        return layers;
    }
} // namespace perlin::ui::engine_host
