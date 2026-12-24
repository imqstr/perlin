#pragma once
#include <atomic>
#include <shared_mutex>
#include <thread>

namespace perlin {
    // A reader/writer mutex that lets a waiting writer in ahead of new readers.
    //
    // std::shared_mutex makes no fairness promise, and the pthread rwlock behind it on Linux and
    // Android prefers readers: with mesh workers and the render thread reading the level back to back,
    // a chunk or block write could wait indefinitely. Here a writer announces itself first; new readers
    // hold back until it has been through, while readers already inside finish normally.
    //
    // Mutual exclusion comes from inner alone. waitingWriters only delays new readers and publishes
    // no data, so its operations use the default ordering. It counts the writers that announced
    // themselves and have not yet acquired inner, plus a parked bit that sleeping readers set:
    // - A reader sets the parked bit with a compare-exchange against the value it observed, then
    //   sleeps only on that exact value, so a writer leaving in between makes the sleep return.
    // - The writer whose decrement leaves only the parked bit clears it and wakes every reader. A
    //   writer that arrives in between makes that exchange fail and wakes them when it leaves.
    // Without atomic wait, readers yield until no writer is announced.
    class FairSharedMutex {
    public:
        void lock() {
            waitingWriters.fetch_add(1);
            inner.lock();
#if defined(__cpp_lib_atomic_wait) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
            // Wake parked readers only on the last queued writer. A writer
            // entering between the decrement and flag clear inherits the gate.
            if (waitingWriters.fetch_sub(1) == parked + 1) {
                int expected = parked;
                if (waitingWriters.compare_exchange_strong(expected, 0))
                    waitingWriters.notify_all();
            }
#else
            waitingWriters.fetch_sub(1);
#endif
        }
        bool try_lock() {
            return inner.try_lock();
        }
        void unlock() {
            inner.unlock();
        }

        void lock_shared() {
#if defined(__cpp_lib_atomic_wait) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
            // Keep the uncontended path to a load. Yield loops compete with
            // the very mesh worker that must release the level for a writer.
            int state = waitingWriters.load();
            while (state != 0) {
                if (!(state & parked) && !waitingWriters.compare_exchange_weak(state, state | parked))
                    continue;
                waitingWriters.wait(state | parked);
                state = waitingWriters.load();
            }
#else
            while (waitingWriters.load() != 0)
                std::this_thread::yield();
#endif
            inner.lock_shared();
        }
        bool try_lock_shared() {
            if (waitingWriters.load() != 0)
                return false;
            return inner.try_lock_shared();
        }
        void unlock_shared() {
            inner.unlock_shared();
        }

    private:
        static constexpr int parked = 1 << 30;
        std::shared_mutex inner;
        std::atomic<int> waitingWriters{0};
    };
}
