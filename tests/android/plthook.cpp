// Android 0.106.0 (items 340, 342): the call tables of the app's libraries (tests/android/plthook.h).
#include "plthook.h"

#include <elf.h>
#include <link.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

namespace plthook {
namespace {

struct Job {
    const Hook *hooks;
    int count;
    int done;
};

const void *hookFor(const Job &j, const char *name)
{
    for (int i = 0; i < j.count; ++i)
        if (strcmp(j.hooks[i].name, name) == 0)
            return j.hooks[i].function;
    return nullptr;
}

bool callEntry(unsigned type)
{
#if defined(__x86_64__)
    return type == R_X86_64_JUMP_SLOT || type == R_X86_64_GLOB_DAT;
#elif defined(__aarch64__)
    return type == R_AARCH64_JUMP_SLOT || type == R_AARCH64_GLOB_DAT;
#else
    (void)type;
    return false;
#endif
}

// the app's own libraries and Qt's: they lie in the app's folder (an extracted library) or inside its APK (a library loaded from it)
bool ours(const char *path)
{
    return path && (strstr(path, "/data/app/") || strstr(path, "/data/data/") || strstr(path, "/data/user/") || strstr(path, ".apk!/"));
}

void patchTable(const Job &j, ElfW(Addr) base, const ElfW(Rela) *table, size_t bytes, const ElfW(Sym) *symtab, const char *strtab, int *done)
{
    if (!table || !symtab || !strtab)
        return;
    const long page = sysconf(_SC_PAGESIZE);
    for (size_t k = 0; k < bytes / sizeof(ElfW(Rela)); ++k) {
        const unsigned type = unsigned(ELF64_R_TYPE(table[k].r_info)), sym = unsigned(ELF64_R_SYM(table[k].r_info));
        if (!sym || !callEntry(type))
            continue;
        const void *to = hookFor(j, strtab + symtab[sym].st_name);
        if (!to)
            continue;
        void **slot = reinterpret_cast<void **>(base + table[k].r_offset);
        if (*slot != to) {
            const uintptr_t start = reinterpret_cast<uintptr_t>(slot) & ~uintptr_t(page - 1);
            // (the entry stays writable afterwards: a test app does not need RELRO's protection back)
            if (mprotect(reinterpret_cast<void *>(start), size_t(page), PROT_READ | PROT_WRITE) != 0)
                continue;
            *slot = const_cast<void *>(to);
        }
        ++*done;
    }
}

int onLibrary(dl_phdr_info *info, size_t, void *data)
{
    Job &j = *static_cast<Job *>(data);
    if (!ours(info->dlpi_name))
        return 0;
    const ElfW(Addr) base = info->dlpi_addr;
    const ElfW(Dyn) *dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; ++i)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
            dyn = reinterpret_cast<const ElfW(Dyn) *>(base + info->dlpi_phdr[i].p_vaddr);
    if (!dyn)
        return 0;
    const ElfW(Sym) *symtab = nullptr;
    const char *strtab = nullptr;
    const ElfW(Rela) *plt = nullptr, *rela = nullptr;
    size_t pltBytes = 0, relaBytes = 0;
    // an address in the dynamic section: bionic leaves it as the file has it (from the library's start); a loader that writes the
    // loaded address into it (glibc, where this file is tried out too) gives one at or past the start already
    const auto at = [base](ElfW(Addr) a) { return a >= base ? a : base + a; };
    for (const ElfW(Dyn) *d = dyn; d->d_tag != DT_NULL; ++d) {
        switch (d->d_tag) {
        case DT_SYMTAB: symtab = reinterpret_cast<const ElfW(Sym) *>(at(d->d_un.d_ptr)); break;
        case DT_STRTAB: strtab = reinterpret_cast<const char *>(at(d->d_un.d_ptr)); break;
        case DT_JMPREL: plt = reinterpret_cast<const ElfW(Rela) *>(at(d->d_un.d_ptr)); break;
        case DT_PLTRELSZ: pltBytes = d->d_un.d_val; break;
        case DT_RELA: rela = reinterpret_cast<const ElfW(Rela) *>(at(d->d_un.d_ptr)); break;
        case DT_RELASZ: relaBytes = d->d_un.d_val; break;
        default: break;
        }
    }
    patchTable(j, base, plt, pltBytes, symtab, strtab, &j.done);
    patchTable(j, base, rela, relaBytes, symtab, strtab, &j.done);
    return 0;
}

} // namespace

int install(const Hook *hooks, int count)
{
    Job j{hooks, count, 0};
    dl_iterate_phdr(onLibrary, &j);
    return j.done;
}

} // namespace plthook
