#include "logger.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#include <switch.h>

namespace {

Mutex g_mutex;
bool g_mutexReady = false;
bool g_ready = false;
FILE* g_file = nullptr;
u64 g_startTick = 0;
constexpr long kMaxLogSize = 1024 * 1024;

const char* levelName(const char* level) {
    return level ? level : "INFO";
}

} // namespace

void logInit() {
    if (!g_mutexReady) {
        mutexInit(&g_mutex);
        g_mutexReady = true;
    }

    mutexLock(&g_mutex);
    g_startTick = armGetSystemTick();

    mkdir("sdmc:/switch", 0777);
    mkdir(NXSPACES_BASE_DIR, 0777);
    mkdir(NXSPACES_GAMES_DIR, 0777);
    mkdir(NXSPACES_MAPS_DIR, 0777);
    mkdir(NXSPACES_ADDONS_DIR, 0777);
    mkdir(NXSPACES_SKINS_DIR, 0777);

    // Keep one log file. If it grew too large, start it over.
    bool truncate = false;
    FILE* probe = fopen(NXSPACES_LOG_PATH, "rb");
    if (probe) {
        if (fseek(probe, 0, SEEK_END) == 0 && ftell(probe) > kMaxLogSize) {
            truncate = true;
        }
        fclose(probe);
    }

    g_file = fopen(NXSPACES_LOG_PATH, truncate ? "wb" : "ab");
    g_ready = true;
    mutexUnlock(&g_mutex);

    logWrite("INFO", "===== NX-spaces log start =====");
}

void logShutdown() {
    if (!g_mutexReady) {
        return;
    }
    LOG_INFO("===== NX-spaces log end =====");
    mutexLock(&g_mutex);
    if (g_file) {
        fclose(g_file);
        g_file = nullptr;
    }
    g_ready = false;
    mutexUnlock(&g_mutex);
}

void logWrite(const char* level, const char* fmt, ...) {
    char msg[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    char line[1200];
    if (g_mutexReady) {
        mutexLock(&g_mutex);
    }

    double ms = 0.0;
    if (g_startTick != 0) {
        ms = static_cast<double>(armTicksToNs(armGetSystemTick() - g_startTick)) / 1000000.0;
    }
    int n = snprintf(line, sizeof(line), "[%9.3f] [%s] %s\n", ms, levelName(level), msg);
    if (n < 0) {
        n = 0;
    }
    if (n >= static_cast<int>(sizeof(line))) {
        n = static_cast<int>(sizeof(line)) - 1;
        line[n - 1] = '\n';
    }

    fputs(line, stdout);
    fflush(stdout);

    if (g_file) {
        fputs(line, g_file);
        fflush(g_file);
    }

    if (g_mutexReady) {
        mutexUnlock(&g_mutex);
    }
}
