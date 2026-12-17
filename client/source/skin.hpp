#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "box_model.hpp"
#include "math.hpp"

constexpr int MAX_SKINS = 32;
constexpr uint32_t kSkinIconSize = 256;
// Local height of the first-person camera above the skin's feet origin.
constexpr float kSkinEyeHeight = 1.72f;
// Player skin bounds limits in local coordinates (meters).
constexpr float kSkinMaxHorizontal = 0.75f;
constexpr float kSkinMinY = -0.01f;
constexpr float kSkinMaxY = 2.2f;

// Player skin (.nxskin ZIP). Required: model.nxmodel.
// Optional: skin.ini (title, author, version, description) and icon.png.
// Local coordinates: origin at the feet center, +Y up, facing -Z.
struct SkinDef {
    std::string name;        // file name without directory and .nxskin
    std::string sourcePath;  // original ZIP path
    std::string title;
    std::string author;
    std::string version;
    std::string description;
    std::vector<ModelBox> boxes;

    // Bounds of all boxes in local coordinates.
    Vec3 boundsCenter{0.0f, 0.0f, 0.0f};
    Vec3 half{0.5f, 0.5f, 0.5f};

    // Optional icon.png, decoded and resized to kSkinIconSize x kSkinIconSize.
    bool hasIcon = false;
    std::vector<uint8_t> iconRgba;

    // Optional textures: texture.png (legacy, index 0) or texture_0.png, texture_1.png, ...
    struct SkinTexture {
        uint32_t w = 0;
        uint32_t h = 0;
        std::vector<uint8_t> rgba;
    };
    std::vector<SkinTexture> textures;
};

bool loadSkin(const char* zipPath, SkinDef* out, std::string* err);

// Equipped skin name, saved to sdmc:/switch/NX-spaces/skin.txt.
std::string loadEquippedSkinName();
bool saveEquippedSkinName(const std::string& name);
