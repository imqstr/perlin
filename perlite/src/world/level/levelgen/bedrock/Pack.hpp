#pragma once
// Native biome, feature and spawn definitions; optional fixture parser for reference testing.

#include "util/Json.hpp"

#include <map>
#include <memory>
#include <string>

namespace perlin::server::bedrock {

    class Pack {
    public:
        // Loads <folder>/biomes/*.biome.json, features/*.json and feature_rules/*.json. Returns null when the folder
        // has no biome documents.
        static std::shared_ptr<const Pack> Builtin();
        static std::shared_ptr<const Pack> Load(const std::string& folder, std::string& error);

        // The "components" object of a biome document by its pack name.
        json::View BiomeComponents(const std::string& pack) const;
        const std::string& Folder() const {
            return folder;
        }
        const std::map<std::string, json::Document>& Features() const {
            return features;
        }
        const std::map<std::string, json::Document>& FeatureRules() const {
            return featureRules;
        }
        const std::map<std::string, json::Document>& SpawnRuleDocuments() const {
            return spawnRules;
        }

    private:
        std::string folder;
        std::map<std::string, json::Document> biomes; // pack name -> whole document
        std::map<std::string, json::Document> features;
        std::map<std::string, json::Document> featureRules;
        std::map<std::string, json::Document> spawnRules;
    };
}
