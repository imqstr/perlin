#include "client/platform/crash/Frames.hpp"

#if defined(__GLIBC__)
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <thread>
#include <vector>

#include <dlfcn.h>
#include <elf.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

// The dynamic linker only knows exported names. The program's own table has all of them.
namespace perlin::platform {
    namespace {
        struct ProgramSymbol {
            uintptr_t address, size;
            const char* name;
        };
        std::atomic<std::vector<ProgramSymbol>*> programSymbols{nullptr};
        uintptr_t programStart = 0;

        std::span<const uint8_t> MapProgram() {
            const int file = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
            if (file < 0)
                return {};
            struct stat info{};
            void* map = MAP_FAILED;
            if (fstat(file, &info) == 0 && info.st_size > 0)
                map = mmap(nullptr, static_cast<size_t>(info.st_size), PROT_READ, MAP_PRIVATE, file, 0);
            close(file);
            if (map == MAP_FAILED)
                return {};
            return {static_cast<const uint8_t*>(map), static_cast<size_t>(info.st_size)};
        }

        std::vector<ProgramSymbol> ReadSymbols(std::span<const uint8_t> program) {
            std::vector<ProgramSymbol> symbols;
            if (program.size() < sizeof(Elf64_Ehdr))
                return symbols;
            const auto& header = *reinterpret_cast<const Elf64_Ehdr*>(program.data());
            const size_t sectionBytes = static_cast<size_t>(header.e_shnum) * sizeof(Elf64_Shdr);
            if (std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 || header.e_ident[EI_CLASS] != ELFCLASS64 ||
                header.e_shoff == 0 || header.e_shoff + sectionBytes > program.size())
                return symbols;
            const std::span sections(reinterpret_cast<const Elf64_Shdr*>(program.data() + header.e_shoff),
                                     header.e_shnum);
            for (const Elf64_Shdr& section : sections) {
                if (section.sh_type != SHT_SYMTAB || section.sh_link >= sections.size())
                    continue;
                const Elf64_Shdr& names = sections[section.sh_link];
                if (section.sh_offset + section.sh_size > program.size() ||
                    names.sh_offset + names.sh_size > program.size())
                    continue;
                const std::span entries(
                    reinterpret_cast<const Elf64_Sym*>(program.data() + section.sh_offset),
                    section.sh_size / sizeof(Elf64_Sym));
                const auto* text = reinterpret_cast<const char*>(program.data() + names.sh_offset);
                for (const Elf64_Sym& entry : entries)
                    if (ELF64_ST_TYPE(entry.st_info) == STT_FUNC && entry.st_value != 0 &&
                        entry.st_name < names.sh_size)
                        symbols.push_back({static_cast<uintptr_t>(entry.st_value),
                                           static_cast<uintptr_t>(entry.st_size), text + entry.st_name});
            }
            std::ranges::sort(symbols, {}, &ProgramSymbol::address);
            return symbols;
        }

        void LoadProgramSymbols() {
            const std::span<const uint8_t> program = MapProgram();
            auto symbols = std::make_unique<std::vector<ProgramSymbol>>(ReadSymbols(program));
            if (!symbols->empty())
                programSymbols.store(symbols.release());
            else if (!program.empty())
                munmap(const_cast<uint8_t*>(program.data()), program.size());
        }

        Symbol FindProgramSymbol(uintptr_t address) {
            const std::vector<ProgramSymbol>* symbols = programSymbols.load();
            if (!symbols || address < programStart)
                return {};
            const uintptr_t offset = address - programStart;
            const auto next = std::ranges::upper_bound(*symbols, offset, {}, &ProgramSymbol::address);
            if (next == symbols->begin())
                return {};
            const ProgramSymbol& symbol = *std::prev(next);
            if (offset >= symbol.address + symbol.size)
                return {};
            return {symbol.name, offset - symbol.address};
        }
    }

    void PrepareFrames() {
        // The first use of the unwinder allocates.
        std::array<void*, 4> warm;
        backtrace(warm.data(), static_cast<int>(warm.size()));
        Dl_info program{};
        if (!dladdr(reinterpret_cast<void*>(&LoadProgramSymbols), &program))
            return;
        programStart = reinterpret_cast<uintptr_t>(program.dli_fbase);
        std::thread(LoadProgramSymbols).detach();
    }

    Symbol FindSymbol(uintptr_t address) {
        if (const Symbol symbol = FindProgramSymbol(address); symbol.name)
            return symbol;
        Dl_info info{};
        if (!dladdr(reinterpret_cast<void*>(address), &info) || !info.dli_sname)
            return {};
        return {info.dli_sname, address - reinterpret_cast<uintptr_t>(info.dli_saddr)};
    }
}
#endif
