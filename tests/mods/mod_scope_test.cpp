#include "client/systems/mods/ModInternal.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

namespace perlin::mods {
    namespace {
        abi::Status Invoke(ModManager& m, abi::Op op) {
            CallContext ctx;
            ctx.permissions = ~0u;
            abi::Reader reader(nullptr, 0);
            abi::Writer writer;
            return m.InvokeOp(op, ctx, reader, writer);
        }
    }

    namespace {
        struct Owner {
            std::atomic<int> magic{1};
            std::atomic<int> calls{0};
            std::atomic<int> violations{0};
        };
    }

    TEST(ModScope, RegistrationLifecycle) {
        ModManager m;
        EXPECT_FALSE(m.HasOp(abi::Op::Clock));
        Owner owner;
        {
            OpScope scope(m);
            scope.Register(abi::Op::Clock, [&owner](CallContext&, abi::Reader&, abi::Writer&) {
                owner.calls++;
                return abi::Status::Ok;
            });
            EXPECT_TRUE(m.HasOp(abi::Op::Clock));
            EXPECT_EQ(Invoke(m, abi::Op::Clock), abi::Status::Ok);
            EXPECT_EQ(owner.calls, 1);
        }
        EXPECT_FALSE(m.HasOp(abi::Op::Clock));
        EXPECT_EQ(Invoke(m, abi::Op::Clock), abi::Status::UnknownOp);
        EXPECT_EQ(owner.calls, 1);
    }

    TEST(ModScope, ScopesAreIndependent) {
        ModManager m;
        int unscoped = 0;
        m.Register(abi::Op::Log, [&unscoped](CallContext&, abi::Reader&, abi::Writer&) {
            unscoped++;
            return abi::Status::Ok;
        });
        auto a = std::make_unique<OpScope>(m);
        OpScope b(m);
        a->Register(abi::Op::Clock, [](CallContext&, abi::Reader&, abi::Writer&) {
            return abi::Status::Ok;
        });
        b.Register(abi::Op::ApiInfo, [](CallContext&, abi::Reader&, abi::Writer&) {
            return abi::Status::Ok;
        });
        a.reset();
        EXPECT_FALSE(m.HasOp(abi::Op::Clock));
        EXPECT_TRUE(m.HasOp(abi::Op::ApiInfo));
        EXPECT_TRUE(m.HasOp(abi::Op::Log));
        EXPECT_EQ(Invoke(m, abi::Op::Log), abi::Status::Ok);
        EXPECT_EQ(unscoped, 1);
    }

    TEST(ModScope, ReplacementSurvivesOldScopeClose) {
        ModManager m;
        int which = 0;
        auto first = std::make_unique<OpScope>(m);
        first->Register(abi::Op::Clock, [&which](CallContext&, abi::Reader&, abi::Writer&) {
            which = 1;
            return abi::Status::Ok;
        });
        OpScope second(m);
        second.Register(abi::Op::Clock, [&which](CallContext&, abi::Reader&, abi::Writer&) {
            which = 2;
            return abi::Status::Ok;
        });
        first.reset();
        EXPECT_TRUE(m.HasOp(abi::Op::Clock));
        EXPECT_EQ(Invoke(m, abi::Op::Clock), abi::Status::Ok);
        EXPECT_EQ(which, 2);
    }

    TEST(ModScope, QueuedTasksDropWithScope) {
        ModManager m;
        int ran = 0, kept = 0;
        {
            OpScope scope(m);
            scope.PostMain([&ran] {
                ran++;
            });
            m.PostMain([&kept] {
                kept++;
            });
        }
        m.Pump();
        EXPECT_EQ(ran, 0);
        EXPECT_EQ(kept, 1);

        OpScope live(m);
        live.PostMain([&ran] {
            ran++;
        });
        m.Pump();
        EXPECT_EQ(ran, 1);
    }

    TEST(ModScope, PostAfterCloseIsRejected) {
        ModManager m;
        int ran = 0;
        ScopeId id;
        {
            OpScope scope(m);
            id = scope.Id();
        }
        m.PostMain(
            [&ran] {
                ran++;
            },
            id);
        m.Pump();
        EXPECT_EQ(ran, 0);
    }

