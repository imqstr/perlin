#include "client/systems/mods/ModInternal.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <random>
#include <set>
#include "util/Log.hpp"
#include "util/GamePerformance.hpp"
#include <charconv>
#ifdef __APPLE__
#include <pthread.h>
#endif

namespace perlin::mods {
    using Clock = std::chrono::steady_clock;

    namespace {
        // The longest an event may hold the game. A worker that waits for a busy processor finishes
        // well before that, a callback that never returns does not.
        constexpr std::chrono::milliseconds kStalledEvent{2000};
        // Windows counts thread time in steps of about 16 ms, too coarse to judge smaller budgets.
        constexpr double kMinComputeMs = 50.0;

        // Only compiled code can be stopped by another thread.
        bool CanRunHere() {
#if defined(PERLIN_WASM3)
            return false;
#elif defined(__APPLE__)
            // A second thread has 512 KiB of stack here. The module may take 256, the calls of the game need some.
            constexpr size_t room = 384 * 1024;
            const char here = 0;
            const pthread_t self = pthread_self();
            const auto used =
                static_cast<size_t>(static_cast<const char*>(pthread_get_stackaddr_np(self)) - &here);
            return used + room <= pthread_get_stacksize_np(self);
#else
            return true;
#endif
        }

        // Raises a profiling peak. The counters publish no other data, so relaxed ordering is
        // enough; the exchange loop keeps a concurrent update or reset from being overwritten by a
        // stale maximum. A failed exchange reloads current and retries only while value is larger.
        void StoreMax(std::atomic<uint64_t>& peak, uint64_t value) {
            uint64_t current = peak.load(std::memory_order_relaxed);
            while (current < value &&
                   !peak.compare_exchange_weak(current, value, std::memory_order_relaxed)) {}
        }
    }

    bool HostBridge::Call(ModManager::Plugin& plugin, WasmInstance::HostContext& ctx, const uint64_t* a,
                          uint32_t n, uint64_t* r) {
        if (plugin.revoked) {
            ctx.error = kRevoked;
            return false;
        }
        if (!plugin.withGame && !ModManager::AwaitGame(plugin)) {
            ctx.error = kRevoked;
            return false;
        }
        if (n != 5) {
            ctx.error = "perlin.call has the wrong signature";
            return false;
        }
        const uint32_t op = static_cast<uint32_t>(a[0]);
        uint8_t* in = ctx.instance.Memory(a[1], a[2]);
        uint8_t* out = ctx.instance.Memory(a[3], a[4]);
        if (!in || !out || a[2] > 0xFFFFFFFFu || a[4] > 0xFFFFFFFFu) {
            r[0] = static_cast<uint32_t>(static_cast<int32_t>(abi::Status::BadArguments));
            return true;
        }
        const int32_t rc = plugin.owner->HostCall(plugin, op, in, static_cast<uint32_t>(a[2]), out,
                                                  static_cast<uint32_t>(a[4]));
        if (rc == INT32_MIN) {
            ctx.error = kRevoked;
            return false;
        }
        r[0] = static_cast<uint32_t>(rc);
        return true;
    }

    WasmInstance::Resolver HostBridge::Imports(ModManager::Plugin& plugin) {
        return [&plugin](const std::string& module, const std::string& name) -> WasmInstance::HostFn {
            if (module == "perlin" && name == "call")
                return [&plugin](WasmInstance::HostContext& c, const uint64_t* a, uint32_t n, uint64_t* r,
                                 uint32_t nr) {
                    if (nr != 1) {
                        c.error = "perlin.call must return i32";
                        return false;
                    }
                    return Call(plugin, c, a, n, r);
                };
            return StandardImports({}, [&plugin](const std::string& text) {
                Log("mod:" + plugin.name, "{}", text);
            })(module, name);
        };
    }

    bool HostBridge::CallEvent(ModManager::Plugin& mod, uint32_t id, const std::vector<uint8_t>& payload,
                               uint32_t& flags, std::string& error) {
        return ::perlin::mods::CallEvent(*mod.instance, mod.exports, id, payload, flags, error);
    }

