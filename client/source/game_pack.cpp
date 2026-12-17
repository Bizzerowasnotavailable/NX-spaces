#include "game_pack.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

#include <minizip/unzip.h>

#include "logger.hpp"

namespace {

constexpr size_t kMaxPngSize = 4 * 1024 * 1024;
constexpr size_t kMaxMapSize = 2 * 1024 * 1024;
constexpr size_t kMaxLuaSize = 2 * 1024 * 1024;

bool readEntry(unzFile zf, const char* name, size_t maxSize, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    int rc = unzLocateFile(zf, name, 1);
    if (rc != UNZ_OK) {
        if (err) *err = std::string("missing entry in pack: ") + name;
        return false;
    }

    unz_file_info64 info;
    memset(&info, 0, sizeof(info));
    rc = unzGetCurrentFileInfo64(zf, &info, nullptr, 0, nullptr, 0, nullptr, 0);
    if (rc != UNZ_OK) {
        if (err) *err = std::string("could not read entry info: ") + name;
        return false;
    }
    if (info.uncompressed_size == 0) {
        if (err) *err = std::string("entry is empty: ") + name;
        return false;
    }
    if (info.uncompressed_size > maxSize) {
        if (err) *err = std::string("entry is too large: ") + name;
        return false;
    }

    rc = unzOpenCurrentFile(zf);
    if (rc != UNZ_OK) {
        if (err) *err = std::string("could not open entry: ") + name;
        return false;
    }

    out->resize(static_cast<size_t>(info.uncompressed_size));
    size_t total = 0;
    while (total < out->size()) {
        unsigned chunk = static_cast<unsigned>(out->size() - total);
        if (chunk > 16384) chunk = 16384;
        int got = unzReadCurrentFile(zf, out->data() + total, chunk);
        if (got < 0) {
            unzCloseCurrentFile(zf);
            if (err) *err = std::string("bad compressed data in entry: ") + name;
            return false;
        }
        if (got == 0) {
            break;
        }
        total += static_cast<size_t>(got);
    }
    unzCloseCurrentFile(zf);

    if (total != out->size()) {
        if (err) *err = std::string("entry size mismatch: ") + name;
        return false;
    }
    return true;
}

bool inspectPng(const std::vector<uint8_t>& data, uint32_t* w, uint32_t* h, std::string* err) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (data.size() < 33) {
        if (err) *err = "activity.png is too small to be a PNG";
        return false;
    }
    if (memcmp(data.data(), sig, 8) != 0) {
        if (err) *err = "activity.png is not a PNG file";
        return false;
    }
    if (memcmp(data.data() + 12, "IHDR", 4) != 0) {
        if (err) *err = "activity.png has no IHDR chunk";
        return false;
    }

    uint32_t width = (static_cast<uint32_t>(data[16]) << 24) |
                     (static_cast<uint32_t>(data[17]) << 16) |
                     (static_cast<uint32_t>(data[18]) << 8) |
                     static_cast<uint32_t>(data[19]);
    uint32_t height = (static_cast<uint32_t>(data[20]) << 24) |
                      (static_cast<uint32_t>(data[21]) << 16) |
                      (static_cast<uint32_t>(data[22]) << 8) |
                      static_cast<uint32_t>(data[23]);
    if (width == 0 || height == 0 || width > 2048 || height > 2048) {
        if (err) *err = "activity.png has unsupported dimensions (max 2048x2048)";
        return false;
    }
    if (width != height) {
        if (err) *err = "activity.png must be square";
        return false;
    }

    // Check that the file ends with an IEND chunk.
    bool hasIend = false;
    for (size_t i = 8; i + 12 <= data.size();) {
        uint32_t len = (static_cast<uint32_t>(data[i]) << 24) |
                       (static_cast<uint32_t>(data[i + 1]) << 16) |
                       (static_cast<uint32_t>(data[i + 2]) << 8) |
                       static_cast<uint32_t>(data[i + 3]);
        if (i + 12 + len > data.size()) {
            break;
        }
        if (memcmp(data.data() + i + 4, "IEND", 4) == 0) {
            hasIend = true;
            break;
        }
        i += 12 + len;
    }
    if (!hasIend) {
        if (err) *err = "activity.png is incomplete (no IEND chunk)";
        return false;
    }

    *w = width;
    *h = height;
    return true;
}

} // namespace

bool loadGamePack(const char* zipPath, GamePack* out, std::string* err) {
    if (!zipPath || !out) {
        if (err) *err = "invalid pack arguments";
        return false;
    }

    LOG_INFO("opening game pack: %s", zipPath);
    unzFile zf = unzOpen(zipPath);
    if (!zf) {
        if (err) *err = std::string("could not open pack: ") + zipPath;
        return false;
    }

    std::vector<uint8_t> png;
    std::vector<uint8_t> map;
    std::vector<uint8_t> lua;
    bool ok = readEntry(zf, "activity.png", kMaxPngSize, &png, err) &&
              readEntry(zf, "map.nxmap", kMaxMapSize, &map, err) &&
              readEntry(zf, "main.lua", kMaxLuaSize, &lua, err);
    unzClose(zf);
    if (!ok) {
        return false;
    }

    GamePack pack;
    pack.sourcePath = zipPath;
    pack.name = zipPath;
    size_t slash = pack.name.find_last_of("/\\");
    if (slash != std::string::npos) {
        pack.name = pack.name.substr(slash + 1);
    }
    if (pack.name.size() > 4 && pack.name.substr(pack.name.size() - 4) == ".nxgame") {
        pack.name = pack.name.substr(0, pack.name.size() - 4);
    }

    if (!inspectPng(png, &pack.iconWidth, &pack.iconHeight, err)) {
        return false;
    }
    pack.mapText.assign(reinterpret_cast<const char*>(map.data()), map.size());
    pack.luaText.assign(reinterpret_cast<const char*>(lua.data()), lua.size());

    LOG_INFO("pack '%s': activity.png %ux%u, map.nxmap %u bytes, main.lua %u bytes",
             pack.name.c_str(), pack.iconWidth, pack.iconHeight,
             static_cast<unsigned>(pack.mapText.size()),
             static_cast<unsigned>(pack.luaText.size()));
    *out = pack;
    return true;
}
