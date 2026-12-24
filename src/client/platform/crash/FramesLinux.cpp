#include "client/platform/crash/Frames.hpp"
#include "client/platform/crash/ProcMaps.hpp"

#if defined(__GLIBC__) || defined(__ANDROID__)
#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <unwind.h>
#else
#include <execinfo.h>
#endif

namespace perlin::platform {
    namespace {
        constexpr size_t kStackDepth = 128;

        uintptr_t InterruptedAddress(const void* context) {
            const auto& machine = static_cast<const ucontext_t*>(context)->uc_mcontext;
#if defined(__x86_64__)
            return static_cast<uintptr_t>(machine.gregs[REG_RIP]);
#elif defined(__i386__)
            return static_cast<uintptr_t>(machine.gregs[REG_EIP]);
#elif defined(__aarch64__)
            return static_cast<uintptr_t>(machine.pc);
#elif defined(__arm__)
            return static_cast<uintptr_t>(machine.arm_pc);
#else
#error "Tell where this processor keeps the interrupted instruction."
#endif
        }

#if defined(__ANDROID__)
        struct Walk {
            void** addresses;
            size_t count, capacity;
        };

        _Unwind_Reason_Code StoreFrame(_Unwind_Context* context, void* argument) {
            auto& walk = *static_cast<Walk*>(argument);
            if (walk.count == walk.capacity)
                return _URC_END_OF_STACK;
            if (const uintptr_t address = _Unwind_GetIP(context))
                walk.addresses[walk.count++] = reinterpret_cast<void*>(address);
            return _URC_NO_REASON;
        }

        size_t WalkStack(void** addresses, size_t capacity) {
            Walk walk{addresses, 0, capacity};
            _Unwind_Backtrace(StoreFrame, &walk);
            return walk.count;
        }
#else
        size_t WalkStack(void** addresses, size_t capacity) {
            return static_cast<size_t>(std::max(0, backtrace(addresses, static_cast<int>(capacity))));
        }
#endif

        template <class Visit> void ForEachMapping(Visit visit) {
            static std::array<char, 8192> buffer;
            const int file = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
            if (file < 0)
                return;
            size_t kept = 0;
            for (;;) {
                const ssize_t got = read(file, buffer.data() + kept, buffer.size() - kept);
                if (got <= 0)
                    break;
                std::string_view text(buffer.data(), kept + static_cast<size_t>(got));
                for (size_t end = text.find('\n'); end != std::string_view::npos; end = text.find('\n')) {
                    if (const auto mapping = proc::ReadMapping(text.substr(0, end)))
                        visit(*mapping);
                    text.remove_prefix(end + 1);
                }
                kept = text.size() < buffer.size() ? text.size() : 0;
                std::memmove(buffer.data(), text.data(), kept);
            }
            close(file);
        }
    }

    bool RaisedByThisProcess(int, const siginfo_t& info, const void*) {
        switch (info.si_code) {
        case SI_USER:
        case SI_QUEUE:
        case SI_TKILL:
            return info.si_pid == getpid();
        default:
            // Only the kernel can use the positive codes.
            return info.si_code > 0;
        }
    }

    bool BeingDebugged() {
        std::array<char, 4096> status;
        const int file = open("/proc/self/status", O_RDONLY | O_CLOEXEC);
        if (file < 0)
            return false;
        const ssize_t got = read(file, status.data(), status.size());
        close(file);
        return got > 0 && proc::HasTracer({status.data(), static_cast<size_t>(got)});
    }

    size_t Unwind(const void* context, uintptr_t* addresses, size_t capacity) {
        static std::array<void*, kStackDepth> stack;
        const uintptr_t interrupted = InterruptedAddress(context);
        const auto end = stack.begin() + static_cast<std::ptrdiff_t>(WalkStack(stack.data(), stack.size()));
        auto next = std::find(stack.begin(), end, reinterpret_cast<void*>(interrupted));
        if (next != end)
            ++next;
        addresses[0] = interrupted;
        size_t count = 1;
        for (; next != end && count < capacity; ++next)
            addresses[count++] = reinterpret_cast<uintptr_t>(*next);
        return count;
    }

    void Locate(const uintptr_t* addresses, size_t count, crash::Frame* frames) {
        for (size_t i = 0; i < count; ++i)
            frames[i].SetModule("?");
        proc::ModuleStart module;
        ForEachMapping([&](const proc::Mapping& mapping) {
            module.Follow(mapping);
            for (size_t i = 0; i < count; ++i) {
                if (addresses[i] < mapping.start || addresses[i] >= mapping.end || mapping.path.empty())
                    continue;
                frames[i].SetModule(mapping.path);
                // Several libraries can lie in one package, so only the place in the file is certain.
                frames[i].offset = mapping.path.ends_with(".apk")
                                       ? addresses[i] - mapping.start + mapping.offset
                                       : addresses[i] - module.start;
            }
        });
    }

    size_t ThreadName(char* out, size_t capacity) {
        std::array<char, 16> name{};
        prctl(PR_GET_NAME, name.data(), 0, 0, 0);
        const size_t length = std::min(strnlen(name.data(), name.size()), capacity);
        std::copy_n(name.data(), length, out);
        return length;
    }

#if defined(__ANDROID__)
    void PrepareFrames() {
        // The first use of the unwinder allocates.
        std::array<void*, 4> warm;
        WalkStack(warm.data(), warm.size());
    }

    Symbol FindSymbol(uintptr_t address) {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<void*>(address), &info) || !info.dli_sname)
            return {};
        return {info.dli_sname, address - reinterpret_cast<uintptr_t>(info.dli_saddr)};
    }
#endif
}
#endif
