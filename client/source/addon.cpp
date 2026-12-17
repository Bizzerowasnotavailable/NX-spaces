#include "addon.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <utility>

#include <minizip/unzip.h>

#include "logger.hpp"
#include "png_decode.hpp"

namespace {

constexpr size_t kMaxArchiveSize = 2 * 1024 * 1024;
constexpr size_t kMaxModelSize = 2 * 1024 * 1024;
constexpr size_t kMaxPngSize = 4 * 1024 * 1024;
constexpr size_t kMaxIniSize = 8 * 1024;

bool readEntry(unzFile zf, const char* name, size_t maxSize, bool required, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    int rc = unzLocateFile(zf, name, 1);
    if (rc != UNZ_OK) {
        if (!required) return true;
        if (err) *err = std::string("missing entry in add-on: ") + name;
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
        if (got == 0) break;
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

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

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

bool parseAddonIni(const std::vector<uint8_t>& data, AddonDef* addon, std::string* err) {
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    size_t pos = 0;
    int lineNo = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        ++lineNo;
        std::string line = trim(text.substr(pos, nl - pos));
        if (!line.empty() && line[0] != '#') {
            size_t eq = line.find('=');
            if (eq != std::string::npos) {
                std::string key = lowerAscii(trim(line.substr(0, eq)));
                std::string value = trim(line.substr(eq + 1));
                if (key == "title") {
                    if (!value.empty()) addon->title = value.substr(0, 48);
                } else if (key == "author") {
                    addon->author = value.substr(0, 40);
                } else if (key == "version") {
                    addon->version = value.substr(0, 20);
                } else if (key == "description") {
                    addon->description = value.substr(0, 320);
                } else if (key == "solid") {
                    std::string v = lowerAscii(value);
                    if (v == "true" || v == "1" || v == "yes" || v == "on") {
                        addon->solid = true;
                    } else if (v == "false" || v == "0" || v == "no" || v == "off") {
                        addon->solid = false;
                    } else {
                        if (err) {
                            std::ostringstream os;
                            os << "addon.ini line " << lineNo << ": solid must be true or false";
                            *err = os.str();
                        }
                        return false;
                    }
                }
            }
        }
        if (nl == text.size()) break;
        pos = nl + 1;
    }
    return true;
}

} // namespace

bool loadAddon(const char* zipPath, AddonDef* out, std::string* err) {
    if (!zipPath || !out) {
        if (err) *err = "invalid add-on arguments";
        return false;
    }

    LOG_INFO("opening add-on: %s", zipPath);
    {
        FILE* probe = fopen(zipPath, "rb");
        if (probe) {
            if (fseek(probe, 0, SEEK_END) == 0) {
                long sizeL = ftell(probe);
                if (sizeL > static_cast<long>(kMaxArchiveSize)) {
                    fclose(probe);
                    if (err) *err = std::string("add-on file is too large (max 2 MB): ") + zipPath;
                    return false;
                }
            }
            fclose(probe);
        }
    }
    unzFile zf = unzOpen(zipPath);
    if (!zf) {
        if (err) *err = std::string("could not open add-on: ") + zipPath;
        return false;
    }

    std::vector<uint8_t> model;
    std::vector<uint8_t> ini;
    std::vector<uint8_t> icon;
    bool ok = readEntry(zf, "model.nxmodel", kMaxModelSize, true, &model, err) &&
              readEntry(zf, "addon.ini", kMaxIniSize, false, &ini, err) &&
              readEntry(zf, "icon.png", kMaxPngSize, false, &icon, err);
    unzClose(zf);
    if (!ok) return false;

    AddonDef addon;
    addon.sourcePath = zipPath;
    addon.name = zipPath;
    size_t slash = addon.name.find_last_of("/\\");
    if (slash != std::string::npos) addon.name = addon.name.substr(slash + 1);
    if (addon.name.size() > 8 && addon.name.substr(addon.name.size() - 8) == ".nxaddon") {
        addon.name = addon.name.substr(0, addon.name.size() - 8);
    }

    std::string modelErr;
    if (!parseModelText(model.data(), model.size(), &addon.boxes, &addon.boundsCenter, &addon.half, &modelErr)) {
        if (err) *err = "model.nxmodel: " + modelErr;
        return false;
    }
    if (!ini.empty()) {
        if (!parseAddonIni(ini, &addon, err)) return false;
    }
    if (addon.title.empty()) {
        addon.title = prettyName(addon.name);
        if (addon.title.empty()) addon.title = "Untitled Add-on";
    }

    if (!icon.empty()) {
        std::vector<uint8_t> decoded;
        uint32_t iconW = 0, iconH = 0;
        std::string pngErr;
        if (!decodePng(icon.data(), icon.size(), &decoded, &iconW, &iconH, &pngErr)) {
            if (err) *err = "icon.png: " + pngErr;
            return false;
        }
        if (iconW != iconH) {
            if (err) *err = "icon.png must be square";
            return false;
        }
        if (iconW == kAddonIconSize && iconH == kAddonIconSize) {
            addon.iconRgba = std::move(decoded);
        } else {
            resizeRgba(decoded, iconW, iconH, &addon.iconRgba, kAddonIconSize, kAddonIconSize);
        }
        roundIconCorners(&addon.iconRgba, kAddonIconSize, 40.0f);
        addon.hasIcon = true;
    }

    LOG_INFO("add-on '%s': title '%s', %d boxes, solid %s, icon %s",
             addon.name.c_str(), addon.title.c_str(), static_cast<int>(addon.boxes.size()),
             addon.solid ? "yes" : "no", addon.hasIcon ? "present" : "placeholder");
    *out = std::move(addon);
    return true;
}
