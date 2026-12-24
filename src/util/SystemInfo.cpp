#include "util/SystemInfo.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define PSAPI_VERSION 2
#include <windows.h>
#ifdef PERLIN_UWP
#include "util/UwpApartment.hpp"
#include <winrt/Windows.Security.ExchangeActiveSyncProvisioning.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.System.Profile.h>
#include <atomic>
#else
#include <psapi.h>
#endif
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#elif defined(__ANDROID__)
#include <sys/system_properties.h>
#elif defined(__FreeBSD__)
#include <sys/sysctl.h>
#include <sys/types.h>
#elif defined(__OpenBSD__) || defined(__NetBSD__)
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <sys/utsname.h>
#endif

namespace perlin::sysinfo {
    namespace {
        [[maybe_unused]] std::string CollapseSpaces(std::string_view text) {
            const std::string s = str::Trim(text);
            std::string out;
            for (char c : s) {
                if (c == ' ' && !out.empty() && out.back() == ' ')
                    continue;
                out += c;
            }
            return out;
        }

#if defined(__linux__)
        uint64_t StatusKb(const char* key) {
            std::ifstream f("/proc/self/status");
            std::string line;
            const std::string k = std::string(key) + ":";
            while (std::getline(f, line))
                if (line.starts_with(k))
                    return std::strtoull(line.c_str() + k.size(), nullptr, 10);
            return 0;
        }
#endif

#if defined(__ANDROID__)
        std::string AndroidProperty(const char* name) {
            char value[PROP_VALUE_MAX] = {};
            return __system_property_get(name, value) > 0 ? std::string(value) : std::string();
        }
#elif defined(__linux__)
        std::string FirmwareText(const char* path) {
            std::ifstream f(path);
            std::string line;
            std::getline(f, line, '\0');
            return CollapseSpaces(line);
        }
#elif defined(_WIN32) && !defined(PERLIN_UWP)
        std::string RegistryText(const char* key, const char* name) {
            char buffer[256] = {};
            DWORD size = sizeof(buffer);
            if (RegGetValueA(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, buffer, &size) !=
                ERROR_SUCCESS)
                return {};
            return buffer;
        }

        std::string FirmwareText(const char* name) {
            return CollapseSpaces(RegistryText("HARDWARE\\DESCRIPTION\\System\\BIOS", name));
        }

