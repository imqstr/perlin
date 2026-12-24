#include "client/systems/multiplayer/InventoryTransactions.hpp"
#include <gtest/gtest.h>
#include <cstdlib>

using namespace perlin::inventory;
TEST(InventoryTransactions, StacksFillUpToTheirLimit) {
    for (int cap : {1, 16, 64, 255}) {
        for (int src = 0; src <= 64; ++src) {
            for (int dst = 0; dst <= cap + 1; ++dst) {
                for (int request : {0, 1, 16, 32, 64, 255, 256}) {
                    int n = TransferCount(request, src, dst, cap);
                    EXPECT_GE(n, 0);
                    EXPECT_LE(n, src);
                    EXPECT_LE(n, request);
                    EXPECT_LE(n, 255);
                    EXPECT_TRUE(n == 0 || dst + n <= cap);
                    EXPECT_EQ(n, std::min({request, src, 255, std::max(0, cap - dst)}));
                }
            }
        }
    }
}

TEST(InventoryTransactions, SlotCapacity) {
    for (int a = 0; a < kTotal; ++a) {
        EXPECT_EQ(SlotCapacity(a, 64),
                  ((a >= kArmor0 && a < kOffhand) || a == kHorse0 || a == kHorse0 + 1 ? 1 : 64));
    }
    EXPECT_TRUE(WearableTransferAllowed(64, 0));
    EXPECT_FALSE(WearableTransferAllowed(64, 1));
    EXPECT_TRUE(WearableTransferAllowed(1, 1));
    EXPECT_FALSE(WearableTransferAllowed(0, 0));
}

TEST(InventoryTransactions, SlotTypes) {
    for (std::size_t slot = 0; slot < kTotal; ++slot) {
        PredictionJournal<kTotal> j;
        std::array<uint64_t, kTotal> revisions{};
        EXPECT_FALSE(j.Owns(slot, 0));
        j.Record(slot, revisions[slot]);
        EXPECT_TRUE(j.Owns(slot, revisions[slot]));
        ++revisions[(slot + 1) % kTotal];
        EXPECT_TRUE(j.Owns(slot, revisions[slot]));
        ++revisions[slot];
        EXPECT_FALSE(j.Owns(slot, revisions[slot]));
    }
}

TEST(InventoryTransactions, SameStackComparesTheItem) {
    perlin::proto::ItemV4 a, b;
    a.networkId = 12;
    a.count = 40;
    a.stackId = 5;
    a.hasStackId = true;
    b = a;
    b.count = 3;
    b.stackId = 9;
    EXPECT_TRUE(SameStack(a, b));
    EXPECT_FALSE(SameRaw(a, b));
    b = a;
    b.metadata = 2;
    EXPECT_FALSE(SameStack(a, b));
    b = a;
    b.blockRuntimeId = 17;
    EXPECT_FALSE(SameStack(a, b));
    a.extra = perlin::proto::ItemExtraDataWithoutBlockingTick{};
    b = a;
    std::get<perlin::proto::ItemExtraDataWithoutBlockingTick>(b.extra).canDestroy.push_back(
        "minecraft:stone");
    EXPECT_FALSE(SameStack(a, b));
    b = a;
    std::get<perlin::proto::ItemExtraDataWithoutBlockingTick>(b.extra).canPlaceOn.push_back("minecraft:dirt");
    EXPECT_FALSE(SameStack(a, b));
    b = a;
    b.extra = std::monostate{};
    EXPECT_TRUE(SameStack(a, b));
    std::get<perlin::proto::ItemExtraDataWithoutBlockingTick>(a.extra).nbt.emplace();
    EXPECT_FALSE(SameStack(a, b));
    b = a;
    EXPECT_TRUE(SameRaw(a, b));
    std::get<perlin::proto::ItemExtraDataWithoutBlockingTick>(b.extra).nbt->nbt.bytes = {10, 0, 0, 0};
    EXPECT_FALSE(SameStack(a, b));
}
