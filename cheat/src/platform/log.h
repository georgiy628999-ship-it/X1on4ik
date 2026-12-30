
// ================================================================================
// Эксклюзив от @imguisource_bot
// Канал: @ImGui_Source_FIXNEY (ImGui Source)
// Резерв: @il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once

#include <android/log.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>

#define ESP_TAG "external_esp"

namespace platform {

namespace detail {

inline std::mutex& log_mutex() {
    static std::mutex mtx;
    return mtx;
}

inline FILE*& log_file() {
    static FILE* fp = nullptr;
    return fp;
}

inline uint64_t log_uptime_ms() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now() - start).count());
}

}  // namespace detail

inline bool log_init(const char* path = "/data/local/tmp/external_esp.log") {
    std::lock_guard<std::mutex> lock(detail::log_mutex());
    if (detail::log_file()) {
        std::fclose(detail::log_file());
        detail::log_file() = nullptr;
    }
    if (!path || !*path) return false;
    detail::log_file() = std::fopen(path, "w");
    (void)detail::log_uptime_ms();
    return detail::log_file() != nullptr;
}

inline void log_shutdown() {
    std::lock_guard<std::mutex> lock(detail::log_mutex());
    if (detail::log_file()) {
        std::fflush(detail::log_file());
        std::fclose(detail::log_file());
        detail::log_file() = nullptr;
    }
}

inline void log_write(int prio, const char* level, const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    __android_log_print(prio, ESP_TAG, "%s", msg);

    const uint64_t ms = detail::log_uptime_ms();
    std::lock_guard<std::mutex> lock(detail::log_mutex());
    std::fprintf(stderr, "[%llu.%03llu][%s] %s\n",
                 static_cast<unsigned long long>(ms / 1000),
                 static_cast<unsigned long long>(ms % 1000),
                 level, msg);
    if (detail::log_file()) {
        std::fprintf(detail::log_file(), "[%llu.%03llu][%s] %s\n",
                     static_cast<unsigned long long>(ms / 1000),
                     static_cast<unsigned long long>(ms % 1000),
                     level, msg);
        std::fflush(detail::log_file());
    }
}

}  // namespace platform

#define LOGI(...) ::platform::log_write(ANDROID_LOG_INFO, "INFO", __VA_ARGS__)
#define LOGW(...) ::platform::log_write(ANDROID_LOG_WARN, "WARN", __VA_ARGS__)
#define LOGE(...) ::platform::log_write(ANDROID_LOG_ERROR, "ERROR", __VA_ARGS__)