    void ModManager::Revoke(Plugin& mod, const std::string& why) {
        {
            std::lock_guard gateLock(mod.gate);
            mod.revoked = true;
            if (mod.instance)
                mod.instance->Interrupt();
        }
        mod.stuck = true;
        mod.loaded = false;
        {
            std::lock_guard lock(mutex);
            mod.error = why;
            ClearRegistrations(mod);
        }
        NotifyCleanup(mod.name);
        layerVersion++;
        commandVersion++;
        Log("mods", "{}: {}", mod.name, why);
    }

    void ModManager::Spawn(Plugin& mod) {
        mod.job.kind = Plugin::Job::Kind::None;
        mod.thread = std::thread(&ModManager::Worker, this, &mod);
    }

    void ModManager::Worker(ModManager* self, Plugin* mod) {
        tlsPlugin = mod;
        for (;;) {
            std::unique_lock lock(mod->job.mutex);
            while (!mod->job.wake.wait_for(lock, kStalledEvent / 4, [&] {
                return mod->job.kind != Plugin::Job::Kind::None;
            }))
                if (mod->job.inGameSince && Clock::now() - *mod->job.inGameSince > kStalledEvent)
                    mod->instance->Interrupt();
            const Plugin::Job::Kind kind = mod->job.kind;
            mod->job.kind = Plugin::Job::Kind::None;
            if (kind == Plugin::Job::Kind::Quit)
                break;
            lock.unlock();
            if (kind == Plugin::Job::Kind::Load)
                self->WorkerLoad(*mod);
            else
                self->RunEvent(*mod);
            lock.lock();
            mod->job.done = true;
            mod->job.finished.notify_all();
        }
        self->WorkerFree(*mod);
    }

    void ModManager::WorkerFree(Plugin& mod) {
        std::unique_ptr<WasmInstance> dead;
        {
            std::lock_guard gateLock(mod.gate);
            dead = std::move(mod.instance);
        }
        dead.reset();
        mod.exports = {};
    }

    bool ModManager::AwaitGame(Plugin& mod) {
        std::unique_lock lock(mod.job.mutex);
        mod.job.prepared = true;
        mod.job.finished.notify_all();
        mod.job.wake.wait(lock, [&] {
            return mod.job.attended || mod.job.kind == Plugin::Job::Kind::Quit;
        });
        mod.withGame = mod.job.attended;
        return mod.withGame;
    }

    void ModManager::WorkerLoad(Plugin& mod) {
        mod.job.error.clear();
        mod.withGame = false;
        {
            std::lock_guard gateLock(mod.gate);
            mod.instance = std::make_unique<WasmInstance>();
            if (mod.revoked)
                mod.instance->Interrupt();
        }
        std::string error;
        if (!mod.instance->Load(mod.wasm.data(), mod.wasm.size(), HostBridge::Imports(mod), error)) {
            mod.job.error = error;
            return;
        }
        if (!mod.withGame && !AwaitGame(mod)) {
            mod.job.error = kRevoked;
            return;
        }
        mod.exports = ProbeExports(*mod.instance);
        if (!mod.exports.event) {
            mod.job.error = "not a Perlin plugin (missing perlin_event export)";
            return;
        }
        {
            std::lock_guard lock(mutex);
            mod.arch = mod.instance->Is64() ? "wasm64" : "wasm32";
        }
        mod.apiRevision = ReadApiRevision(*mod.instance);
        Log("mods", "{}: {} on {}, api revision {}", mod.name, mod.arch, WasmEngineName(), mod.apiRevision);
        if (mod.apiRevision > abi::kApiRevision)
            Log("mods",
                "{}: built for api revision {}, this game provides {}: newer operations answer UnknownOp",
                mod.name, mod.apiRevision, abi::kApiRevision);
        if (mod.exports.initialize && !mod.instance->Call("_initialize", {}, nullptr, error)) {
            mod.job.error = "_initialize: " + error;
            return;
        }
        uint32_t flags = 0;
        if (!HostBridge::CallEvent(mod, static_cast<uint32_t>(abi::Event::Load), {}, flags, error)) {
            mod.job.error = error;
            return;
        }
        if (mod.exports.subscriptions)
            mod.subs.Store(ReadSubscriptions(*mod.instance));
    }

