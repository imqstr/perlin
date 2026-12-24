#include "server/ItemPackets.hpp"

#include "util/Log.hpp"
#include "protocol/Packets.hpp"
#include "server/vanilla/BedrockData.hpp"
#include "server/vanilla/CreativeCatalog.hpp"
#include "server/vanilla/CreativeCatalogData.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <stdexcept>
#include <string>
#include <unordered_map>

namespace perlin::server {
    ItemPackets ItemPackets::Build() {
        ItemPackets out;
        BlockCatalog& catalog = BlockCatalog::Instance();
        proto::ItemRegistryPacket registry;
        std::unordered_map<std::string, const std::vector<uint8_t>*> components;
        for (const NamedNbt& c : BedrockData::Instance().ItemComponents())
            components[c.name] = &c.nbt;
        for (const CatalogItem& item : catalog.Items()) {
            proto::ItemstatesEntry entry;
            entry.name = item.name;
            entry.runtimeId = item.networkId;
            entry.componentBased = item.componentBased;
            entry.version = static_cast<proto::ItemstatesEntryVersion>(item.version);
            if (item.custom)
                entry.nbt.bytes = item.custom->ItemComponents(item);
            else if (const auto it = components.find(item.name); it != components.end())
                entry.nbt.bytes = *it->second;
            registry.itemstates.push_back(std::move(entry));
        }
        auto creative = BuildCreativeContent(catalog);
        Log("perlite", "Creative catalog (BDS {}): {} items, {} groups", creative_data::kBdsVersion,
            creative.packet.items.size(), creative.packet.groups.size());
        if (!creative.missing.empty()) {
            std::string missing;
            for (const auto& name : creative.missing) {
                if (!missing.empty())
                    missing += ", ";
                missing += name;
            }
            LogWarn("perlite", "Creative catalog entries missing from the active item registry ({}): {}",
                    creative.missing.size(), missing);
        }
        if (!net::EncodeChecked(registry, out.registry) || !net::EncodeChecked(creative.packet, out.creative))
            throw std::runtime_error("Could not encode Bedrock item registry or creative catalog");
        catalog.SetCreativeEntries(std::move(creative.entries));
        return out;
    }
}
