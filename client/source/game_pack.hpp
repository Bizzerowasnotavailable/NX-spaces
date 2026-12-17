#pragma once

#include <cstdint>
#include <string>

struct GamePack {
    std::string name;
    std::string sourcePath;
    std::string mapText;
    std::string luaText;
    uint32_t iconWidth = 0;
    uint32_t iconHeight = 0;
};

// Loads a .nxgame ZIP. Required entries: activity.png, map.nxmap, main.lua.
bool loadGamePack(const char* zipPath, GamePack* out, std::string* err);
