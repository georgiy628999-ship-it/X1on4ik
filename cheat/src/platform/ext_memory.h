
// ================================================================================
// Watermark:
// t.me/imguisource_bot
// t.me/ImGui_Source_FIXNEY (ImGui Source)
// t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <sys/types.h>

namespace platform {

/// External process memory reader backed by /proc/<pid>/maps and process_vm_readv.
class ExtMemory {
public:
    bool attach(const char* package_name, const char* module_name = "libunity.so");
    bool attach_self(const char* module_name = "libunity.so");
    void detach();

    bool is_attached() const { return pid_ > 0 && module_base_ != 0; }
    bool is_process_alive() const;

    pid_t pid() const { return pid_; }
    uintptr_t module_base() const { return module_base_; }

    bool read_bytes(uintptr_t addr, void* dst, size_t len) const;
    bool write_bytes(uintptr_t addr, const void* src, size_t len) const;

    template <typename T>
    bool read(uintptr_t addr, T& out) const {
        return read_bytes(addr, &out, sizeof(T));
    }

    template <typename T>
    bool write(uintptr_t addr, const T& val) const {
        return write_bytes(addr, &val, sizeof(T));
    }

    template <typename T>
    T read_or(uintptr_t addr, T fallback = T{}) const {
        T val{};
        return read(addr, val) ? val : fallback;
    }

    static pid_t find_pid(const char* package_name);
    static uintptr_t find_module_base(pid_t pid, const char* module_name);
    bool scan_u64_aligned(uint64_t needle, uintptr_t* out_addrs, size_t max_out, size_t& out_count) const;
    bool scan_u64_aligned_if(uint64_t needle, const std::function<bool(uintptr_t)>& on_match, size_t* out_checked = nullptr) const;

private:
    pid_t pid_ = -1;
    uintptr_t module_base_ = 0;
};

}  // namespace platform
