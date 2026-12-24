#include "client/platform/crash/FaultArm64.hpp"
#include "client/platform/crash/Frames.hpp"

#if defined(PERLIN_CRASH_SIGNALS) && defined(__APPLE__)
#include <algorithm>
#include <array>
#include <cstring>

#include <dlfcn.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#include <unistd.h>

namespace perlin::platform {
    namespace {
        // The dynamic linker keeps this list readable for crash reporters.
        const dyld_all_image_infos* images = nullptr;

        const _STRUCT_MCONTEXT64& Machine(const void* context) {
            return *static_cast<const ucontext_t*>(context)->uc_mcontext;
        }

        bool Allows(uintptr_t address, vm_prot_t access) {
            mach_vm_address_t start = address;
            mach_vm_size_t size = 0;
            vm_region_basic_info_data_64_t info{};
            mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
            mach_port_t object = MACH_PORT_NULL;
            if (mach_vm_region(mach_task_self(), &start, &size, VM_REGION_BASIC_INFO_64,
                               reinterpret_cast<vm_region_info_t>(&info), &count, &object) != KERN_SUCCESS)
                return false;
            return start <= address && (info.protection & access) == access;
        }

#if defined(__arm64__)
        struct Registers {
            uintptr_t instruction, frame;
        };

        Registers Interrupted(const void* context) {
            const auto& state = Machine(context).__ss;
            return {static_cast<uintptr_t>(arm_thread_state64_get_pc(state)),
                    static_cast<uintptr_t>(arm_thread_state64_get_fp(state))};
        }

        // The state can be left over from an earlier page fault, so the instruction itself must be the proof.
        bool Faulted(int signal, const void* context) {
            const auto& machine = Machine(context);
            const uint32_t kind = machine.__es.__esr >> 26;
            const auto address = static_cast<uintptr_t>(machine.__es.__far);
            const uintptr_t instruction = Interrupted(context).instruction;
            switch (signal) {
            case SIGSEGV:
            case SIGBUS:
                if (kind == arm64::kInstructionFault)
                    return address == instruction && !Allows(address, VM_PROT_EXECUTE);
                if (kind != arm64::kDataFault || !Allows(instruction, VM_PROT_READ))
                    return false;
                {
                    uint32_t code = 0;
                    std::memcpy(&code, reinterpret_cast<const void*>(instruction), sizeof(code));
                    std::array<uint64_t, 32> registers{};
                    std::copy_n(machine.__ss.__x, 29, registers.begin());
                    registers[29] = arm_thread_state64_get_fp(machine.__ss);
                    registers[30] = arm_thread_state64_get_lr(machine.__ss);
                    registers[31] = arm_thread_state64_get_sp(machine.__ss);
                    const bool writes = (machine.__es.__esr & arm64::kWriteBit) != 0;
                    return arm64::Touches(code, registers, address) &&
                           !Allows(address, writes ? VM_PROT_WRITE : VM_PROT_READ);
                }
            default:
                return arm64::EndsProgram(kind);
            }
        }
#else
        struct Registers {
            uintptr_t instruction, frame;
        };

        Registers Interrupted(const void* context) {
            const auto& state = Machine(context).__ss;
            return {static_cast<uintptr_t>(state.__rip), static_cast<uintptr_t>(state.__rbp)};
        }

        // Every way into the system sets the trap number, so it is never left over.
        bool Faulted(int signal, const void* context) {
            constexpr uint32_t divide = 0, breakpoint = 3, invalidInstruction = 6, stackFault = 12,
                               protection = 13, pageFault = 14, floatingPoint = 16, vectorMath = 19;
            const auto& exception = Machine(context).__es;
            const uint32_t trap = exception.__trapno;
            switch (signal) {
            case SIGSEGV:
            case SIGBUS:
                if (trap == pageFault) {
                    const vm_prot_t access = exception.__err & 16  ? VM_PROT_EXECUTE
                                             : exception.__err & 2 ? VM_PROT_WRITE
                                                                   : VM_PROT_READ;
                    return !Allows(static_cast<uintptr_t>(exception.__faultvaddr), access);
                }
                return trap == stackFault || trap == protection;
            case SIGILL:
                return trap == invalidInstruction;
            case SIGTRAP:
                return trap == breakpoint;
            case SIGFPE:
                return trap == divide || trap == floatingPoint || trap == vectorMath;
            default:
                return false;
            }
        }
#endif

