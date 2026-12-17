#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "box_model.hpp"
#include "math.hpp"

constexpr int MAX_ADDONS = 32;
constexpr uint32_t kAddonIconSize = 256;

struct AddonDef {
    std::string name;        // file name without directory and .nxaddon
    std::string sourcePath;  // original ZIP path
    std::string title;
    std::string author;
    std::string version;
    std::string description;
    bool solid = true;
    std::vector<ModelBox> boxes;

    // Bounds of all boxes in local coordinates.
    Vec3 boundsCenter{0.0f, 0.0f, 0.0f};
    Vec3 half{0.5f, 0.5f, 0.5f};

    // Optional icon.png, decoded and resized to kAddonIconSize x kAddonIconSize.
    bool hasIcon = false;
    std::vector<uint8_t> iconRgba;
};

// Loads a .nxaddon ZIP. Required entry: model.nxmodel.
// Optional entries: addon.ini (key=value metadata) and icon.png.
bool loadAddon(const char* zipPath, AddonDef* out, std::string* err);
