#include "catalog.hpp"

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <string>
#include <vector>

#include "logger.hpp"

namespace {

bool hasNxgameExt(const std::string& name) {
    if (name.size() <= 7) return false;
    std::string ext = name.substr(name.size() - 7);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".nxgame";
}

} // namespace

int Catalog::scan() {
    entries.clear();
    failed = 0;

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
        LOG_INFO("catalog: added '%s' (%s, %d boxes, %d triggers)",
                 entry.pack.title.c_str(), fromSd ? "SD" : "built-in", entry.boxCount, entry.triggerCount);
        entries.push_back(std::move(entry));
    };

    // Bundled base game.
    addPack("romfs:/games/base_sandbox.nxgame", false);

    // SD card packs, sorted by file name.
    std::vector<std::string> sdNames;
    DIR* dir = opendir(NXSPACES_GAMES_DIR);
    if (dir) {
        struct dirent* ent = nullptr;
        while ((ent = readdir(dir)) != nullptr) {
            std::string name = ent->d_name;
            if (name.empty() || name[0] == '.') continue;
            if (hasNxgameExt(name)) {
                sdNames.push_back(name);
            }
        }
        closedir(dir);
    } else {
        LOG_INFO("catalog: no SD game folder yet (%s)", NXSPACES_GAMES_DIR);
    }
    std::sort(sdNames.begin(), sdNames.end());
    for (const std::string& name : sdNames) {
        addPack(std::string(NXSPACES_GAMES_DIR) + "/" + name, true);
    }

    LOG_INFO("catalog: scan done, %d valid pack(s), %d failed", static_cast<int>(entries.size()), failed);
    return static_cast<int>(entries.size());
}
