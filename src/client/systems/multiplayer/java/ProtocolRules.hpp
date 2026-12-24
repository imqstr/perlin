#pragma once

#include "network/java/1.20.1/Java1201Play.hpp"
#include "network/java/JavaInventory.hpp"
#include "network/java/JavaPlayState.hpp"
#include "network/java/JavaWire.hpp"
#include "network/java/JavaWorldEvents.hpp"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::java {
    enum class Attribute { MovementSpeed, MaxHealth, AttackSpeed, KnockbackResistance };
    enum class TitleAction { Title, Subtitle, ActionBar, Times, Clear, Reset };

    struct AttributeName {
        std::string_view name;
        Attribute attribute;
    };

    struct WindowSlot {
        int window = 0;
        uint32_t revision = 0;
        int slot = 0;
        Slot item;
    };

    struct WindowContents {
        uint8_t window = 0;
        uint32_t revision = 0;
        std::vector<Slot> slots;
        std::optional<Slot> cursor;
    };

    // Packets that 1.8.9 and 1.12.2 share. 1.20.1 decodes its own.
    struct LegacyPackets {
        int (*dimension)(Reader&);
        size_t spawnUuidBytes;
        bool objectAlwaysMoves;
        bool pickupHasCount;
        int (*mobId)(Reader&);
        std::string_view (*mobType)(int id);
        std::string_view (*objectType)(int id);
        std::pair<float, float> boatBox;
        // Null when the renderer's sizes are close enough.
        std::pair<float, float> (*mobBox)(std::string_view type, bool large) = nullptr;
        // 0 main hand, 1 off hand, 2 to 5 feet to head.
        int (*equipmentSlot)(Reader&);
        uint8_t effectParticleBits;
        bool (*readSound)(Reader&, NamedSound&);
        bool (*readParticles)(Reader&, ParticleBurst&);
        bool teamsHaveCollision;
    };

    // How one version writes its packets, and what the numbers in them mean.
    struct ProtocolRules {
        const LegacyPackets* legacy = nullptr;

        std::array<double, 3> (*position)(Reader&);
        double (*relativeMove)(Reader&);
        uint32_t (*count)(Reader&);
        bool playerSpawnHasItem = false;
        bool playerSpawnHasMetadata = false;
        bool animatesCriticalHits = false;
        std::span<const AttributeName> attributes;
        size_t attributeNameBytes;

        bool (*readSlot)(Reader&, WindowSlot&);
        bool (*readContents)(Reader&, WindowContents&);
        std::optional<WindowSpec> (*window)(std::string_view type, int slots);
        void (*prepareInventory)(Inventory&);
        std::string (*itemName)(const Slot&);
        v763::ItemDetails (*describeItem)(const Slot&);
        int lastBlockItem;
        std::optional<int> bedColor;

        std::string (*blockName)(uint16_t state);
        std::vector<std::pair<std::string, std::string>> (*blockProperties)(uint16_t state);
        bool statesNeedNeighbours = false;
        double (*blastCoordinate)(Reader&);
        int (*blastCell)(double);
        bool (*readMap)(Reader&, MapPatch&, bool& iconsChanged);
        uint32_t (*mapPixel)(uint8_t color, int x, int y);

        std::span<const TitleAction> titles;
        size_t objectiveNameBytes;
        std::string (*objectiveTitle)(Reader&);
        std::string_view locale;
        std::string_view brandChannel;
        size_t chatLength;

        std::span<const std::string_view> horses;
        int lastDigAction;
        bool elytra = false;
        bool finishesUseOnStatus = false;
        bool reportsInventory = false;
        bool respawnsBeforePosition = false;
        bool answersEveryPack = false;
        bool requestsStatistics = false;
        bool reportsOpenBooks = false;
        bool swapsOffhandInWindows = false;
    };

    extern const ProtocolRules protocol189;
    extern const ProtocolRules protocol1122;
    extern const ProtocolRules protocol1201;
}
