
// ================================================================================
// Source provider: @imguisource_bot
// Channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
// Channel: t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#include "ext_memory.h"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/uio.h>
#include <unistd.h>

namespace platform {

pid_t ExtMemory::find_pid(const char* package_name) {
    if (!package_name || !*package_name) return -1;
    DIR* dir = opendir("/proc");
    if (!dir) return -1;

    pid_t found = -1;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (!std::isdigit(static_cast<unsigned char>(ent->d_name[0]))) continue;
        char path[64];
        std::snprintf(path, sizeof(path), "/proc/%s/cmdline", ent->d_name);
        FILE* fp = std::fopen(path, "rb");
        if (!fp) continue;

        char cmdline[256] = {};
        size_t n = std::fread(cmdline, 1, sizeof(cmdline) - 1, fp);
        std::fclose(fp);
        if (n == 0) continue;

        if (std::strcmp(cmdline, package_name) == 0) {
            found = static_cast<pid_t>(std::atoi(ent->d_name));
            break;
        }
    }
    closedir(dir);
    return found;
}

uintptr_t ExtMemory::find_module_base(pid_t pid, const char* module_name) {
    if (pid <= 0 || !module_name || !*module_name) return 0;
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", static_cast<int>(pid));
    FILE* fp = std::fopen(path, "r");
    if (!fp) return 0;

    uintptr_t base = 0;
    char line[512];
    while (std::fgets(line, sizeof(line), fp)) {
        if (std::strstr(line, module_name) == nullptr) continue;
        unsigned long long start = 0;
        if (std::sscanf(line, "%llx-", &start) == 1) {
            base = static_cast<uintptr_t>(start);
            break;
        }
    }
    std::fclose(fp);
    return base;
}

bool ExtMemory::attach(const char* package_name, const char* module_name) {
    pid_ = find_pid(package_name);
    if (pid_ <= 0) {
        module_base_ = 0;
        return false;
    }
    module_base_ = find_module_base(pid_, module_name);
    if (module_base_ == 0) {
        pid_ = -1;
        return false;
    }
    return true;
}

bool ExtMemory::attach_self(const char* module_name) {
    pid_ = ::getpid();
    module_base_ = find_module_base(pid_, module_name);
    if (module_base_ == 0) {
        pid_ = -1;
        return false;
    }
    return true;
}

void ExtMemory::detach() {
    pid_ = -1;
    module_base_ = 0;
}

bool ExtMemory::is_process_alive() const {
    if (pid_ <= 0) return false;
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/stat", static_cast<int>(pid_));
    return ::access(path, F_OK) == 0;
}

bool ExtMemory::read_bytes(uintptr_t addr, void* dst, size_t len) const {
    if (pid_ <= 0 || addr == 0 || dst == nullptr || len == 0) return false;
    iovec local{dst, len};
    iovec remote{reinterpret_cast<void*>(addr), len};
    ssize_t n = ::process_vm_readv(pid_, &local, 1, &remote, 1, 0);
    return n == static_cast<ssize_t>(len);
}

bool ExtMemory::write_bytes(uintptr_t addr, const void* src, size_t len) const {
    if (pid_ <= 0 || addr == 0 || src == nullptr || len == 0) return false;
    iovec local{const_cast<void*>(src), len};
    iovec remote{reinterpret_cast<void*>(addr), len};
    ssize_t n = ::process_vm_writev(pid_, &local, 1, &remote, 1, 0);
    return n == static_cast<ssize_t>(len);
}

bool ExtMemory::scan_u64_aligned_if(uint64_t needle, const std::function<bool(uintptr_t)>& on_match, size_t* out_checked) const {
    if (out_checked) *out_checked = 0;
    if (pid_ <= 0 || needle == 0 || !on_match) return false;

    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", static_cast<int>(pid_));
    FILE* fp = std::fopen(path, "r");
    if (!fp) return false;

    constexpr size_t kChunk = 256 * 1024;
    static thread_local uint8_t buf[kChunk];
    const uint64_t needle_untagged = needle & 0x00FFFFFFFFFFFFFFull;

    bool found = false;
    size_t checked = 0;
    char line[512];
    while (std::fgets(line, sizeof(line), fp) && !found) {
        unsigned long long start = 0, end = 0;
        char perms[8] = {};
        if (std::sscanf(line, "%llx-%llx %7s", &start, &end, perms) != 3) continue;
        if (perms[0] != 'r' || perms[1] != 'w' || perms[3] != 'p') continue;
        if (end <= start) continue;

        const size_t rgn_size = static_cast<size_t>(end - start);
        if (rgn_size < 0x1000 || rgn_size > 512 * 1024 * 1024) continue;
        if (std::strstr(line, "/dev/") != nullptr || std::strstr(line, ".so") != nullptr ||
            std::strstr(line, ".apk") != nullptr || std::strstr(line, ".oat") != nullptr ||
            std::strstr(line, ".vdex") != nullptr || std::strstr(line, ".dex") != nullptr) {
            continue;
        }

        for (unsigned long long off = 0; off < end - start && !found; off += kChunk) {
            const size_t to_read = static_cast<size_t>((end - start - off < kChunk) ? (end - start - off) : kChunk);
            if (!read_bytes(static_cast<uintptr_t>(start + off), buf, to_read)) continue;
            const size_t n_u64 = to_read / sizeof(uint64_t);
            const auto* words = reinterpret_cast<const uint64_t*>(buf);
            for (size_t i = 0; i < n_u64; ++i) {
                if ((words[i] & 0x00FFFFFFFFFFFFFFull) == needle_untagged) {
                    ++checked;
                    if (on_match(static_cast<uintptr_t>(start + off + i * sizeof(uint64_t)))) {
                        found = true;
                        break;
                    }
                }
            }
        }
    }
    std::fclose(fp);
    if (out_checked) *out_checked = checked;
    return found;
}

bool ExtMemory::scan_u64_aligned(uint64_t needle, uintptr_t* out_addrs, size_t max_out, size_t& out_count) const {
    out_count = 0;
    if (!out_addrs || max_out == 0) return false;
    scan_u64_aligned_if(needle, [&](uintptr_t addr) {
        out_addrs[out_count++] = addr;
        return out_count >= max_out;
    });
    return out_count > 0;
}

}  // namespace platform