    TEST(ModScope, ClosedBetweenDrainAndRun) {
        ModManager m;
        int ran = 0;
        auto scope = std::make_unique<OpScope>(m);
        OpScope* raw = scope.get();
        m.PostMain([&scope] {
            scope.reset();
        });
        raw->PostMain([&ran] {
            ran++;
        });
        m.PostMain([&ran] {
            ran += 10;
        });
        m.Pump();
        EXPECT_EQ(ran, 10);
    }

    TEST(ModScope, ImageLoaderReleasedWithScope) {
        ModManager m;
        bool called = false;
        {
            OpScope scope(m);
            scope.SetImageLoader([&called](const std::string&, int&, int&, std::vector<uint8_t>&) {
                called = true;
                return false;
            });
        }
        EXPECT_FALSE(called);
    }

    TEST(ModScope, CloseWaitsForInFlightHandlers) {
        ModManager m;
        for (int round = 0; round < 40; round++) {
            Owner owner;
            auto scope = std::make_unique<OpScope>(m);
            std::atomic<bool> entered{false};
            scope->Register(abi::Op::Clock, [&owner, &entered](CallContext&, abi::Reader&, abi::Writer&) {
                entered = true;
                if (owner.magic.load() != 1)
                    owner.violations++;
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
                if (owner.magic.load() != 1)
                    owner.violations++;
                owner.calls++;
                return abi::Status::Ok;
            });
            std::atomic<bool> stop{false};
            std::thread caller([&] {
                while (!stop.load())
                    Invoke(m, abi::Op::Clock);
            });
            while (!entered.load())
                std::this_thread::yield();
            scope.reset();
            owner.magic = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            stop = true;
            caller.join();
            EXPECT_EQ(owner.violations, 0);
            EXPECT_GE(owner.calls, 1);
        }
    }

    TEST(ModScope, ConcurrentChurn) {
        ModManager m;
        std::atomic<bool> stop{false};
        std::atomic<int> violations{0};
        std::vector<std::thread> callers;
        for (int t = 0; t < 4; t++)
            callers.emplace_back([&] {
                while (!stop.load())
                    Invoke(m, abi::Op::Clock);
            });
        for (int i = 0; i < 400; i++) {
            Owner owner;
            {
                OpScope scope(m);
                scope.Register(abi::Op::Clock,
                               [&owner, &violations](CallContext&, abi::Reader&, abi::Writer&) {
                                   if (owner.magic.load() != 1)
                                       violations++;
                                   return abi::Status::Ok;
                               });
                scope.PostMain([&owner, &violations] {
                    if (owner.magic.load() != 1)
                        violations++;
                });
                std::this_thread::yield();
            }
            owner.magic = 0;
            m.Pump();
        }
        stop = true;
        for (auto& t : callers)
            t.join();
        EXPECT_EQ(violations, 0);
    }