        const char* DeviceForm() {
            using FamilyInfo = void(NTAPI*)(ULONGLONG*, DWORD*, DWORD*);
            const auto familyInfo = reinterpret_cast<FamilyInfo>(reinterpret_cast<void*>(
                GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetDeviceFamilyInfoEnum")));
            DWORD form = 0;
            if (familyInfo)
                familyInfo(nullptr, nullptr, &form);
            switch (form) {
            case 2:
                return "Tablet";
            case 3:
                return "Desktop";
            case 4:
                return "Notebook";
            case 5:
                return "Convertible";
            case 6:
                return "Detachable";
            case 7:
                return "All-in-One";
            case 46:
                return "Gaming Handheld";
            default:
                return "Unknown";
            }
        }
#endif
    }

    std::string DeviceModel() {
        std::string model;
#if defined(__ANDROID__)
        const std::string maker = AndroidProperty("ro.product.manufacturer");
        model = AndroidProperty("ro.product.model");
        if (!model.starts_with(maker))
            model = str::Upper(maker) + " " + model;
#elif defined(__linux__)
        model = str::Trim(FirmwareText("/sys/class/dmi/id/product_name") + " " +
                          FirmwareText("/sys/class/dmi/id/sys_vendor"));
        if (model.empty())
            model = FirmwareText("/proc/device-tree/model");
#elif defined(PERLIN_UWP)
        uwp::EnsureApartment();
        try {
            const winrt::Windows::Security::ExchangeActiveSyncProvisioning::EasClientDeviceInformation info;
            model = winrt::to_string(info.SystemProductName() + L" " + info.SystemManufacturer() + L" (" +
                                     winrt::Windows::System::Profile::AnalyticsInfo::DeviceForm() + L")");
        } catch (...) {}
#elif defined(_WIN32)
        // The Windows client joins the model, the maker and the form of the machine.
        model = str::Trim(FirmwareText("SystemProductName") + " " + FirmwareText("SystemManufacturer")) +
                " (" + DeviceForm() + ")";
#elif defined(__APPLE__)
        char buffer[256] = {};
        size_t size = sizeof(buffer);
        if (sysctlbyname(TARGET_OS_IPHONE ? "hw.machine" : "hw.model", buffer, &size, nullptr, 0) == 0)
            model = buffer;
#elif defined(__EMSCRIPTEN__)
        model = "Web browser";
#endif
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
        utsname system{};
        if (model.empty() && uname(&system) >= 0)
            model = std::string(system.sysname) + " " + system.machine;
#endif
        return model;
    }

    std::string MachineId() {
#if defined(_WIN32) && !defined(PERLIN_UWP)
        return RegistryText("SOFTWARE\\Microsoft\\Cryptography", "MachineGuid");
#else
        return {};
#endif
    }

    std::string OsName() {
        constexpr const char* architecture =
#if defined(__aarch64__) || defined(_M_ARM64)
            "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
            "x64";
#elif defined(__arm__)
            "arm32";
#elif defined(__EMSCRIPTEN__)
            "wasm";
#else
            "unknown architecture";
#endif
        std::string name;
#if defined(__EMSCRIPTEN__)
        name = "Web browser";
#elif defined(PERLIN_UWP)
        uwp::EnsureApartment();
        try {
            const auto version = winrt::Windows::System::Profile::AnalyticsInfo::VersionInfo();
            const uint64_t number = std::stoull(winrt::to_string(version.DeviceFamilyVersion()));
            name =
                winrt::to_string(version.DeviceFamily()) + " 10.0." + std::to_string((number >> 16) & 0xffff);
        } catch (...) {
            name = "Windows (UWP)";
        }
#elif defined(_WIN32)
        using GetVersionFunction = LONG(WINAPI*)(OSVERSIONINFOW*);
        const auto getVersion = reinterpret_cast<GetVersionFunction>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion")));
        OSVERSIONINFOW version{};
        version.dwOSVersionInfoSize = sizeof(version);
        name = "Windows";
        if (getVersion && getVersion(&version) == 0) {
            constexpr DWORD firstBuildOf11 = 22000;
            name += version.dwBuildNumber >= firstBuildOf11 ? " 11"
                                                            : " " + std::to_string(version.dwMajorVersion);
            name += " (" + std::to_string(version.dwBuildNumber) + ")";
        }
#elif defined(__ANDROID__)
        name = "Android " + AndroidProperty("ro.build.version.release");
#elif defined(__APPLE__)
        char version[64] = {};
        size_t size = sizeof(version);
        sysctlbyname("kern.osproductversion", version, &size, nullptr, 0);
        name = std::string(TARGET_OS_IPHONE ? "iOS " : "macOS ") + version;
#else
        utsname system{};
        if (uname(&system) >= 0)
            name = std::string(system.sysname) + " " + system.release;
#if defined(__linux__)
        std::ifstream release("/etc/os-release");
        for (std::string line; std::getline(release, line);)
            if (line.starts_with("PRETTY_NAME="))
                name = str::ReplaceAll(line.substr(12), "\"", "") + ", " + name;
#endif
#endif
        return name + " " + architecture;
    }

    int CpuThreads() {
        return static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    }

    std::string CpuName() {
#if defined(__linux__)
        std::ifstream f("/proc/cpuinfo");
        std::string line;
        while (std::getline(f, line)) {
            if (line.starts_with("model name") || line.starts_with("Hardware")) {
                const size_t colon = line.find(':');
                if (colon != std::string::npos)
                    return CollapseSpaces(line.substr(colon + 1));
            }
        }
        return {};
#elif defined(_WIN32) && !defined(PERLIN_UWP)
        return CollapseSpaces(
            RegistryText("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString"));
#elif defined(__APPLE__)
        char buffer[256] = {};
        size_t size = sizeof(buffer);
        if (sysctlbyname("machdep.cpu.brand_string", buffer, &size, nullptr, 0) == 0)
            return CollapseSpaces(buffer);
        return {};
#elif defined(__FreeBSD__)
        char buffer[256] = {};
        size_t size = sizeof(buffer);
        if (sysctlbyname("hw.model", buffer, &size, nullptr, 0) == 0)
            return CollapseSpaces(buffer);
        return {};
#elif defined(__NetBSD__) || defined(__OpenBSD__)
        char buffer[256] = {};
        size_t size = sizeof(buffer) - 1;
        int mib[] = {CTL_HW, HW_MODEL};
        if (sysctl(mib, 2, buffer, &size, nullptr, 0) == 0)
            return CollapseSpaces(buffer);
        return {};
#else
        return {};
#endif
    }

    uint64_t TotalMemory() {
#if defined(__linux__)
        return [] {
            std::ifstream f("/proc/meminfo");
            std::string key;
            uint64_t kb = 0;
            while (f >> key >> kb) {
                if (key == "MemTotal:")
                    return kb * 1024;
                f.ignore(256, '\n');
            }
            return uint64_t{0};
        }();
#elif defined(PERLIN_UWP)
        uwp::EnsureApartment();
        try {
            return winrt::Windows::System::MemoryManager::AppMemoryUsageLimit();
        } catch (...) {
            return 0;
        }
#elif defined(_WIN32)
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        return GlobalMemoryStatusEx(&m) ? m.ullTotalPhys : 0;
#elif defined(__APPLE__)
        uint64_t mem = 0;
        size_t size = sizeof(mem);
        return sysctlbyname("hw.memsize", &mem, &size, nullptr, 0) == 0 ? mem : 0;
#elif defined(__FreeBSD__)
        unsigned long mem = 0;
        size_t size = sizeof(mem);
        return sysctlbyname("hw.physmem", &mem, &size, nullptr, 0) == 0 ? mem : 0;
#elif defined(__OpenBSD__) || defined(__NetBSD__)
        uint64_t mem = 0;
        size_t size = sizeof(mem);
        int mib[] = {CTL_HW, HW_PHYSMEM64};
        return sysctl(mib, 2, &mem, &size, nullptr, 0) == 0 && size == sizeof(mem) ? mem : 0;
#else
        return 0;
#endif
    }

    uint64_t ProcessMemory() {
#if defined(__linux__)
        return StatusKb("VmRSS") * 1024;
#elif defined(PERLIN_UWP)
        uwp::EnsureApartment();
        try {
            return winrt::Windows::System::MemoryManager::AppMemoryUsage();
        } catch (...) {
            return 0;
        }
#elif defined(_WIN32)
        PROCESS_MEMORY_COUNTERS c{};
        return K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof(c)) ? c.WorkingSetSize : 0;
#elif defined(__APPLE__)
        mach_task_basic_info info{};
        mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info),
                         &count) == KERN_SUCCESS
                   ? info.resident_size
                   : 0;
#elif defined(__OpenBSD__) || defined(__NetBSD__)
        // BSD RSS counters are in pages, not bytes.
#if defined(__OpenBSD__)
        struct kinfo_proc info{};
        int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid(), sizeof(info), 1};
