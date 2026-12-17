#include "catalog.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <utility>
#include <vector>

#include "logger.hpp"

namespace {

bool hasExt(const std::string& name, const char* ext) {
    size_t len = strlen(ext);
    if (name.size() <= len) return false;
    std::string tail = name.substr(name.size() - len);
    for (char& c : tail) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return tail == ext;
}

std::string prettyName(const std::string& name) {
    std::string out;
    bool cap = true;
    for (char ch : name) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c == '_' || c == '-' || c == '.') {
            out += ' ';
            cap = true;
        } else {
            out += static_cast<char>(cap ? std::toupper(c) : std::tolower(c));
            cap = false;
        }
    }
    size_t a = 0;
    while (a < out.size() && out[a] == ' ') ++a;
    size_t b = out.size();
    while (b > a && out[b - 1] == ' ') --b;
    return out.substr(a, b - a);
}

std::vector<std::string> listDir(const char* dirPath, const char* ext) {
    std::vector<std::string> names;
    DIR* dir = opendir(dirPath);
    if (!dir) return names;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name = ent->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (hasExt(name, ext)) names.push_back(name);
    }
    closedir(dir);
    std::sort(names.begin(), names.end());
    return names;
}

bool readTextFile(const std::string& path, size_t maxSize, std::string* out, std::string* err) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        if (err) *err = "could not open file";
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        if (err) *err = "could not seek file";
        return false;
    }
    long sizeL = ftell(f);
    rewind(f);
    if (sizeL <= 0) {
        fclose(f);
        if (err) *err = "file is empty";
        return false;
    }
    if (static_cast<size_t>(sizeL) > maxSize) {
        fclose(f);
        if (err) *err = "file is too large";
        return false;
    }
    out->resize(static_cast<size_t>(sizeL));
    size_t got = fread(&(*out)[0], 1, out->size(), f);
    fclose(f);
    if (got != out->size()) {
        if (err) *err = "short read";
        return false;
    }
    return true;
}

std::string fileStem(const std::string& fileName, size_t extLen) {
    if (fileName.size() > extLen) return fileName.substr(0, fileName.size() - extLen);
    return fileName;
}

} // namespace

