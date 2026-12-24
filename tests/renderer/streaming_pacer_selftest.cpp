// StreamingPacer: chunk-upload budget learned from frame-time spikes.
#include "client/systems/renderer/StreamingPacer.hpp"

#include <gtest/gtest.h>
#include <random>

TEST(StreamingPacer, SpikesBackOff) {
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> jitter(-0.3, 0.3);
    // Uploads that spike the frame shrink the budget, never below the floor.
    perlin::StreamingPacer p;
    for (int i = 0; i < 100; i++)
        p.Observe(8.0 + jitter(rng), false, true);
    for (int i = 0; i < 100; i++)
        p.Observe(i % 2 ? 8.0 : 16.0, i % 2 == 0, true);
    EXPECT_LE(p.Scale(), perlin::StreamingPacer::kMin + 1e-9) << "spiking uploads back off to the floor";
    EXPECT_GT(p.Spikes(), 0) << "spikes counted";
}

TEST(StreamingPacer, SmoothUploadsGrow) {
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> jitter(-0.3, 0.3);
    // Smooth uploads with a backlog grow the budget, up to the ceiling.
    perlin::StreamingPacer p;
    for (int i = 0; i < 100; i++)
        p.Observe(8.0 + jitter(rng), false, true);
    for (int i = 0; i < 5000; i++)
        p.Observe(8.0 + jitter(rng), true, true);
    EXPECT_GE(p.Scale(), perlin::StreamingPacer::kMax - 1e-9)
        << "smooth uploads with backlog grow to the ceiling";
}

TEST(StreamingPacer, IdleUploadsDoNotGrow) {
    // No backlog: the budget does not grow for nothing.
    perlin::StreamingPacer p;
    for (int i = 0; i < 100; i++)
        p.Observe(8.0, false, false);
    for (int i = 0; i < 2000; i++)
        p.Observe(8.0, true, false);
    EXPECT_EQ(p.Scale(), 1.0) << "no growth without queued uploads";
}

TEST(StreamingPacer, SmallDifferencesAreNotSpikes) {
    // Small relative changes on a fast machine are not spikes (1 ms absolute floor).
    perlin::StreamingPacer p;
    for (int i = 0; i < 100; i++)
        p.Observe(2.0, false, true);
    for (int i = 0; i < 200; i++)
        p.Observe(2.9, true, true);
    EXPECT_EQ(p.Spikes(), 0) << "sub-millisecond differences are not spikes";
}

TEST(StreamingPacer, PausesAreIgnored) {
    // Pauses and loading screens are ignored.
    perlin::StreamingPacer p;
    for (int i = 0; i < 100; i++)
        p.Observe(8.0, false, true);
    p.Observe(900.0, true, true);
    EXPECT_EQ(p.Scale(), 1.0) << "long pauses ignored";
    EXPECT_EQ(p.Spikes(), 0);
}

TEST(StreamingPacer, UploadCostsAreReserved) {
    perlin::StreamingPacer p;
    EXPECT_TRUE(p.Fits(65536, 0.2)) << "unknown cost still respects deadline";
    EXPECT_FALSE(p.Fits(1, 0.0));
    p.RecordUpload(65536, 0.8);
    EXPECT_FALSE(p.Fits(32768, 0.6)) << "reserve measured cost before submitting";
    EXPECT_TRUE(p.Fits(65536, 0.9));
    EXPECT_TRUE(p.Fits(65537, 0.1)) << "independent size buckets";
    p.RecordUpload(65537, 3.0);
    p.RecordUpload(1, 900.0);
    for (int i = 0; i < 10; ++i)
        p.RecordUpload(1, 0.1);
    EXPECT_TRUE(p.Fits(1, 0.2)) << "recover only the cheaper size";
    EXPECT_FALSE(p.Fits(131072, 0.3));
    p.Reset();
    EXPECT_TRUE(p.Fits(131072, 0.3)) << "new level forgets upload costs";
}
