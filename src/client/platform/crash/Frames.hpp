#pragma once

#include "client/platform/crash/CrashHandler.hpp"
#include "client/systems/diagnostics/report/CrashMarker.hpp"

#if defined(PERLIN_CRASH_SIGNALS)
#include <csignal>
#include <cstddef>
#include <cstdint>

// What the signal handler has to ask each system. Only PrepareFrames may allocate.
namespace perlin::platform {
    void PrepareFrames();

    // False for a signal that another process sent, and when the system does not tell.
    bool RaisedByThisProcess(int signal, const siginfo_t& info, const void* context);
    bool BeingDebugged();

    size_t Unwind(const void* context, uintptr_t* addresses, size_t capacity);
    void Locate(const uintptr_t* addresses, size_t count, crash::Frame* frames);

    // Asks the dynamic linker, which can hang when it is what crashed.
    struct Symbol {
        const char* name = nullptr;
        uintptr_t offset = 0;
    };
    Symbol FindSymbol(uintptr_t address);
    size_t ThreadName(char* out, size_t capacity);
}
#endif
