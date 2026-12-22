#include "client/systems/replay/OwnedJobs.hpp"
#include <cstdio>
struct Result {
    uint64_t ticket;
    bool done, success;
    std::string message, output;
};
using Jobs = perlin::replay::OwnedJobs<int, Result>;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x);                                             \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main() {
    Jobs jobs;
    auto a = jobs.Submit("a", 1), b = jobs.Submit("b", 2);
    CHECK(a && b && a != b);
    CHECK(!jobs.Get("b", a));
    CHECK(jobs.Cancel("b", a) == Jobs::CancelResult::NotFound);
    CHECK(jobs.Cancel("a", a) == Jobs::CancelResult::Cancelled);
    const auto cancelled = jobs.Get("a", a);
    CHECK(cancelled && cancelled->done && !cancelled->success);
    auto run = jobs.Take();
    CHECK(run && run->first == b && run->second == 2);
    CHECK(jobs.Cancel("b", b) == Jobs::CancelResult::RunningOrDone);
    jobs.Complete(b, {b, true, true, "ok", "clip"});
    const auto completed = jobs.Get("b", b);
    CHECK(completed && completed->success);
    for (int i = 0; i < 32; ++i)
        CHECK(jobs.Submit("a", i));
    CHECK(!jobs.Submit("a", 99));
    for (int i = 0; i < 32; ++i)
        CHECK(jobs.Submit("b", i));
    CHECK(!jobs.Submit("c", 0));
    run = jobs.Take();
    CHECK(run);
    jobs.Drop("a");
    jobs.Complete(run->first, {run->first, true, true, "late", ""});
    CHECK(jobs.List("a").empty());
    jobs.Drop("b");
    CHECK(!jobs.Take());
    CHECK(jobs.Submit("a", 0) > b);
    Jobs history;
    const auto active = history.Submit("owner", 1);
    CHECK(active && history.Take());
    for (int i = 0; i < 512; ++i) {
        const auto ticket = history.Submit("owner", i);
        CHECK(ticket && history.Cancel("owner", ticket) == Jobs::CancelResult::Cancelled);
    }
    CHECK(history.List("owner").size() == 512);
    CHECK(history.Get("owner", active));
    CHECK(!history.Get("owner", active + 1));
    std::puts("Owned replay jobs: isolation, cancellation, limits and unload passed");
}