int Catalog::scan() {
    entries.clear();
    maps.clear();
    addons.clear();
    skins.clear();
    failed = 0;
    mapFailed = 0;
    addonFailed = 0;
    skinFailed = 0;

    auto addPack = [this](const std::string& path, bool fromSd) {
        if (static_cast<int>(entries.size()) >= kMaxEntries) {
            LOG_WARN("catalog: entry limit reached (%d); skipping %s", kMaxEntries, path.c_str());
            return;
        }
        CatalogEntry entry;
        std::string err;
        if (!loadGamePack(path.c_str(), &entry.pack, &err)) {
            LOG_ERROR("catalog: pack failed (%s): %s", path.c_str(), err.c_str());
            ++failed;
            return;
        }
        if (!entry.map.parse(entry.pack.mapText.c_str(), &err)) {
            LOG_ERROR("catalog: pack '%s' has a bad map: %s", entry.pack.name.c_str(), err.c_str());
            ++failed;
            return;
        }
        for (const Entity& e : entry.map.entities) {
            if (e.trigger) ++entry.triggerCount;
            else ++entry.boxCount;
        }
        entry.fromSd = fromSd;
        entry.mapOk = true;
        LOG_INFO("catalog: added activity '%s' (%s, %d boxes, %d triggers)",
                 entry.pack.title.c_str(), fromSd ? "SD" : "built-in", entry.boxCount, entry.triggerCount);
        entries.push_back(std::move(entry));
    };

    // Bundled base game.
    addPack("romfs:/games/base_sandbox.nxgame", false);

    // SD card packs, sorted by file name.
    std::vector<std::string> sdGames = listDir(NXSPACES_GAMES_DIR, ".nxgame");
    if (sdGames.empty()) {
        LOG_INFO("catalog: no SD game packs in %s", NXSPACES_GAMES_DIR);
    }
    for (const std::string& name : sdGames) {
        addPack(std::string(NXSPACES_GAMES_DIR) + "/" + name, true);
    }

    // Standalone maps: bundled romfs:/maps/*.nxmap, then SD card maps.
    auto addMap = [this](const std::string& path, const std::string& fileName, bool fromSd) {
        if (static_cast<int>(maps.size()) >= kMaxMaps) {
            LOG_WARN("catalog: map limit reached (%d); skipping %s", kMaxMaps, path.c_str());
            return;
        }
        std::string text;
        std::string err;
        if (!readTextFile(path, 2 * 1024 * 1024, &text, &err)) {
            LOG_ERROR("catalog: map failed (%s): %s", path.c_str(), err.c_str());
            ++mapFailed;
            return;
        }
        MapEntry entry;
        entry.name = fileStem(fileName, 6);
        entry.sourcePath = path;
        entry.fromSd = fromSd;
        if (!entry.map.parse(text.c_str(), &err)) {
            LOG_ERROR("catalog: map '%s' has a bad map: %s", path.c_str(), err.c_str());
            ++mapFailed;
            return;
        }
        for (const Entity& e : entry.map.entities) {
            if (e.trigger) ++entry.triggerCount;
            else ++entry.boxCount;
        }
        if (!fromSd && entry.name == "construct") {
            entry.title = "Construct";
            entry.author = "NX-spaces team";
            entry.version = "0.1.0";
            entry.description = "Large open concrete yard and half-built warehouse with stairs, walkways, barriers, and movable crates you can grab with A.";
        } else {
            entry.title = prettyName(entry.name);
            if (entry.title.empty()) entry.title = "Untitled Map";
            entry.author.clear();
            entry.version.clear();
            entry.description = fromSd ? "Sandbox map from the SD card." : "Built-in sandbox map.";
        }
        LOG_INFO("catalog: added map '%s' (%s, %d boxes, %d triggers)",
                 entry.title.c_str(), fromSd ? "SD" : "built-in", entry.boxCount, entry.triggerCount);
        maps.push_back(std::move(entry));
    };

    for (const std::string& name : listDir("romfs:/maps", ".nxmap")) {
        addMap(std::string("romfs:/maps/") + name, name, false);
    }
    for (const std::string& name : listDir(NXSPACES_MAPS_DIR, ".nxmap")) {
        addMap(std::string(NXSPACES_MAPS_DIR) + "/" + name, name, true);
    }

    // Add-ons: bundled romfs:/addons/*.nxaddon, then SD card add-ons.
    auto addAddon = [this](const std::string& path, bool fromSd) {
        if (static_cast<int>(addons.size()) >= MAX_ADDONS) {
            LOG_WARN("catalog: add-on limit reached (%d); skipping %s", MAX_ADDONS, path.c_str());
            return;
        }
        AddonEntry entry;
        std::string err;
        if (!loadAddon(path.c_str(), &entry.def, &err)) {
            LOG_ERROR("catalog: add-on failed (%s): %s", path.c_str(), err.c_str());
            ++addonFailed;
            return;
        }
        entry.fromSd = fromSd;
        entry.iconSlot = 0;
        LOG_INFO("catalog: added add-on '%s' (%s, %d boxes)",
                 entry.def.title.c_str(), fromSd ? "SD" : "built-in", static_cast<int>(entry.def.boxes.size()));
        addons.push_back(std::move(entry));
    };

    for (const std::string& name : listDir("romfs:/addons", ".nxaddon")) {
        addAddon(std::string("romfs:/addons/") + name, false);
    }
    for (const std::string& name : listDir(NXSPACES_ADDONS_DIR, ".nxaddon")) {
        addAddon(std::string(NXSPACES_ADDONS_DIR) + "/" + name, true);
    }

    // Player skins: bundled romfs:/skins/*.nxskin, then SD card skins.
    auto addSkin = [this](const std::string& path, bool fromSd) {
        if (static_cast<int>(skins.size()) >= MAX_SKINS) {
            LOG_WARN("catalog: skin limit reached (%d); skipping %s", MAX_SKINS, path.c_str());
            return;
        }
        SkinEntry entry;
        std::string err;
        if (!loadSkin(path.c_str(), &entry.def, &err)) {
            LOG_ERROR("catalog: skin failed (%s): %s", path.c_str(), err.c_str());
            ++skinFailed;
            return;
        }
        entry.fromSd = fromSd;
        entry.iconSlot = 0;
        LOG_INFO("catalog: added skin '%s' (%s, %d boxes)",
                 entry.def.title.c_str(), fromSd ? "SD" : "built-in", static_cast<int>(entry.def.boxes.size()));
        skins.push_back(std::move(entry));
    };

    for (const std::string& name : listDir("romfs:/skins", ".nxskin")) {
        addSkin(std::string("romfs:/skins/") + name, false);
    }
    for (const std::string& name : listDir(NXSPACES_SKINS_DIR, ".nxskin")) {
        addSkin(std::string(NXSPACES_SKINS_DIR) + "/" + name, true);
    }

    LOG_INFO("catalog: scan done, %d activity(s), %d map(s), %d add-on(s), %d skin(s); failed %d/%d/%d/%d",
             static_cast<int>(entries.size()), static_cast<int>(maps.size()), static_cast<int>(addons.size()),
             static_cast<int>(skins.size()), failed, mapFailed, addonFailed, skinFailed);
    return static_cast<int>(entries.size());
}