    void ModManager::RunEvent(Plugin& mod) {
        const auto started = Clock::now();
        const double cpuStart = performance::CurrentThreadCpuMilliseconds();
        CallMod(mod);
        auto& job = mod.job;
        job.cpuMs = performance::CurrentThreadCpuMilliseconds() - cpuStart;
        job.elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        job.cpuNs = static_cast<uint64_t>((job.cpuMs > 0 ? job.cpuMs : job.elapsedMs) * 1e6);
        eventCpuNs.fetch_add(job.cpuNs, std::memory_order_relaxed);
    }

    void ModManager::CallMod(Plugin& mod) {
        mod.job.error.clear();
        mod.lastEventId.store(static_cast<uint32_t>(mod.job.event), std::memory_order_relaxed);
        uint32_t flags = 0;
        std::string error;
        if (!HostBridge::CallEvent(mod, static_cast<uint32_t>(mod.job.event), mod.job.payload, flags,
                                   error)) {
            mod.job.error = error;
            return;
        }
        mod.job.flags = flags;
        if (mod.exports.subscriptions && mod.job.event != abi::Event::Frame &&
            mod.job.event != abi::Event::Unload)
            mod.subs.Store(ReadSubscriptions(*mod.instance));
    }

    bool ModManager::Call(Plugin& mod, abi::Event event, const abi::Writer& payload, double budgetMs,
                          bool& cancelled) {
        if (!mod.loaded || mod.stuck || tlsPlugin)
            return false;
        if (!FinishAsync(mod, true))
            return false;
        const bool here = CanRunHere();
        std::unique_lock lock(mod.job.mutex);
        mod.job.event = event;
        mod.job.payload = payload.data;
        mod.job.budgetMs = budgetMs;
        mod.job.done = false;
        mod.job.flags = 0;
        bool finished = false;
        if (here) {
            mod.job.inGameSince = Clock::now();
            lock.unlock();
            tlsPlugin = &mod;
            RunEvent(mod);
            tlsPlugin = nullptr;
            lock.lock();
            mod.job.inGameSince.reset();
            mod.job.done = true;
            finished = std::chrono::duration<double, std::milli>(mod.job.elapsedMs) < kStalledEvent;
        } else {
            mod.job.kind = Plugin::Job::Kind::Event;
            mod.job.wake.notify_all();
            finished = mod.job.finished.wait_for(lock, kStalledEvent, [&] {
                return mod.job.done;
            });
        }
        if (!finished) {
            lock.unlock();
            RevokeStalled(mod);
            return false;
        }
        if (!FinishEvent(mod, lock))
            return false;
        cancelled = (mod.job.flags & abi::kEventCancel) != 0;
        return true;
    }

    void ModManager::RevokeStalled(Plugin& mod) {
        Revoke(mod, "unresponsive: " + std::string(abi::SnakeName(mod.job.event)) +
                        " did not finish within " + std::to_string(kStalledEvent.count()) +
                        " ms, the plugin was stopped");
    }

