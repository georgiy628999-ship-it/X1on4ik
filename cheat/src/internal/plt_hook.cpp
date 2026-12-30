
// ================================================================================
// Bot: @imguisource_bot | TG: @ImGui_Source_FIXNEY & @il2cpp_src
// ================================================================================

#include "plt_hook.h"

#include <cstring>
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

namespace internal_hook {

namespace {

struct HookReq {
    const char* module_substr;
    const char* symbol_name;
    void* replacement;
    void** original_out;
    bool done;
};

bool patch_slot(void** slot, void* replacement, void** original_out) {
    if (!slot) return false;
    const uintptr_t page_size = static_cast<uintptr_t>(::sysconf(_SC_PAGESIZE));
    const uintptr_t page_start = reinterpret_cast<uintptr_t>(slot) & ~(page_size - 1);
    if (::mprotect(reinterpret_cast<void*>(page_start), page_size, PROT_READ | PROT_WRITE) != 0) {
        return false;
    }
    if (original_out && *original_out == nullptr) {
        *original_out = *slot;
    }
    *slot = replacement;
    __builtin___clear_cache(reinterpret_cast<char*>(slot), reinterpret_cast<char*>(slot + 1));
    return true;
}

bool scan_rela_table(uintptr_t base, const Elf64_Rela* relas, size_t byte_size,
                     const Elf64_Sym* symtab, const char* strtab,
                     const char* target_sym, void* replacement, void** original_out) {
    if (!relas || byte_size == 0 || !symtab || !strtab) return false;
    const size_t count = byte_size / sizeof(Elf64_Rela);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t sym_idx = ELF64_R_SYM(relas[i].r_info);
        if (sym_idx == 0) continue;
        const char* name = strtab + symtab[sym_idx].st_name;
        if (name && std::strcmp(name, target_sym) == 0) {
            auto** slot = reinterpret_cast<void**>(base + relas[i].r_offset);
            return patch_slot(slot, replacement, original_out);
        }
    }
    return false;
}

int iter_cb(struct dl_phdr_info* info, size_t /*size*/, void* data) {
    auto* req = static_cast<HookReq*>(data);
    if (!info || !info->dlpi_name || !req) return 0;
    if (std::strstr(info->dlpi_name, req->module_substr) == nullptr) return 0;

    const Elf64_Dyn* dyn = nullptr;
    for (Elf64_Half i = 0; i < info->dlpi_phnum; ++i) {
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
            dyn = reinterpret_cast<const Elf64_Dyn*>(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
            break;
        }
    }
    if (!dyn) return 0;

    const char* strtab = nullptr;
    const Elf64_Sym* symtab = nullptr;
    const Elf64_Rela* jmprel = nullptr;
    const Elf64_Rela* rela = nullptr;
    size_t pltrelsz = 0;
    size_t relasz = 0;

    for (const Elf64_Dyn* d = dyn; d->d_tag != DT_NULL; ++d) {
        switch (d->d_tag) {
            case DT_STRTAB:   strtab = reinterpret_cast<const char*>(info->dlpi_addr + d->d_un.d_ptr); break;
            case DT_SYMTAB:   symtab = reinterpret_cast<const Elf64_Sym*>(info->dlpi_addr + d->d_un.d_ptr); break;
            case DT_JMPREL:   jmprel = reinterpret_cast<const Elf64_Rela*>(info->dlpi_addr + d->d_un.d_ptr); break;
            case DT_PLTRELSZ: pltrelsz = static_cast<size_t>(d->d_un.d_val); break;
            case DT_RELA:     rela = reinterpret_cast<const Elf64_Rela*>(info->dlpi_addr + d->d_un.d_ptr); break;
            case DT_RELASZ:   relasz = static_cast<size_t>(d->d_un.d_val); break;
            default: break;
        }
    }

    // Handle both relative and absolute DT_STRTAB / DT_SYMTAB / DT_JMPREL on Android bionic
    auto fix_ptr = [&](uintptr_t p) -> uintptr_t {
        return (p != 0 && p < info->dlpi_addr) ? (info->dlpi_addr + p) : p;
    };
    for (const Elf64_Dyn* d = dyn; d->d_tag != DT_NULL; ++d) {
        if (d->d_tag == DT_STRTAB) strtab = reinterpret_cast<const char*>(fix_ptr(d->d_un.d_ptr));
        if (d->d_tag == DT_SYMTAB) symtab = reinterpret_cast<const Elf64_Sym*>(fix_ptr(d->d_un.d_ptr));
        if (d->d_tag == DT_JMPREL) jmprel = reinterpret_cast<const Elf64_Rela*>(fix_ptr(d->d_un.d_ptr));
        if (d->d_tag == DT_RELA)   rela = reinterpret_cast<const Elf64_Rela*>(fix_ptr(d->d_un.d_ptr));
    }

    if (scan_rela_table(info->dlpi_addr, jmprel, pltrelsz, symtab, strtab,
                        req->symbol_name, req->replacement, req->original_out) ||
        scan_rela_table(info->dlpi_addr, rela, relasz, symtab, strtab,
                        req->symbol_name, req->replacement, req->original_out)) {
        req->done = true;
        return 1;
    }
    return 0;
}

}  // namespace

bool hook_plt(const char* module_substr, const char* symbol_name, void* replacement, void** original_out) {
    if (!module_substr || !symbol_name || !replacement) return false;
    HookReq req{module_substr, symbol_name, replacement, original_out, false};
    dl_iterate_phdr(iter_cb, &req);
    return req.done;
}

}  // namespace internal_hook
