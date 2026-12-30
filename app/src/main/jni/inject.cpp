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
#include <string>
#include <vector>
#include <elf.h>
#include <dirent.h>

#define LOG_TAG "X1on4ik"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ---------- утилиты ----------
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
        read(fd, cmd, sizeof cmd - 1);
        close(fd);
        if (strncmp(cmd, pkg, strlen(pkg)) == 0) {
            pid_t pid = atoi(e->d_name);
            closedir(d);
            return pid;
        }
    }
    closedir(d);
    return -1;
}

// ---------- ptrace helpers ----------
static bool ptrace_attach(pid_t pid) {
    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) < 0) return false;
    int status;
    waitpid(pid, &status, 0);
    return true;
}
static void ptrace_detach(pid_t pid) {
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
}

static uint64_t remote_syscall(pid_t pid, uint64_t nr,
                               uint64_t a0=0, uint64_t a1=0,
                               uint64_t a2=0, uint64_t a3=0) {
    struct user_pt_regs regs{}, saved{};
    ptrace(PTRACE_GETREGSET, pid, (void*)NT_PRSTATUS, &saved);
    regs = saved;
    regs.regs[8]  = nr;   // x8 = syscall number
    regs.regs[0]  = a0;
    regs.regs[1]  = a1;
    regs.regs[2]  = a2;
    regs.regs[3]  = a3;
    ptrace(PTRACE_SETREGSET, pid, (void*)NT_PRSTATUS, &regs);
    ptrace(PTRACE_CONT, pid, nullptr, nullptr);
    int status;
    waitpid(pid, &status, 0);
    struct user_pt_regs out{};
    ptrace(PTRACE_GETREGSET, pid, (void*)NT_PRSTATUS, &out);
    ptrace(PTRACE_SETREGSET, pid, (void*)NT_PRSTATUS, &saved);
    return out.regs[0];
}

// ---------- инжект: remote dlopen ----------
static bool inject_dlopen(pid_t pid, const char* lib_path) {
    if (!ptrace_attach(pid)) { LOGE("ptrace attach failed: %s", strerror(errno)); return false; }

    // 1) Найти адрес dlopen в libdl (грузим локально, потом ищем его base в таргете)
    void* dl_handle = dlopen("libdl.so", RTLD_NOW);
    void* local_dlopen = dlsym(dl_handle, "__dl__Z9do_dlopenPKciPK17android_dlextinfoPKv");
    if (!local_dlopen) local_dlopen = dlsym(dl_handle, "dlopen");
    if (!local_dlopen) { LOGE("dlopen not found"); ptrace_detach(pid); return false; }

    // 2) Найти base libdl в таргете через /proc/pid/maps
    char maps[64]; snprintf(maps, sizeof maps, "/proc/%d/maps", pid);
    FILE* f = fopen(maps, "r");
    if (!f) { LOGE("maps open failed"); ptrace_detach(pid); return false; }
    uint64_t target_dl_base = 0, local_dl_base = 0;
    {
        void* h = dlopen("libdl.so", RTLD_NOW);
        Dl_info info{};
        if (dladdr(dlsym(h, "dlopen"), &info)) local_dl_base = (uint64_t)info.dli_fbase;
    }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "libdl.so") && strstr(line, "r-xp")) {
            target_dl_base = strtoull(line, nullptr, 16);
            break;
        }
    }
    fclose(f);
    if (!target_dl_base) { LOGE("libdl not mapped in target"); ptrace_detach(pid); return false; }

    uint64_t remote_dlopen = target_dl_base + ((uint64_t)local_dlopen - local_dl_base);
    LOGI("remote dlopen @ 0x%llx", (unsigned long long)remote_dlopen);

    // 3) Записать путь к библиотеке в память таргета (mmap + write)
    size_t len = strlen(lib_path) + 1;
    uint64_t mem = remote_syscall(pid, __NR_mmap, 0, len, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS);
    if (mem == (uint64_t)-1) { LOGE("remote mmap failed"); ptrace_detach(pid); return false; }
    struct iovec li{ (void*)lib_path, len }, ri{ (void*)mem, len };
    if (process_vm_writev(pid, &li, 1, &ri, 1, 0) != (ssize_t)len) {
        LOGE("process_vm_writev failed");
        ptrace_detach(pid);
        return false;
    }

    // 4) Вызвать dlopen(remote_path, RTLD_NOW)
    uint64_t res = remote_syscall(pid, __NR_openat, 0, mem, 0, 0); // пробуем через openat? — нет
    // Вместо syscall делаем реальный вызов: подменяем x30 (LR) на remote_dlopen? Проще — 
    // через PTRACE_SETREGSET выставить pc = remote_dlopen, x0 = mem, x1 = RTLD_NOW
    struct user_pt_regs regs{}, saved{};
    ptrace(PTRACE_GETREGSET, pid, (void*)NT_PRSTATUS, &saved);
    regs = saved;
    regs.pc = remote_dlopen;
    regs.regs[0] = mem;
    regs.regs[1] = RTLD_NOW;
    regs.regs[30] = saved.pc;    // LR = куда вернуться (не критично, мы просто отловим stop)
    ptrace(PTRACE_SETREGSET, pid, (void*)NT_PRSTATUS, &regs);
    ptrace(PTRACE_CONT, pid, nullptr, nullptr);
    int status;
    waitpid(pid, &status, 0);

    struct user_pt_regs out{};
    ptrace(PTRACE_GETREGSET, pid, (void*)NT_PRSTATUS, &out);
    uint64_t handle = out.regs[0];
    ptrace(PTRACE_SETREGSET, pid, (void*)NT_PRSTATUS, &saved);
    ptrace_detach(pid);
    LOGI("remote dlopen returned handle=0x%llx", (unsigned long long)handle);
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
