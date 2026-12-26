#pragma once
#include "client/systems/resources/JavaPack.hpp"
#include "client/systems/resources/PackSettings.hpp"
#include "client/systems/resources/RuntimeAssetValidation.hpp"

#include <cstdint>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace perlin {
    class TexturePack {
    public:
        static TexturePack& Instance();

        bool Open(const std::string& packsDir, const std::string& name, std::string& error);
        bool OpenStack(const std::string& packsDir, const std::vector<std::string>& names,
                       std::string& error);
        void Close();
        // Asked for the folder of a pack that offers several, each time a stack opens.
        void SetChoices(const PackChoices* choices);
        // The settings of the open packs, the top one first.
        std::vector<PackOptions> Options() const;
        // A server resource pack (Java S48): the top pack of every stack until cleared.
        void SetServerOverlay(std::string path);
        bool ServerOverlayLoaded() const;
        bool Active() const;
        uint64_t Generation() const {
            return generation.load();
        }
        bool Load(const std::string& rel, Texture& out) const;
        struct Match {
            size_t layer;
            std::string path;
            // Cut from a Java texture instead of a file at `path`.
            bool java = false;
        };
        bool LoadCandidates(const std::vector<std::string>& paths, Texture& out,
                            Match* match = nullptr) const;
        javapack::GrassLayers LoadJavaGrassLayers(const std::vector<std::string>& sidePaths) const;
        bool Has(const std::string& rel) const;
        std::vector<std::string> ReadTextLayers(const std::string& rel) const;
        std::vector<std::string> ListFiles(const std::string& dirRel, const std::string& suffix) const;
        std::vector<std::string> ListFiles(const std::string& dirRel, const std::string& suffix,
                                           bool recursive) const;
        std::string Description() const;

        struct AssetLayer {
            std::string name;
            bool java;
            // Belongs to a plugin instead of a pack.
            bool runtime = false;
        };
        std::pair<uint64_t, std::vector<AssetLayer>> AssetLayers() const;
        bool AssetRead(uint64_t version, uint32_t layer, const std::string& path, std::vector<uint8_t>& out,
                       size_t limit = 1u << 20) const;
        bool AssetFiles(uint64_t version, uint32_t layer, const std::string& directory,
                        const std::string& suffix, std::vector<std::string>& out) const;
        bool ReplaceRuntime(const std::string& owner, runtime_assets::Files files);
        bool RemoveRuntime(const std::string& owner);
        std::vector<std::string> RuntimeFiles(const std::string& owner) const;
        size_t LayerCount() const;
        bool LayerJava(size_t layer) const;
        bool LayerReadText(size_t layer, const std::string& rel, std::string& out) const;
        bool LayerLoad(size_t layer, const std::string& rel, Texture& out) const;
        // The files of a Bedrock pack whose lower-case path is wanted. Nothing for the layer of a plugin.
        std::map<std::string, std::string>
        LayerTexts(size_t layer, const std::function<bool(std::string_view)>& wanted) const;

    public:
        struct Impl;

    private:
        TexturePack();
        ~TexturePack();
        std::unique_ptr<Impl> impl;
        std::atomic<uint64_t> generation{0};
    };
}
