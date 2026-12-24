#pragma once
#include "util/ThreadPool.hpp"

namespace perlin {
    // Background workers run below normal priority so that they never slow a frame down. On a busy
    // machine that also means they barely run. A job the player is waiting for holds one of these to
    // run at normal priority, then hands the worker back to the background.
    //
    // Use it only on a thread that called LowerThreadPriority. Linux and Android usually refuse to
    // raise a thread again; the job then simply keeps its background priority.
    class NormalPriorityScope {
    public:
        explicit NormalPriorityScope(bool wanted) : raised(wanted && Raise()) {}
        ~NormalPriorityScope() {
            if (raised)
                LowerThreadPriority();
        }
        NormalPriorityScope(const NormalPriorityScope&) = delete;
        NormalPriorityScope& operator=(const NormalPriorityScope&) = delete;

    private:
        static bool Raise() {
#if defined(_WIN32)
            return SetThreadPriority(GetCurrentThread(), 0) != 0;
#elif defined(__linux__) || defined(__ANDROID__)
            return setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 0) == 0;
#elif defined(__APPLE__)
            return pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0) == 0;
#else
            return false;
#endif
        }

        bool raised;
    };
}
