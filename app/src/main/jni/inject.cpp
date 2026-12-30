#include <jni.h>
#include <android/log.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <unistd.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstdint>
#include <dirent.h>

#define LOG_TAG "X1on4ik"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

struct arm64_regs {
    uint64_t regs[31];
    uint64_t sp;
    uint64_t pc;
    uint64_t pstate;
};

#ifndef NT_PRSTATUS
#define NT_PRSTATUS 1
#endif

// arm64 syscall numbers (не полагаемся на __NR_* из заголовков)
static constexpr uint64_t kSysMmap = 222;
static constexpr uint64_t kSysOpenat = 56;

static pid_t find_pid(const char* pkg) {
    DIR* d = opendir("/proc");
    if (!d) return -1;
    dirent* e;
    while ((e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char path[128], cmd[256] = {0};
        snprintf(path, sizeof path, "/proc/%s/cmdline", e->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        ssize_t n = read(fd, cmd, sizeof cmd - 1);
        close(fd);
        if (n <= 0) continue;
        if (strncmp(cmd, pkg, strlen(pkg)) == 0) {
            pid_t pid = atoi(e->d_name);
            closedir(d);
            return pid;
        }
    }
    closedir(d);
    return -1;
}

static bool get_regs(pid_t pid, arm64_regs& r) {
    struct iovec iov{ &r, sizeof r };
    return ptrace(PTRACE_GETREGSET, pid, (void*)(uintptr_t)NT_PRSTATUS, &iov) == 0;
}
static bool set_regs(pid_t pid, arm64_regs& r) {
    struct iovec iov{ &r, sizeof r };
    return ptrace(PTRACE_SETREGSET, pid, (void*)(uintptr_t)NT_PRSTATUS, &iov) == 0;
}

static uint64_t remote_syscall(pid_t pid, uint64_t nr,
                               uint64_t a0=0, uint64_t a1=0, uint64_t a2=0,
                               uint64_t a3=0, uint64_t a4=0, uint64_t a5=0) {
    arm64_regs saved{}, regs{};
    if (!get_regs(pid, saved)) return (uint64_t)-1;
    regs = saved;
    regs.regs[8]  = nr;
    regs.regs[0]  = a0;
    regs.regs[1]  = a1;
    regs.regs[2]  = a2;
    regs.regs[3]  = a3;
    regs.regs[4]  = a4;
    regs.regs[5]  = a5;
    set_regs(pid, regs);
    ptrace(PTRACE_CONT, pid, nullptr, nullptr);
    int st = 0;
    waitpid(pid, &st, 0);
    arm64_regs out{};
    get_regs(pid, out);
    set_regs(pid, saved);
    return out.regs[0];
}

static uint64_t remote_call(pid_t pid, uint64_t fn, uint64_t a0, uint64_t a1) {
    arm64_regs saved{}, regs{};
    if (!get_regs(pid, saved)) return 0;
    regs = saved;
    regs.pc = fn;
    regs.regs[0] = a0;
    regs.regs[1] = a1;
    regs.regs[30] = 0;
    set_regs(pid, regs);
    ptrace(PTRACE_CONT, pid, nullptr, nullptr);
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSTOPPED(st) && WSTOPSIG(st) == SIGSEGV) {
        ptrace(PTRACE_CONT, pid, nullptr, nullptr);
        waitpid(pid, &st, 0);
    }
    arm64_regs out{};
    get_regs(pid, out);
    uint64_t ret = out.regs[0];
    set_regs(pid, saved);
    return ret;
}

static bool inject_dlopen(pid_t pid, const char* lib_path) {
    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) < 0) {
        LOGE("ptrace attach failed: %s", strerror(errno));
        return false;
    }
    int st = 0;
    waitpid(pid, &st, 0);

    void* h = dlopen("libdl.so", RTLD_NOW);
    if (!h) h = dlopen("libc.so", RTLD_NOW);
    void* local_dlopen = h ? dlsym(h, "dlopen") : nullptr;
    if (!local_dlopen) local_dlopen = dlsym(RTLD_DEFAULT, "dlopen");
    if (!local_dlopen) { LOGE("dlopen not found"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return false; }

    Dl_info info{};
    if (!dladdr(local_dlopen, &info)) { LOGE("dladdr failed"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return false; }
    uint64_t local_base = (uint64_t)info.dli_fbase;

    char maps[64]; snprintf(maps, sizeof maps, "/proc/%d/maps", pid);
    FILE* f = fopen(maps, "r");
    if (!f) { LOGE("maps open failed"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return false; }
    uint64_t target_base = 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "libdl.so") && strstr(line, "r-xp")) {
            target_base = strtoull(line, nullptr, 16);
            break;
        }
    }
    fclose(f);
    if (!target_base) { LOGE("libdl base not found in target"); ptrace(PTRACE_DETACH, pid, nullptr, nullptr); return false; }

    uint64_t remote_dlopen = target_base + ((uint64_t)local_dlopen - local_base);
    LOGI("remote dlopen @ 0x%llx", (unsigned long long)remote_dlopen);

    size_t len = strlen(lib_path) + 1;
    uint64_t mem = remote_syscall(pid, kSysMmap, 0, len,
                                  PROT_READ | PROT_WRITE,
                                  MAP_PRIVATE | MAP_ANONYMOUS,
                                  (uint64_t)-1, 0);
    if ((int64_t)mem < 0) {
        LOGE("remote mmap failed: 0x%llx", (unsigned long long)mem);
        ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
        return false;
    }

    struct iovec li{ (void*)lib_path, len }, ri{ (void*)mem, len };
    if (process_vm_writev(pid, &li, 1, &ri, 1, 0) != (ssize_t)len) {
        LOGE("process_vm_writev failed: %s", strerror(errno));
        ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
        return false;
    }

    uint64_t handle = remote_call(pid, remote_dlopen, mem, RTLD_NOW);
    LOGI("remote dlopen returned 0x%llx", (unsigned long long)handle);
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
    return handle != 0;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_x1on4ik_free_Injector_nativeInject(JNIEnv* env, jclass, jstring jpkg, jstring jlib) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    const char* lib = env->GetStringUTFChars(jlib, nullptr);
    pid_t pid = find_pid(pkg);
    jint ret = 0;
    if (pid < 0) { LOGE("process %s not found", pkg); ret = -1; }
    else if (!inject_dlopen(pid, lib)) ret = -2;
    env->ReleaseStringUTFChars(jpkg, pkg);
    env->ReleaseStringUTFChars(jlib, lib);
    return ret;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_x1on4ik_free_Injector_nativeIsRunning(JNIEnv* env, jclass, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    bool ok = find_pid(pkg) > 0;
    env->ReleaseStringUTFChars(jpkg, pkg);
    return ok ? JNI_TRUE : JNI_FALSE;
}