    bool ModManager::FinishEvent(Plugin& mod, std::unique_lock<std::mutex>& lock) {
        const double elapsed = mod.job.elapsedMs;
        mod.lastEventMs = elapsed;
        const auto observedNs = static_cast<uint64_t>(elapsed * 1000000.0);
        mod.observedEventNanos.fetch_add(observedNs, std::memory_order_relaxed);
        mod.observedEvents.fetch_add(1, std::memory_order_relaxed);
        StoreMax(mod.observedPeakNanos, observedNs);
        if (mod.profileEnabled.load(std::memory_order_relaxed)) {
            const auto ns = static_cast<uint64_t>(elapsed * 1000000.0);
            mod.events.fetch_add(1, std::memory_order_relaxed);
            mod.eventNanos.fetch_add(ns, std::memory_order_relaxed);
            StoreMax(mod.maxEventNanos, ns);
        }
        // Only the time spent computing counts against the plugin. The rest is spent waiting, mostly
        // for a processor that other programs keep busy.
        const double limit = std::max(mod.job.budgetMs, kMinComputeMs);
        if (mod.job.error.empty() && elapsed > limit) {
            const std::string what = std::string(abi::SnakeName(mod.job.event)) + " took " +
                                     std::to_string(std::lround(elapsed)) + " ms, " +
                                     std::to_string(std::lround(mod.job.cpuMs)) + " ms of it computing";
            if (mod.job.cpuMs > limit) {
                lock.unlock();
                Revoke(mod, "unresponsive: " + what + ", the plugin was stopped");
                return false;
            }
            if (const auto now = Clock::now(); now >= mod.nextSlowLog) {
                mod.nextSlowLog = now + std::chrono::seconds(5);
                Log("mods", "{}: {}", mod.name, what);
            }
        }
        if (!mod.job.error.empty()) {
            const std::string message = mod.job.error;
            lock.unlock();
            {
                std::lock_guard guard(mutex);
                mod.error = message;
                mod.loaded = false;
                ClearRegistrations(mod);
            }
            NotifyCleanup(mod.name);
            layerVersion++;
            commandVersion++;
            Log("mods", "{} stopped: {}", mod.name, message);
            return false;
        }
        return true;
    }

    bool ModManager::FinishAsync(Plugin& mod, bool wait) {
        auto& job = mod.job;
        std::unique_lock lock(job.mutex);
        if (!job.snapshot)
            return true;
        if (!job.done) {
            if (!wait && Clock::now() < job.deadline)
                return false;
            if (!job.finished.wait_until(lock, job.deadline, [&] {
                    return job.done;
                })) {
                lock.unlock();
                RevokeStalled(mod);
                return false;
            }
        }
        job.snapshot.reset();
        mod.predictedCostNs = std::max<uint64_t>(10000, (mod.predictedCostNs + job.cpuNs) / 2);
        return FinishEvent(mod, lock);
    }

    std::shared_ptr<const ModManager::FrameSnapshot> ModManager::CaptureFrame() {
        auto snapshot = std::make_shared<FrameSnapshot>();
        // These reads take no arguments, require no permissions and are independent of plugin identity.
        for (auto op : {abi::Op::PlayerState, abi::Op::WorldState, abi::Op::CameraState, abi::Op::Screen,
                        abi::Op::GfxDisplay}) {
            abi::Reader in(nullptr, 0);
            CallContext ctx{};
            auto& read = snapshot->reads[op];
            read.status = InvokeOp(op, ctx, in, read.data);
        }
        return snapshot;
    }

