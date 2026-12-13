#include "client/ui/engine_host/EngineHost.hpp"

#include "client/systems/resources/TextureLoader.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/util/FnvHash.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstddef>
#include <string>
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

    PackLayer readDirectoryLayer(const std::string& directory, std::string name) {
        PackLayer layer;
        layer.mName = std::move(name);
        std::error_code error;
        const std::filesystem::path base(directory);
        if (directory.empty() || !std::filesystem::is_directory(base, error)) return layer;
        // Filter while walking, not afterwards. A resource pack root can hold tens
        // of thousands of textures and sounds; spending a fixed file budget on
        // them before the walk reaches ui/ would drop the definitions entirely.
        std::vector<std::pair<std::filesystem::path, std::string>> files;
        for (auto it = std::filesystem::recursive_directory_iterator(
                 base, std::filesystem::directory_options::skip_permission_denied, error
             );
             !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
            if (files.size() >= MaxFilesPerLayer) break;
            if (!it->is_regular_file(error)) continue;
            auto relative = std::filesystem::relative(it->path(), base, error).generic_string();
            if (error) {
                error.clear();
                continue;
            }
            if (!(uiDocument(relative) || fontFile(relative) || languageFile(relative))) continue;
            files.emplace_back(it->path(), std::move(relative));
        }
        std::ranges::sort(files, {}, [](const auto& entry) {
            return entry.second;
        });
        for (const auto& [path, relative] : files) {
            std::ifstream input(path, std::ios::binary);
            if (!input) continue;
            input.seekg(0, std::ios::end);
            const auto size = input.tellg();
            if (size <= 0 || static_cast<std::uint64_t>(size) > MaxFileBytes) continue;
            input.seekg(0, std::ios::beg);
            std::vector<char> bytes(static_cast<std::size_t>(size));
            input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            if (!input) continue;
            auto& stored = layer.mFiles.emplace_back(std::move(relative), std::vector<std::byte>{});
            stored.second.assign(
                reinterpret_cast<const std::byte*>(bytes.data()),
                reinterpret_cast<const std::byte*>(bytes.data()) + bytes.size()
            );
        }
        return layer;
    }

    EngineContent buildEngineContent(
        std::span<const PackLayer> packsLowestFirst, std::uint32_t generation, const ImageDecode& decode
    ) {
        EngineContent out;
        out.mGeneration = generation;
        if (packsLowestFirst.empty()) return out;

        // Documents -------------------------------------------------------
        std::vector<engine::content::UiPackInput> documentPacks;
        documentPacks.reserve(packsLowestFirst.size());
        std::vector<std::vector<engine::content::UiPackFile>> documentFiles;
        documentFiles.reserve(packsLowestFirst.size());
        for (std::size_t i{}; i < packsLowestFirst.size(); ++i) {
            const auto& layer = packsLowestFirst[i];
            std::vector<engine::content::UiPackFile> files;
            files.reserve(layer.mFiles.size());
            for (const auto& [path, bytes] : layer.mFiles)
                files.push_back({ path, std::span<const std::byte>(bytes.data(), bytes.size()) });
            documentFiles.push_back(std::move(files));
            documentPacks.push_back({ static_cast<std::uint32_t>(i), documentFiles.back() });
        }
        auto documents = std::make_shared<engine::content::UiDocumentSet>(
            engine::content::buildUiDocumentSet(documentPacks)
        );
        for (const auto& error : documents->mErrors) {
            if (out.mDiagnostics.size() >= 64) break;
            out.mDiagnostics.push_back("content: pack " + std::to_string(error.mPackIndex) + " " + error.mPath);
        }

        // Fonts -----------------------------------------------------------
        // Pages are decoded here so the font reader sees real pixel dimensions
        // and occupancy instead of guessing from declarations alone.
        std::vector<engine::content::FontPackInput> fontPacks;
        std::vector<std::vector<engine::content::UiPackFile>> fontFiles;
        std::vector<std::vector<engine::content::BitmapInput>> decoded;
        std::vector<std::vector<std::vector<std::uint8_t>>> decodedPixels;
        fontPacks.reserve(packsLowestFirst.size());
        fontFiles.reserve(packsLowestFirst.size());
        decoded.reserve(packsLowestFirst.size());
        decodedPixels.reserve(packsLowestFirst.size());
        for (std::size_t i{}; i < packsLowestFirst.size(); ++i) {
            const auto& layer = packsLowestFirst[i];
            std::vector<engine::content::UiPackFile> files;
            std::vector<engine::content::BitmapInput> pages;
            std::vector<std::vector<std::uint8_t>> pixels;
            for (const auto& [path, bytes] : layer.mFiles) {
                if (!fontFile(path)) continue;
                files.push_back({ path, std::span<const std::byte>(bytes.data(), bytes.size()) });
                if (!(path.ends_with(".png") || path.ends_with(".tga"))) continue;
                ::perlin::Texture image;
                if (!decode || !decode(path, image) || image.pixels.empty()) continue;
                const auto width = static_cast<std::uint32_t>(image.width);
                const auto height = static_cast<std::uint32_t>(image.height);
                pixels.push_back(std::move(image.pixels));
                pages.push_back({ path, width, height, {} });
                out.mPagePaths.push_back(path);
            }
            fontFiles.push_back(std::move(files));
            decodedPixels.push_back(std::move(pixels));
            decoded.push_back(std::move(pages));
            // Pixel spans are rebuilt after the vectors stop growing.
        }
        for (std::size_t i{}; i < fontFiles.size(); ++i) {
            for (std::size_t p{}; p < decoded[i].size(); ++p) {
                const auto& pixels = decodedPixels[i][p];
                decoded[i][p].mRgba = std::span<const std::byte>(
                    reinterpret_cast<const std::byte*>(pixels.data()), pixels.size()
                );
            }
            fontPacks.push_back({ { static_cast<std::uint32_t>(i), fontFiles[i] }, decoded[i] });
        }
        if (!fontPacks.empty()) {
            auto fonts = engine::content::buildFontData({ fontPacks });
            if (fonts)
                out.mFonts = std::make_shared<engine::content::FontData>(std::move(*fonts));
            else {
                out.mFonts = std::make_shared<engine::content::FontData>();
                if (out.mDiagnostics.size() < 64) out.mDiagnostics.push_back("content: font inputs rejected");
            }
        } else
            out.mFonts = std::make_shared<engine::content::FontData>();

        // Language --------------------------------------------------------
        std::vector<engine::content::LangInput> languages;
        for (std::size_t i{}; i < packsLowestFirst.size(); ++i) {
            for (const auto& [path, bytes] : packsLowestFirst[i].mFiles) {
                if (!languageFile(path)) continue;
                languages.push_back(
                    { static_cast<std::uint32_t>(i), std::span<const std::byte>(bytes.data(), bytes.size()) }
                );
            }
        }
        out.mStrings = std::make_shared<engine::content::StringTable>(engine::content::mergeLang(languages));
        out.mDocuments = std::move(documents);
        return out;
    }
} // namespace perlin::ui::engine_host
