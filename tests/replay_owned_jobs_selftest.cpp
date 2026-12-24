#include "client/systems/replay/OwnedJobs.hpp"

#include <gtest/gtest.h>

namespace {
    struct Result {
        uint64_t ticket;
        bool done, success;
        std::string message, output;
    };
    using Jobs = perlin::replay::OwnedJobs<int, Result>;
}

TEST(ReplayOwnedJobs, JobsBelongToTheirOwner) {
    Jobs jobs;
    auto a = jobs.Submit("a", 1), b = jobs.Submit("b", 2);
    EXPECT_TRUE(a);
    EXPECT_TRUE(b);
    EXPECT_NE(a, b);
    EXPECT_FALSE(jobs.Get("b", a));
    EXPECT_EQ(jobs.Cancel("b", a), Jobs::CancelResult::NotFound);
    EXPECT_EQ(jobs.Cancel("a", a), Jobs::CancelResult::Cancelled);
    const auto cancelled = jobs.Get("a", a);
    ASSERT_TRUE(cancelled);
    EXPECT_TRUE(cancelled->done);
    EXPECT_FALSE(cancelled->success);
    auto run = jobs.Take();
    ASSERT_TRUE(run);
    EXPECT_EQ(run->first, b);
    EXPECT_EQ(run->second, 2);
    EXPECT_EQ(jobs.Cancel("b", b), Jobs::CancelResult::RunningOrDone);
    jobs.Complete(b, {b, true, true, "ok", "clip"});
    const auto completed = jobs.Get("b", b);
    ASSERT_TRUE(completed);
    EXPECT_TRUE(completed->success);
    for (int i = 0; i < 32; ++i)
        EXPECT_TRUE(jobs.Submit("a", i));
    EXPECT_FALSE(jobs.Submit("a", 99));
    for (int i = 0; i < 32; ++i)
        EXPECT_TRUE(jobs.Submit("b", i));
    EXPECT_FALSE(jobs.Submit("c", 0));
    run = jobs.Take();
    ASSERT_TRUE(run);
    jobs.Drop("a");
    jobs.Complete(run->first, {run->first, true, true, "late", ""});
    EXPECT_TRUE(jobs.List("a").empty());
    jobs.Drop("b");
    EXPECT_FALSE(jobs.Take());
    EXPECT_GT(jobs.Submit("a", 0), b);
}

TEST(ReplayOwnedJobs, HistoryIsLimited) {
    Jobs history;
    const auto active = history.Submit("owner", 1);
    EXPECT_TRUE(active);
    EXPECT_TRUE(history.Take());
    for (int i = 0; i < 512; ++i) {
        const auto ticket = history.Submit("owner", i);
        EXPECT_TRUE(ticket);
        EXPECT_EQ(history.Cancel("owner", ticket), Jobs::CancelResult::Cancelled);
    }
    EXPECT_EQ(history.List("owner").size(), 512);
    EXPECT_TRUE(history.Get("owner", active));
    EXPECT_FALSE(history.Get("owner", active + 1));
}
