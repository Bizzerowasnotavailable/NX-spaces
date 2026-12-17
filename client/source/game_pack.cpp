#include "game_pack.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <minizip/unzip.h>

#include "logger.hpp"
#include "png_decode.hpp"

namespace {

constexpr size_t kMaxPngSize = 4 * 1024 * 1024;
constexpr size_t kMaxMapSize = 2 * 1024 * 1024;
constexpr size_t kMaxLuaSize = 2 * 1024 * 1024;
constexpr size_t kMaxIniSize = 8 * 1024;

bool readEntry(unzFile zf, const char* name, size_t maxSize, bool required, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    int rc = unzLocateFile(zf, name, 1);
    if (rc != UNZ_OK) {
        if (!required) return true;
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
        if (!required) return true;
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

std::string trim(const std::string& in) {
    size_t a = 0;
    while (a < in.size() && std::isspace(static_cast<unsigned char>(in[a]))) ++a;
    size_t b = in.size();
    while (b > a && std::isspace(static_cast<unsigned char>(in[b - 1]))) --b;
    return in.substr(a, b - a);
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
    return trim(out);
}

// Round the icon corners with alpha so square PNGs do not show white corners
// on the rounded hub cards. Radius is in pixels of the 256x256 icon.
void roundIconCorners(std::vector<uint8_t>* rgba, uint32_t size, float radius) {
    if (!rgba || rgba->size() < static_cast<size_t>(size) * size * 4) return;
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            float px = static_cast<float>(x) + 0.5f;
            float py = static_cast<float>(y) + 0.5f;
            float cx = px;
            if (cx < radius) cx = radius;
            if (cx > static_cast<float>(size) - radius) cx = static_cast<float>(size) - radius;
            float cy = py;
            if (cy < radius) cy = radius;
            if (cy > static_cast<float>(size) - radius) cy = static_cast<float>(size) - radius;
            float dx = px - cx;
            float dy = py - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            float coverage = radius + 0.5f - dist;
            if (coverage >= 1.0f) continue;
            if (coverage < 0.0f) coverage = 0.0f;
            size_t idx = (static_cast<size_t>(y) * size + x) * 4;
            (*rgba)[idx + 3] = static_cast<uint8_t>(static_cast<float>((*rgba)[idx + 3]) * coverage + 0.5f);
        }
    }
}

void parsePackIni(const std::vector<uint8_t>& data, GamePack* pack) {
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = trim(text.substr(pos, nl - pos));
        if (!line.empty() && line[0] != '#') {
            size_t eq = line.find('=');
            if (eq != std::string::npos) {
                std::string key = trim(line.substr(0, eq));
                std::string value = trim(line.substr(eq + 1));
                std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (key == "title" && !value.empty()) {
                    pack->title = value.substr(0, 48);
                    pack->hasTitle = true;
                } else if (key == "author") {
                    pack->author = value.substr(0, 40);
                } else if (key == "version") {
                    pack->version = value.substr(0, 20);
                } else if (key == "description") {
                    pack->description = value.substr(0, 320);
                }
            }
        }
        if (nl == text.size()) break;
        pos = nl + 1;
    }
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
    std::vector<uint8_t> ini;
    bool ok = readEntry(zf, "activity.png", kMaxPngSize, true, &png, err) &&
              readEntry(zf, "map.nxmap", kMaxMapSize, true, &map, err) &&
              readEntry(zf, "main.lua", kMaxLuaSize, true, &lua, err) &&
              readEntry(zf, "pack.ini", kMaxIniSize, false, &ini, err);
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
    if (pack.name.size() > 7 && pack.name.substr(pack.name.size() - 7) == ".nxgame") {
        pack.name = pack.name.substr(0, pack.name.size() - 7);
    }

    uint32_t iconW = 0, iconH = 0;
    std::vector<uint8_t> decoded;
    if (!decodePng(png.data(), png.size(), &decoded, &iconW, &iconH, err)) {
        if (err) *err = std::string("activity.png: ") + *err;
        return false;
    }
    if (iconW != iconH) {
        if (err) *err = "activity.png must be square";
        return false;
    }
    pack.iconWidth = iconW;
    pack.iconHeight = iconH;
    if (iconW == kPackIconSize && iconH == kPackIconSize) {
        pack.iconRgba = std::move(decoded);
    } else {
        resizeRgba(decoded, iconW, iconH, &pack.iconRgba, kPackIconSize, kPackIconSize);
    }
    roundIconCorners(&pack.iconRgba, kPackIconSize, 40.0f);

    pack.mapText.assign(reinterpret_cast<const char*>(map.data()), map.size());
    pack.luaText.assign(reinterpret_cast<const char*>(lua.data()), lua.size());
    if (!ini.empty()) {
        parsePackIni(ini, &pack);
    }
    if (!pack.hasTitle) {
        pack.title = prettyName(pack.name);
        if (pack.title.empty()) pack.title = "Untitled Game";
    }

    LOG_INFO("pack '%s': title '%s', icon %ux%u, map.nxmap %u bytes, main.lua %u bytes, pack.ini %s",
             pack.name.c_str(), pack.title.c_str(), pack.iconWidth, pack.iconHeight,
             static_cast<unsigned>(pack.mapText.size()),
             static_cast<unsigned>(pack.luaText.size()),
             ini.empty() ? "none" : "present");
    *out = std::move(pack);
    return true;
}
