#include "util/TaskGroup.hpp"

#include <gtest/gtest.h>
#include <chrono>

TEST(TaskGroup, RunsAndStopsItsTasks) {
    using namespace std::chrono_literals;

    std::atomic<int> finished{0};
    std::atomic<int> stopped{0};
    {
        perlin::TaskGroup group;
        for (int i = 0; i < 64; i++)
            EXPECT_TRUE(group.Run([&] {
                finished++;
            })) << "tasks start while the group is open";
        EXPECT_TRUE(group.Run([&](perlin::StopToken stop) {
            while (!stop.stop_requested())
                std::this_thread::sleep_for(1ms);
            stopped++;
        })) << "a stop-aware task starts";
        std::this_thread::sleep_for(50ms);
        EXPECT_EQ(group.Active(), 1) << "finished tasks are reaped, the waiting one stays";
        group.Shutdown();
        EXPECT_EQ(stopped.load(), 1) << "shutdown stops and joins a waiting task";
        EXPECT_FALSE(group.Run([&] {
            finished++;
        })) << "a closed group refuses new work";
    }
    EXPECT_EQ(finished.load(), 64) << "every accepted task ran exactly once";
}

TEST(TaskGroup, DestructorStopsItsTasks) {
    using namespace std::chrono_literals;
    std::atomic<int> stopped{0};

    {
        perlin::TaskGroup group;
        group.Run([&](perlin::StopToken stop) {
            while (!stop.stop_requested())
                std::this_thread::sleep_for(1ms);
            stopped++;
        });
    }
    EXPECT_EQ(stopped.load(), 1) << "the destructor stops and joins";
}
