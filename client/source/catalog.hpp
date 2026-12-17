#pragma once

#include <string>
#include <vector>

#include "game_pack.hpp"
#include "map.hpp"

struct CatalogEntry {
    GamePack pack;
    MapDef map;
    int boxCount = 0;
    int triggerCount = 0;
    bool fromSd = false;
    bool mapOk = false;
};

// The installed content library shown on the hub.
// Scans the bundled ROMFS pack plus sdmc:/switch/NX-spaces/games/*.nxgame.
struct Catalog {
    static constexpr int kMaxEntries = 64;

    std::vector<CatalogEntry> entries;
    int failed = 0;

    // Rebuilds the library. Returns the number of valid entries.
    int scan();
};
