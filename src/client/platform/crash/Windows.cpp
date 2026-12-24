#include "client/platform/crash/CrashHandler.hpp"

#if defined(_WIN32) && !defined(PERLIN_UWP)
#include "client/systems/diagnostics/report/CrashMarker.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <DbgHelp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>
#include <thread>

namespace perlin::platform {
    namespace {
        constexpr size_t kTraceFrames = 64;
        constexpr DWORD kHeapCorruption = 0xC0000374, kStackBufferOverrun = 0xC0000409,
                        kCppException = 0xE06D7363;

        std::string runId;
        std::wstring breadcrumbPath, markerPath;
        volatile std::sig_atomic_t armed = 0;

        std::atomic_flag reported = ATOMIC_FLAG_INIT;
        std::array<DWORD64, kTraceFrames> addresses;
        std::array<crash::Frame, kTraceFrames> frames;
        size_t frameCount = 0;
        crash::FixedText text;
        DWORD tracedThread = 0, tracedCode = 0;

        const char* ExceptionName(DWORD code) {
            switch (code) {
            case EXCEPTION_ACCESS_VIOLATION:
                return "access violation";
            case EXCEPTION_STACK_OVERFLOW:
                return "stack overflow";
            case kHeapCorruption:
                return "heap corruption";
            case kStackBufferOverrun:
                return "stack buffer overrun";
            case EXCEPTION_ILLEGAL_INSTRUCTION:
                return "illegal instruction";
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
                return "division by zero";
            case EXCEPTION_BREAKPOINT:
                return "breakpoint";
            case EXCEPTION_IN_PAGE_ERROR:
                return "page read error";
            case kCppException:
                return "C++ exception";
            default:
                return "exception";
            }
        }

        std::wstring Wide(const std::string& path) {
            const int size = static_cast<int>(path.size());
            std::wstring wide(
                static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, path.data(), size, nullptr, 0)), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, path.data(), size, wide.data(), static_cast<int>(wide.size()));
            return wide;
        }

        void WriteToFile(const std::wstring& path, DWORD access, DWORD creation, std::string_view bytes) {
            const HANDLE file = CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                            creation, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                return;
            DWORD written = 0;
            WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
            FlushFileBuffers(file);
            CloseHandle(file);
        }

        // Persist the raw failure before anything that can fail in a process without stack or heap.
        void WriteBreadcrumb(const char* reason, DWORD code, const void* address) {
            SYSTEMTIME now{};
            GetSystemTime(&now);
            std::array<char, 256> line;
            const int length = std::snprintf(
                line.data(), line.size(),
                "%04u-%02u-%02uT%02u:%02u:%02uZ pid=%lu thread=%lu %s code=0x%08lx address=%p\n",
                static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth),
                static_cast<unsigned>(now.wDay), static_cast<unsigned>(now.wHour),
                static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond), GetCurrentProcessId(),
                GetCurrentThreadId(), reason, code, address);
            if (length > 0)
                WriteToFile(breadcrumbPath, FILE_APPEND_DATA, OPEN_ALWAYS,
                            {line.data(), std::min(static_cast<size_t>(length), line.size() - 1)});
        }

        DWORD64& Instruction(CONTEXT& context) {
#if defined(_M_ARM64) || defined(__aarch64__)
            return context.Pc;
#else
            return context.Rip;
#endif
        }

        bool LeaveLeaf(CONTEXT& context) {
#if defined(_M_ARM64) || defined(__aarch64__)
            const bool moved = context.Pc != context.Lr;
            context.Pc = context.Lr;
            return moved;
#else
            SIZE_T read = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(context.Rsp),
                                   &context.Rip, sizeof(context.Rip), &read))
                return false;
            context.Rsp += sizeof(context.Rip);
            return true;