    void ModManager::DispatchFrame(const std::vector<Plugin*>& plugins, const abi::Writer& payload,
                                   double budgetMs) {
        if (plugins.empty())
            return;
        static const int64_t budgetNs = []() -> int64_t {
            int us = 2000;
            if (const char* value = std::getenv("PERLIN_MOD_FRAME_BUDGET_US")) {
                const auto end = value + std::strlen(value);
                const auto parsed = std::from_chars(value, end, us);
                if (parsed.ec != std::errc{} || parsed.ptr != end || us < 100 || us > 50000)
                    us = 2000;
            }
            return int64_t(us) * 1000;
        }();
        // Synchronous hooks keep their ordering and cancellation contract. Their CPU time and any
        // asynchronous overruns reduce the next frame allowance, with bounded catch-up.
        const auto used = static_cast<int64_t>(eventCpuNs.exchange(0, std::memory_order_relaxed));
        frameDebtNs = std::clamp<int64_t>(frameDebtNs + used - budgetNs, 0, 8 * budgetNs);
        const auto now = Clock::now();
        const auto deadline = now + std::chrono::nanoseconds(budgetNs - frameDebtNs);
        auto available = budgetNs - frameDebtNs;
        const auto first = frameCursor % plugins.size();
        frameCursor = 0;
        bool exhausted = false;
        std::shared_ptr<const FrameSnapshot> snapshot;
        float dt = 0;
        if (payload.Size() >= sizeof(dt))
            std::memcpy(&dt, payload.Data(), sizeof(dt));
        for (size_t i = 0; i < plugins.size(); ++i) {
            const size_t index = (first + i) % plugins.size();
            auto& mod = *plugins[index];
            const bool frame = mod.subs.Has(abi::Event::Frame);
            if (frame)
                mod.frameDtAccum += dt;
            // Always harvest completed work and enforce timeouts even after the budget expires.
            if (!FinishAsync(mod, false))
                continue;
            const bool due = frame && (mod.meta.frameRate <= 0 ||
                                       std::chrono::duration<double>(now - mod.lastFrameAt).count() >=
                                           0.95 / mod.meta.frameRate);
            auto& job = mod.job;
            // No guest callback is running here. Only this plugin's worker submits tasks.
            const bool task = !job.tasks.empty() && (!due || !mod.lastWasTask);
            if (!task && !due)
                continue;
            if (exhausted)
                continue;
            if (available <= 0 || Clock::now() >= deadline) {
                exhausted = true;
                frameCursor = index;
                continue;
            }
            mod.lastWasTask = task;
            abi::Writer data;
            if (task) {
                data.write(job.tasks.front());
                job.tasks.pop_front();
            } else {
                mod.lastFrameAt = now;
                data = payload;
                if (data.Size() >= sizeof(float))
                    std::memcpy(data.data.data(), &mod.frameDtAccum, sizeof(float));
                mod.frameDtAccum = 0;
            }
            if (!task && !mod.asyncFrames) {
                bool ignored = false;
                if (Call(mod, abi::Event::Frame, data, budgetMs, ignored))
                    available -= static_cast<int64_t>(job.cpuNs);
                continue;
            }
            if (!snapshot)
                snapshot = CaptureFrame();
            available -= static_cast<int64_t>(mod.predictedCostNs);
            {
                std::lock_guard lock(job.mutex);
                job.snapshot = snapshot;
                job.event = task ? abi::Event::AsyncTask : abi::Event::Frame;
                job.payload = std::move(data.data);
                job.budgetMs = budgetMs;
                job.deadline = Clock::now() + kStalledEvent;
                job.done = false;
                job.flags = 0;
                job.kind = Plugin::Job::Kind::Event;
            }
            job.wake.notify_one();
        }
    }

    bool ModManager::WantsEvent(abi::Event event) const {
        std::lock_guard lock(mutex);
        return std::ranges::any_of(mods, [event](const auto& mod) {
            return mod->loaded && !mod->stuck && mod->subs.Has(event);
        });
    }

    bool ModManager::Dispatch(abi::Event event, const abi::Writer& payload, double budgetMs) {
        if (tlsPlugin)
            return false;
        std::vector<Plugin*> list;
        {
            std::lock_guard lock(mutex);
            for (const auto& mod : mods)
                if (mod->loaded && !mod->stuck)
                    list.push_back(mod.get());
        }
        std::ranges::stable_sort(list, [](const Plugin* a, const Plugin* b) {
            return a->meta.priority > b->meta.priority;
        });
        if (event == abi::Event::Frame) {
            DispatchFrame(list, payload, budgetMs);
            return false;
        }
        bool cancelled = false;
        for (Plugin* mod : list) {
            if (!mod->subs.Has(event))
                continue;
            bool c = false;
            if (Call(*mod, event, payload, budgetMs, c) && c &&
                (event != abi::Event::MouseButton ||
                 (mod->permissions & static_cast<uint32_t>(abi::Permission::Control))))
                cancelled = true;
        }
        return cancelled;
    }

    bool ModManager::DispatchToCancellable(const std::string& plugin, abi::Event event,
                                           const abi::Writer& payload, double budgetMs) {
        if (tlsPlugin)
            return false;
        Plugin* mod = Find(plugin);
        if (!mod || !mod->subs.Has(event))
            return false;
        bool cancel = false;
        return Call(*mod, event, payload, budgetMs, cancel) && cancel;
    }

    void ModManager::DispatchTo(const std::string& plugin, abi::Event event, const abi::Writer& payload,
                                double budgetMs) {
        if (tlsPlugin)
            return;
        Plugin* mod = Find(plugin);
        if (!mod)
            return;
        bool c = false;
        Call(*mod, event, payload, budgetMs, c);
    }
}