#else
        struct kinfo_proc2 info{};
        int mib[] = {CTL_KERN, KERN_PROC2, KERN_PROC_PID, getpid(), sizeof(info), 1};
#endif
        size_t size = sizeof(info);
        const long page = sysconf(_SC_PAGESIZE);
        if (page <= 0 || sysctl(mib, sizeof(mib) / sizeof(mib[0]), &info, &size, nullptr, 0) != 0 ||
            size != sizeof(info))
            return 0;
        return info.p_vm_rssize > 0 ? uint64_t(info.p_vm_rssize) * uint64_t(page) : 0;
#else
        return 0;
#endif
    }

    uint64_t ProcessPeakMemory() {
#if defined(__linux__)
        return StatusKb("VmHWM") * 1024;
#elif defined(PERLIN_UWP)
        static std::atomic<uint64_t> peak{0};
        const uint64_t current = ProcessMemory();
        uint64_t old = peak.load(std::memory_order_relaxed);
        while (old < current && !peak.compare_exchange_weak(old, current, std::memory_order_relaxed)) {}
        return std::max(old, current);
#elif defined(_WIN32)
        PROCESS_MEMORY_COUNTERS c{};
        return K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof(c)) ? c.PeakWorkingSetSize : 0;
#elif defined(__APPLE__)
        mach_task_basic_info info{};
        mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info),
                         &count) == KERN_SUCCESS
                   ? info.resident_size_max
                   : 0;
