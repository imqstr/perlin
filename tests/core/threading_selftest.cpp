#include "util/TaskGroup.hpp"
#include "util/ThreadPool.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <future>
#include <semaphore>
#include <stdexcept>

TEST(Threading, PoolHelpsTheCaller) {
    using namespace std::chrono_literals;
    perlin::ThreadPool pool(2, false, "test", false, 4);
    std::counting_semaphore<2> entered(0), release(0);
    for (int i = 0; i < 2; ++i)
        pool.Submit([&] {
            entered.release();
            release.acquire();
        });
    entered.acquire();
    entered.acquire();
    std::atomic<int> sum{0};
    auto caller = std::async(std::launch::async, [&] {
        pool.ParallelFor(10000, [&](size_t) {
            ++sum;
        });
    });
    // Unrelated running jobs must not hold a completed frame hostage.
    const bool ready = caller.wait_for(2s) == std::future_status::ready;
    EXPECT_TRUE(ready) << "caller finishes while all helpers are queued";
    if (ready)
        EXPECT_EQ(sum, 10000) << "each range executes once";
    std::function<void()> extra = [&] {
        ++sum;
    };
    if (ready) {
        while (pool.Available())
            EXPECT_TRUE(pool.TrySubmit(extra = [&] {
                ++sum;
            })) << "accept until capacity";
        EXPECT_FALSE(pool.TrySubmit(extra = [&] {
            ++sum;
        })) << "full queue does not move rejected job";
        EXPECT_TRUE(bool(extra));
        EXPECT_EQ(pool.TryAvailable(), 0) << "nonblocking mesh admission respects queue capacity";
    }
    release.release(2);
    caller.get();
    pool.WaitIdle();
    EXPECT_EQ(pool.Pending(), 0) << "drain complete";
    bool thrown = false;
    try {
        pool.ParallelFor(128, [](size_t) {
            throw std::runtime_error("test");
        });
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    EXPECT_TRUE(thrown) << "parallel exception propagates";
    pool.Stop();
    EXPECT_FALSE(pool.Submit([] {})) << "stopped pool refuses submission";
}

TEST(Threading, PoolWithoutWorkersRunsInline) {
    using namespace std::chrono_literals;
    perlin::ThreadPool pool(0);
    int value = 0;
    EXPECT_TRUE(pool.Submit([&] {
        pool.Submit([&] {
            ++value;
        });
    })) << "zero-worker nested job";
    pool.WaitIdle();
    EXPECT_EQ(value, 1) << "inline nested job executed";
}

TEST(Threading, TaskGroupReusesItsWorkers) {
    using namespace std::chrono_literals;
    perlin::TaskGroup group(2);
    std::atomic<int> ran{0}, stopped{0};
    std::counting_semaphore<2> entered(0);
    for (int i = 0; i < 2; ++i)
        group.Run([&](perlin::StopToken token) {
            entered.release();
            while (!token.stop_requested())
                std::this_thread::yield();
            ++stopped;
        });
    entered.acquire();
    entered.acquire();
    for (int i = 0; i < 100; ++i)
        EXPECT_TRUE(group.Run([&ran, owned = std::make_unique<int>(1)] {
            ran += *owned;
        })) << "accept move-only task";
    EXPECT_EQ(group.WorkerCount(), 2) << "bounded reusable I/O workers";
    EXPECT_EQ(group.Active(), 102);
    group.Run([] {
        throw std::runtime_error("test");
    });
    group.Shutdown();
    EXPECT_EQ(ran, 100) << "cancel and drain accepted I/O jobs";
    EXPECT_EQ(stopped, 2);
    EXPECT_EQ(group.Failures(), 1) << "I/O failure observed";
    EXPECT_FALSE(group.Run([] {})) << "closed group rejects jobs";
}
