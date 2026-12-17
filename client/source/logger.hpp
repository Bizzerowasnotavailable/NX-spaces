#pragma once

// Simple thread-safe logger. Writes to stdout (nxlink / emulator console)
// and to sdmc:/switch/NX-spaces/log.txt on the SD card.

void logInit();
void logShutdown();
void logWrite(const char* level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

#define LOG_INFO(...) logWrite("INFO", __VA_ARGS__)
#define LOG_WARN(...) logWrite("WARN", __VA_ARGS__)
#define LOG_ERROR(...) logWrite("ERROR", __VA_ARGS__)

#define NXSPACES_LOG_PATH "sdmc:/switch/NX-spaces/log.txt"
#define NXSPACES_BASE_DIR "sdmc:/switch/NX-spaces"
#define NXSPACES_GAMES_DIR "sdmc:/switch/NX-spaces/games"
#define NXSPACES_MAPS_DIR "sdmc:/switch/NX-spaces/maps"
#define NXSPACES_ADDONS_DIR "sdmc:/switch/NX-spaces/addons"
#define NXSPACES_SKINS_DIR "sdmc:/switch/NX-spaces/skins"
#define NXSPACES_SKIN_FILE "sdmc:/switch/NX-spaces/skin.txt"
