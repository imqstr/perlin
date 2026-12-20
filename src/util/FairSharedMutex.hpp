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
    class FairSharedMutex {
    public:
        void lock() {
            waitingWriters.fetch_add(1, std::memory_order_acq_rel);
            inner.lock();
#if defined(__cpp_lib_atomic_wait) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
            // Wake parked readers only on the last queued writer. A writer
            // entering between the decrement and flag clear inherits the gate.
            if (waitingWriters.fetch_sub(1, std::memory_order_acq_rel) == parked + 1) {
                int expected = parked;
                if (waitingWriters.compare_exchange_strong(expected, 0, std::memory_order_acq_rel))
                    waitingWriters.notify_all();
            }
#else
            waitingWriters.fetch_sub(1, std::memory_order_acq_rel);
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
            int state = waitingWriters.load(std::memory_order_acquire);
            while (state != 0) {
                if (!(state & parked) &&
                    !waitingWriters.compare_exchange_weak(state, state | parked, std::memory_order_acq_rel))
                    continue;
                waitingWriters.wait(state | parked, std::memory_order_acquire);
                state = waitingWriters.load(std::memory_order_acquire);
            }
#else
            while (waitingWriters.load(std::memory_order_acquire) != 0)
                std::this_thread::yield();
#endif
            inner.lock_shared();
        }
        bool try_lock_shared() {
            if (waitingWriters.load(std::memory_order_acquire) != 0)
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