#elif defined(__OpenBSD__) || defined(__NetBSD__)
        struct rusage usage{};
        return getrusage(RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0 ? uint64_t(usage.ru_maxrss) * 1024
                                                                          : 0;
#else
        return 0;
#endif
    }

    std::string Compiler() {
#if defined(__clang__)
        return "Clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) + "." +
               std::to_string(__clang_patchlevel__);
#elif defined(__GNUC__)
        return "GCC " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__) + "." +
               std::to_string(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
        return "MSVC " + std::to_string(_MSC_VER / 100) + "." + std::to_string(_MSC_VER % 100);
#else
        return "C++";
#endif
    }

    std::string VendorName(unsigned id) {
        switch (id) {
        case 0x10DE:
            return "NVIDIA Corporation";
        case 0x1002:
        case 0x1022:
            return "Advanced Micro Devices, Inc.";
        case 0x8086:
            return "Intel";
        case 0x106B:
            return "Apple";
        case 0x13B5:
            return "ARM";
        case 0x5143:
            return "Qualcomm";
        case 0x1414:
            return "Microsoft";
        case 0x10005:
            return "Mesa";
        default:
            return {};
        }
    }

    std::string GpuName(unsigned vendorId, unsigned deviceId) {
#if defined(_WIN32) && !defined(PERLIN_UWP)
        char want[32];
        std::snprintf(want, sizeof(want), "VEN_%04X&DEV_%04X", vendorId, deviceId);
        HKEY key = nullptr;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                          "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}",
                          0, KEY_READ, &key) != ERROR_SUCCESS)
            return {};
        std::string found;
        for (DWORD i = 0; found.empty(); i++) {
            char name[64];
            DWORD len = sizeof(name);
            if (RegEnumKeyExA(key, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            char id[512] = {};
            DWORD size = sizeof(id);
            std::string sub = std::string(name);
            if (RegGetValueA(key, sub.c_str(), "MatchingDeviceId", RRF_RT_REG_SZ, nullptr, id, &size) !=
                ERROR_SUCCESS)
                continue;
            std::string upper = id;
            for (char& c : upper)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (!upper.contains(want))
                continue;
            char desc[256] = {};
            size = sizeof(desc);
            if (RegGetValueA(key, sub.c_str(), "DriverDesc", RRF_RT_REG_SZ, nullptr, desc, &size) ==
                ERROR_SUCCESS)
                found = CollapseSpaces(desc);
        }
        RegCloseKey(key);
        return found;
#elif defined(__linux__)
        char vendor[8], device[8];
        std::snprintf(vendor, sizeof(vendor), "%04x", vendorId);
        std::snprintf(device, sizeof(device), "%04x", deviceId);
        for (const char* path :
             {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids"}) {
            std::ifstream f(path);
            if (!f.good())
                continue;
            std::string line;
            bool inVendor = false;
            while (std::getline(f, line)) {
                if (line.empty() || line[0] == '#')
                    continue;
                if (line[0] != '\t') {
                    inVendor = line.compare(0, 4, vendor) == 0;
                    continue;
                }
                if (inVendor && line.size() > 6 && line[1] != '\t' && line.compare(1, 4, device) == 0) {
                    std::string name = CollapseSpaces(line.substr(5));
                    const size_t open = name.find('[');
                    const size_t close = name.rfind(']');
                    if (open != std::string::npos && close != std::string::npos && close > open)
                        name = name.substr(open + 1, close - open - 1);
                    return name;
                }
            }
        }
        return {};
#elif defined(__APPLE__)
        if (vendorId == 0x106B) {
            std::string cpu = CpuName();
            if (cpu.starts_with("Apple"))
                return cpu;
        }
        return {};
#else
        return {};
#endif
    }
}
