#pragma once

#include <string>
#include <vector>

#include "addon.hpp"
#include "game_pack.hpp"
#include "map.hpp"
#include "skin.hpp"

struct CatalogEntry {
    GamePack pack;
    MapDef map;
    int boxCount = 0;
    int triggerCount = 0;
    bool fromSd = false;
    bool mapOk = false;
};

struct MapEntry {
    std::string name;        // file name without directory and .nxmap
    std::string sourcePath;
    std::string title;
    std::string author;
    std::string version;
    std::string description;
    MapDef map;
    int boxCount = 0;
    int triggerCount = 0;
    bool fromSd = false;
};

struct AddonEntry {
    AddonDef def;
    bool fromSd = false;
    int iconSlot = 0;  // filled by the client when hub icons are uploaded; 0 = placeholder
};

struct SkinEntry {
    SkinDef def;
    bool fromSd = false;
    int iconSlot = 0;  // filled by the client when hub icons are uploaded; 0 = placeholder
};

// The installed content library shown on the hub.
// Scans bundled ROMFS content plus SD card games, maps, add-ons, and skins.
struct Catalog {
    static constexpr int kMaxEntries = 64;
    static constexpr int kMaxMaps = 32;

    std::vector<CatalogEntry> entries;  // activities (.nxgame)
    std::vector<MapEntry> maps;         // sandbox maps (.nxmap)
    std::vector<AddonEntry> addons;     // add-on models (.nxaddon)
    std::vector<SkinEntry> skins;       // player skins (.nxskin)
    int failed = 0;
    int mapFailed = 0;
    int addonFailed = 0;
    int skinFailed = 0;

    // Rebuilds the library. Returns the number of valid activity entries.
    int scan();
};