#endif
        }

        void Unwind(CONTEXT context) {
            frameCount = 0;
            addresses[frameCount++] = Instruction(context);
            while (frameCount < addresses.size()) {
                DWORD64 module = 0;
                if (auto* function = RtlLookupFunctionEntry(Instruction(context), &module, nullptr)) {
                    void* handler = nullptr;
                    DWORD64 establisher = 0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, Instruction(context), function, &context,
                                     &handler, &establisher, nullptr);
                } else if (!LeaveLeaf(context)) {
                    break;
                }
                if (Instruction(context) == 0)
                    break;
                addresses[frameCount++] = Instruction(context);
            }
        }

        void Locate() {
            for (size_t i = 0; i < frameCount; ++i) {
                HMODULE module = nullptr;
                std::array<char, MAX_PATH> path{};
                const bool known =
                    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCWSTR>(addresses[i]), &module) != FALSE;
                const DWORD length =
                    known ? GetModuleFileNameA(module, path.data(), static_cast<DWORD>(path.size())) : 0;
                frames[i].SetModule(length ? std::string_view(path.data(), length) : "?");
                frames[i].offset = known ? addresses[i] - reinterpret_cast<uintptr_t>(module) : 0;
            }
        }

        void PrintText() {
            std::fwrite(text.View().data(), 1, text.View().size(), stdout);
            std::fflush(stdout);
            text.Clear();
        }

        void WriteTrace(const char* reason, DWORD code, const void* address, const CONTEXT& context,
                        DWORD thread) {
            static crash::FixedText details;
            Unwind(context);
            Locate();
            details.Clear();
            details.Put(" (code ").Hex(code).Put(", address ").Hex(reinterpret_cast<uintptr_t>(address));
            details.Put(", thread ").Number(thread).Put(")");
            crash::PutTrace(text, runId, reason, details.View(), {frames.data(), frameCount});
            PrintText();
        }

        void LeaveMarker(const char* reason) {
            if (!armed || IsDebuggerPresent())
                return;
            crash::PutMarker(text, runId, reason, {frames.data(), frameCount});
            WriteToFile(markerPath, GENERIC_WRITE, CREATE_ALWAYS, text.View());
            text.Clear();
        }

        void PrintNames() {
            const HANDLE process = GetCurrentProcess();
            SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
            SymInitialize(process, nullptr, TRUE);
            for (size_t i = 0; i < frameCount; ++i) {
                alignas(SYMBOL_INFO) std::array<char, sizeof(SYMBOL_INFO) + 256> buffer{};
                auto& symbol = *reinterpret_cast<SYMBOL_INFO*>(buffer.data());
                symbol.SizeOfStruct = sizeof(SYMBOL_INFO);
                symbol.MaxNameLen = 255;
                DWORD64 offset = 0;
                // A return address belongs to the call before it.
                const DWORD64 inside = i == 0 ? addresses[i] : addresses[i] - 1;
                if (!SymFromAddr(process, inside, &offset, &symbol))
                    continue;
                std::string name = symbol.Name;
                IMAGEHLP_LINE64 line = {};
                line.SizeOfStruct = sizeof(line);
                DWORD column = 0;
                if (SymGetLineFromAddr64(process, inside, &column, &line))
                    name += " (" + std::string(line.FileName) + ":" + std::to_string(line.LineNumber) + ")";
                crash::PutName(text, i, name, offset);
                PrintText();
            }
        }

        void ReportCrash(const char* reason, DWORD code, const void* address, const CONTEXT& context,
                         DWORD thread = GetCurrentThreadId()) {
            WriteBreadcrumb(reason, code, address);
            WriteTrace(reason, code, address, context, thread);
            LeaveMarker(reason);
            PrintNames();
        }

        [[noreturn]] void EndProcess(const char* reason) {
            if (!reported.test_and_set()) {
                CONTEXT context = {};
                RtlCaptureContext(&context);
                ReportCrash(reason, 0, nullptr, context);
            }
            std::_Exit(3);
        }

        // These may never reach the filter for unhandled exceptions, and only another thread has stack left.
        LONG WINAPI SeeException(EXCEPTION_POINTERS* info) {
            const EXCEPTION_RECORD& record = *info->ExceptionRecord;
            const DWORD code = record.ExceptionCode;
            // Windows lets nobody handle heap corruption. The others can still be handled.
            const bool ends = code == kHeapCorruption;
            if (!ends && code != EXCEPTION_STACK_OVERFLOW && code != kStackBufferOverrun)
                return EXCEPTION_CONTINUE_SEARCH;
            if (ends ? reported.test_and_set() : tracedThread != 0)
                return EXCEPTION_CONTINUE_SEARCH;
            const char* reason = ExceptionName(code);
            const DWORD thread = GetCurrentThreadId();
            std::thread([&] {
                if (ends) {
                    ReportCrash(reason, code, record.ExceptionAddress, *info->ContextRecord, thread);
                } else {
                    WriteBreadcrumb(reason, code, record.ExceptionAddress);
                    WriteTrace(reason, code, record.ExceptionAddress, *info->ContextRecord, thread);
                    PrintNames();
                }
            }).join();
            tracedCode = code;
            tracedThread = thread;
            return EXCEPTION_CONTINUE_SEARCH;
        }

        LONG WINAPI SeeUnhandledException(EXCEPTION_POINTERS* info) {
            const EXCEPTION_RECORD& record = *info->ExceptionRecord;
            const DWORD code = record.ExceptionCode;
            if (reported.test_and_set())
                return EXCEPTION_CONTINUE_SEARCH;
            if (tracedThread == GetCurrentThreadId() && tracedCode == code) {
                LeaveMarker(ExceptionName(code));
                return EXCEPTION_CONTINUE_SEARCH;
            }
            if (code == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2)
                std::printf("[crash] %s address %p\n",
                            record.ExceptionInformation[0] == 0   ? "reading"
                            : record.ExceptionInformation[0] == 1 ? "writing"
                                                                  : "executing",
                            reinterpret_cast<void*>(record.ExceptionInformation[1]));
            ReportCrash(ExceptionName(code), code, record.ExceptionAddress, *info->ContextRecord);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            return EXCEPTION_CONTINUE_SEARCH;
        }

        void OnTerminate() {
            if (const std::exception_ptr current = std::current_exception(); current && !reported.test()) {
                try {
                    std::rethrow_exception(current);
                } catch (const std::exception& error) {
                    std::printf("[crash] std::terminate: %s\n", error.what());
                } catch (...) {
                    std::printf("[crash] std::terminate: unknown exception type\n");
                }
            }
            EndProcess("std::terminate");
        }

        void OnAbort(int) {
            EndProcess("abort");
        }

#if defined(_MSC_VER)
        void OnPureCall() {
            EndProcess("pure virtual function call");
        }

        void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t) {
            EndProcess("invalid CRT parameter");
        }
#endif
    }

    void InstallCrashHandler(const std::string& dataDir, const LogOutput& log) {
        runId = log.run;
        breadcrumbPath = Wide(dataDir + "/windows-crash.log");
        markerPath = Wide(dataDir + "/" + crash::kMarkerFile);
        SetUnhandledExceptionFilter(SeeUnhandledException);
        AddVectoredExceptionHandler(0, SeeException);
        ULONG guarantee = 64 * 1024;
        SetThreadStackGuarantee(&guarantee);
        std::set_terminate(OnTerminate);
        std::signal(SIGABRT, OnAbort);
#if defined(_MSC_VER)
        _set_purecall_handler(OnPureCall);
        _set_invalid_parameter_handler(OnInvalidParameter);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    }

    void ArmCrashMarker() {
        armed = 1;
    }

    void DisarmCrashMarker() {
        armed = 0;
    }
}
#endif
