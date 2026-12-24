#pragma once
#include <cstdint>
#include <string>

namespace perlin::sysinfo {
    std::string CpuName();
    // The hardware's own model name, written the way Bedrock writes it.
    std::string DeviceModel();
    // The id Windows made for this installation, empty on other systems.
    std::string MachineId();
    // "macOS 26.6 arm64"
    std::string OsName();
    int CpuThreads();
    uint64_t TotalMemory();
    uint64_t ProcessMemory();
    uint64_t ProcessPeakMemory();
    std::string Compiler();
    std::string GpuName(unsigned vendorId, unsigned deviceId);
    std::string VendorName(unsigned vendorId);
}