        uint64_t TextSize(const mach_header_64& header) {
            const auto* command = reinterpret_cast<const load_command*>(&header + 1);
            for (uint32_t i = 0; i < header.ncmds; ++i) {
                if (command->cmd == LC_SEGMENT_64) {
                    const auto& segment = *reinterpret_cast<const segment_command_64*>(command);
                    if (std::strncmp(segment.segname, SEG_TEXT, sizeof(segment.segname)) == 0)
                        return segment.vmsize;
                }
                command = reinterpret_cast<const load_command*>(reinterpret_cast<const char*>(command) +
                                                                command->cmdsize);
            }
            return 0;
        }

        void LocateIn(const mach_header* image, const char* path, const uintptr_t* addresses, size_t count,
                      crash::Frame* frames) {
            const auto start = reinterpret_cast<uintptr_t>(image);
            const uint64_t size = TextSize(*reinterpret_cast<const mach_header_64*>(image));
            for (size_t i = 0; i < count; ++i) {
                if (addresses[i] < start || addresses[i] - start >= size)
                    continue;
                frames[i].SetModule(path ? path : "?");
                frames[i].offset = addresses[i] - start;
            }
        }
    }

    void PrepareFrames() {
        task_dyld_info_data_t info{};
        mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_DYLD_INFO, reinterpret_cast<task_info_t>(&info), &count) ==
            KERN_SUCCESS)
            images = reinterpret_cast<const dyld_all_image_infos*>(info.all_image_info_addr);
    }

    // For a fault, macOS fills in the same code and no process whether it is real or sent.
    bool RaisedByThisProcess(int signal, const siginfo_t& info, const void* context) {
        return signal == SIGABRT ? info.si_pid == getpid() : Faulted(signal, context);
    }

    bool BeingDebugged() {
        std::array<int, 4> name{CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
        kinfo_proc process{};
        size_t size = sizeof(process);
        return sysctl(name.data(), static_cast<u_int>(name.size()), &process, &size, nullptr, 0) == 0 &&
               (process.kp_proc.p_flag & P_TRACED) != 0;
    }

    size_t Unwind(const void* context, uintptr_t* addresses, size_t capacity) {
        auto [instruction, frame] = Interrupted(context);
        const auto top = reinterpret_cast<uintptr_t>(pthread_get_stackaddr_np(pthread_self()));
        const uintptr_t bottom = top - pthread_get_stacksize_np(pthread_self());
        constexpr uintptr_t addressBits = 0x0000'7fff'ffff'ffff;
        addresses[0] = instruction;
        size_t count = 1;
        while (count < capacity && frame >= bottom && frame + 2 * sizeof(uintptr_t) <= top &&
               frame % sizeof(uintptr_t) == 0) {
            const auto* record = reinterpret_cast<const uintptr_t*>(frame);
            const uintptr_t caller = record[1] & addressBits;
            if (caller == 0)
                break;
            addresses[count++] = caller;
            if (record[0] <= frame)
                break;
            frame = record[0];
        }
        return count;
    }

    void Locate(const uintptr_t* addresses, size_t count, crash::Frame* frames) {
        for (size_t i = 0; i < count; ++i)
            frames[i].SetModule("?");
        const dyld_image_info* list = images ? images->infoArray : nullptr;
        if (!list)
            return;
        for (uint32_t i = 0; i < images->infoArrayCount; ++i)
            LocateIn(list[i].imageLoadAddress, list[i].imageFilePath, addresses, count, frames);
        LocateIn(images->dyldImageLoadAddress, images->dyldPath, addresses, count, frames);
    }

    Symbol FindSymbol(uintptr_t address) {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<void*>(address), &info) || !info.dli_sname)
            return {};
        return {info.dli_sname, address - reinterpret_cast<uintptr_t>(info.dli_saddr)};
    }

    size_t ThreadName(char* out, size_t capacity) {
        return pthread_getname_np(pthread_self(), out, capacity) == 0 ? strnlen(out, capacity) : 0;
    }
}
#endif
