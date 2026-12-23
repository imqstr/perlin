#pragma once
#include <string>
#include <utility>

#if defined(__linux__) || defined(__ANDROID__) || defined(__APPLE__)
#include <pthread.h>
#endif

namespace perlin {
    namespace detail {
        inline thread_local std::string threadName;
    }

    inline void NameThisThread(std::string name) {
#if defined(__linux__) || defined(__ANDROID__)
        pthread_setname_np(pthread_self(), name.substr(0, 15).c_str());
#elif defined(__APPLE__)
        pthread_setname_np(name.c_str());
#endif
        detail::threadName = std::move(name);
    }

    inline const std::string& ThreadName() {
        return detail::threadName;
    }
}
