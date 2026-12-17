#pragma once

#include <string>
#include <vector>

#include "math.hpp"

constexpr int MAX_ENTITIES = 256;

struct Entity {
    std::string name;
    Vec3 pos{0.0f, 0.0f, 0.0f};   // center
    Vec3 half{0.5f, 0.5f, 0.5f};  // half extents
    Vec3 color{0.8f, 0.8f, 0.8f};
    bool solid = true;
    bool trigger = false;
    bool spin = false;
    bool bob = false;
    bool visible = true;
    bool tiles = false;
    bool glow = false;
    bool usable = false;
    bool movable = false;
};

struct MapDef {
    Vec3 sky{0.36f, 0.62f, 0.90f};
    Vec3 spawnFeet{0.0f, 0.1f, 6.0f};
    float spawnYaw = 0.0f;
    std::vector<Entity> entities;

    // Parses the .nxmap text format. Returns false and fills *err on error.
    bool parse(const char* text, std::string* err);
};
