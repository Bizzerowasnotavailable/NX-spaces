#pragma once

#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t kPackIconSize = 256;

struct GamePack {
    std::string name;        // file name without directory and .nxgame
    std::string sourcePath;  // original ZIP path
    std::string mapText;
    std::string luaText;
    uint32_t iconWidth = 0;
    uint32_t iconHeight = 0;
    std::vector<uint8_t> iconRgba;  // decoded and resized to kPackIconSize x kPackIconSize

    // Optional metadata from pack.ini.
    std::string title;
    std::string author;
    std::string version;
    std::string description;
    bool hasTitle = false;
};

// Loads a .nxgame ZIP. Required entries: activity.png, map.nxmap, main.lua.
// Optional entry: pack.ini (key=value metadata).
bool loadGamePack(const char* zipPath, GamePack* out, std::string* err);