    struct ModApiTestAccess {
        static void Dependencies() {
            std::vector<PluginDescriptor> plugins{{"a_consumer", "1.0", {{"z_library", ">=1.2"}}},
                                                  {"z_library", "1.2.3"}};
            std::vector<size_t> order;
            LoadInDependencyOrder(plugins, [&](size_t i) {
                order.push_back(i);
                return std::string{};
            });
            EXPECT_EQ(order, (std::vector<size_t>{1, 0}));
            plugins[1].dependencies.push_back({"a_consumer", "*"});
            order.clear();
            LoadInDependencyOrder(plugins, [&](size_t i) {
                order.push_back(i);
                return std::string{};
            });
            EXPECT_TRUE(order.empty());
            EXPECT_FALSE(plugins[0].error.empty());
            EXPECT_FALSE(plugins[1].error.empty());
        }
        static void BackgroundFrames() {
            using namespace abi;
            ModManager manager;
            manager.RegisterCore();
            int snapshots = 0;
            manager.Register(Op::PlayerState, [&](CallContext&, Reader&, Writer& out) {
                out.put<int32_t>(++snapshots);
                return Status::Ok;
            });

            // No worker: dispatch must return with the slot pending, without a timeout or data replacement.
            ModManager::Plugin a, b;
            std::vector<ModManager::Plugin*> plugins{&a, &b};
            for (auto* plugin : plugins) {
                plugin->loaded = true;
                plugin->asyncFrames = true;
            }
            Writer frame;
            frame.write(EventFrame{.dt = 0.125f});
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_TRUE(a.job.snapshot);
            EXPECT_TRUE(b.job.snapshot);
            EXPECT_EQ(a.job.snapshot, b.job.snapshot);
            EXPECT_EQ(snapshots, 1);
            EXPECT_FALSE(a.job.done);
            EXPECT_FALSE(b.job.done);
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_EQ(a.frameDtAccum, 0.125f);
            EXPECT_EQ(snapshots, 1);
            int32_t state = 0;
            auto call = [&](Op op, const Writer& input = Writer{}) {
                return manager.HostCall(a, static_cast<uint32_t>(op), input.Data(), input.Size(),
                                        reinterpret_cast<uint8_t*>(&state), sizeof(state));
            };
            EXPECT_EQ(call(Op::PlayerState), 4);
            EXPECT_EQ(state, 1);
            EXPECT_EQ(call(Op::PlayerState), 4);
            EXPECT_EQ(snapshots, 1);
            EXPECT_EQ(call(Op::Look), static_cast<int32_t>(Status::Unavailable));
            EXPECT_EQ(call(Op::BatchApply), static_cast<int32_t>(Status::Unavailable));

            Writer task;
            task.write(AsyncWork{12, {1, 2}});
            EXPECT_EQ(call(Op::AsyncTaskSubmit, task), 0);
            EXPECT_EQ(call(Op::AsyncTaskSubmit, task), static_cast<int32_t>(Status::Failed));
            Writer cancel;
            cancel.put<uint32_t>(12);
            EXPECT_EQ(call(Op::AsyncTaskCancel, cancel), 0);
            EXPECT_EQ(call(Op::AsyncTaskCancel, cancel), static_cast<int32_t>(Status::NotFound));
            EXPECT_EQ(call(Op::AsyncTaskSubmit, task), 0);
            a.job.done = true;
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_EQ(a.job.event, Event::AsyncTask);
            EXPECT_EQ(a.job.payload, task.data);
            EXPECT_TRUE(a.job.tasks.empty());
            EXPECT_EQ(snapshots, 2);
            a.job.done = true;
            manager.DispatchFrame(plugins, frame, 10000);
            Reader merged(a.job.payload.data(), a.job.payload.size());
            EXPECT_EQ(a.job.event, Event::Frame);
            EXPECT_EQ(merged.get<float>(), 0.375f);
            EXPECT_TRUE(b.job.snapshot);
            EXPECT_EQ(b.frameDtAccum, 0.375f);

            a.job.done = b.job.done = true;
            manager.workerCpuNs = 1000000000;
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_FALSE(a.job.snapshot);
            EXPECT_FALSE(b.job.snapshot);
            EXPECT_EQ(a.frameDtAccum, 0.125f);
            for (int i = 0; i < 9; ++i)
                manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_TRUE(a.job.snapshot);
            EXPECT_TRUE(b.job.snapshot);

            // One expensive callback must leave a turn for the next plugin next frame.
            a.job.done = b.job.done = true;
            manager.frameCursor = 0;
            a.job.cpuNs = b.job.cpuNs = 200000000;
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_TRUE(a.job.snapshot);
            EXPECT_FALSE(b.job.snapshot);
            a.job.done = true;
            manager.DispatchFrame(plugins, frame, 10000);
            EXPECT_TRUE(b.job.snapshot);
            EXPECT_FALSE(a.job.snapshot);
        }
    };

    TEST(ModManager, LoadsDependenciesFirst) {
        ModApiTestAccess::Dependencies();
    }

    TEST(ModManager, FramesWaitForTheirWorkers) {
        ModApiTestAccess::BackgroundFrames();
    }
}
