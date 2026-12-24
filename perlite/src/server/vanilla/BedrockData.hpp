#pragma once

#include "world/level/block/BlockCatalog.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace perlin::server {

    struct NamedNbt {
        std::string name;
        std::vector<uint8_t> nbt;
    };

    // The item registry and the data-driven blocks of the game, compiled in by PerliteBedrockData.cmake.
    class BedrockData {
    public:
        static BedrockData& Instance();

        bool Load(std::string& error);

        const std::vector<CatalogItem>& Items() const {
            return items;
        }
        const std::vector<NamedNbt>& ItemComponents() const {
            return itemComponents;
        }
        const std::vector<NamedNbt>& BlockProperties() const {
            return blockProperties;
        }

    private:
        std::vector<CatalogItem> items;
        std::vector<NamedNbt> itemComponents;
        std::vector<NamedNbt> blockProperties;
    };
}
