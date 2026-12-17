#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "math.hpp"

constexpr int MAX_MODEL_BOXES = 32;
constexpr int MAX_ADDON_BOXES = MAX_MODEL_BOXES;
constexpr int MAX_SKIN_BOXES = MAX_MODEL_BOXES;

// Shared box model format (.nxmodel): one colored box per line.
// Used by add-ons (model.nxmodel inside .nxaddon) and player skins
// (model.nxmodel inside .nxskin).
struct ModelBox {
    Vec3 pos{0.0f, 0.0f, 0.0f};   // local center
    Vec3 half{0.5f, 0.5f, 0.5f};  // local half extents
    Vec3 color{0.8f, 0.8f, 0.8f};
    int textureIndex{-1};         // index into SkinDef.textures (-1 = none)
};

// Parses UTF-8 box-list text: box <x> <y> <z> <sizeX> <sizeY> <sizeZ> <r> <g> <b> [textureIndex].
// textureIndex 0 = no texture; N (>=1) = texture N-1.
// Allows 1..MAX_MODEL_BOXES boxes, positive sizes, and colors 0..1.
bool parseModelText(const uint8_t* data, size_t size, std::vector<ModelBox>* boxes,
                    Vec3* boundsCenter, Vec3* half, std::string* err);
