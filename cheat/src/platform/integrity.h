
// ================================================================================
// TG: @imguisource_bot | @ImGui_Source_FIXNEY | @il2cpp_src
// ================================================================================

#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/prctl.h>
#include <unistd.h>

#include "obf.h"

namespace platform {

inline void harden_process() {
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
}

inline bool is_debugger_present() {
    FILE* fp = std::fopen(OBF("/proc/self/status"), "r");
    if (fp) {
        char line[256];
        while (std::fgets(line, sizeof(line), fp)) {
            if (std::strncmp(line, OBF("TracerPid:"), 10) == 0) {
                const int pid = std::atoi(line + 10);
                if (pid > 0) {
                    std::fclose(fp);
                    return true;
                }
                break;
            }
        }
        std::fclose(fp);
    }

    DIR* dir = ::opendir(OBF("/proc/self/task"));
    if (dir) {
        struct dirent* ent = nullptr;
        while ((ent = ::readdir(dir)) != nullptr) {
            if (ent->d_name[0] == '.') continue;
            char path[128];
            std::snprintf(path, sizeof(path), OBF("/proc/self/task/%s/comm"), ent->d_name);
            FILE* tf = std::fopen(path, "r");
            if (!tf) continue;
            char comm[64] = {};
            if (std::fgets(comm, sizeof(comm), tf)) {
                if (std::strstr(comm, OBF("gmain")) ||
                    std::strstr(comm, OBF("gum-js-loop")) ||
                    std::strstr(comm, OBF("pool-frida")) ||
                    std::strstr(comm, OBF("gdbus"))) {
                    std::fclose(tf);
                    ::closedir(dir);
                    return true;
                }
            }
            std::fclose(tf);
        }
        ::closedir(dir);
    }
    return false;
}

}  // namespace platform
