#include "skin.hpp"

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
        if (err) *err = std::string("missing entry in skin: ") + name;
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
    size_t a = 0;
    while (a < out.size() && out[a] == ' ') ++a;
    size_t b = out.size();
    while (b > a && out[b - 1] == ' ') --b;
    return out.substr(a, b - a);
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

bool parseSkinIni(const std::vector<uint8_t>& data, SkinDef* skin, std::string* err) {
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = trim(text.substr(pos, nl - pos));
        if (!line.empty() && line[0] != '#') {
            size_t eq = line.find('=');
            if (eq != std::string::npos) {
                std::string key = lowerAscii(trim(line.substr(0, eq)));
                std::string value = trim(line.substr(eq + 1));
                if (key == "title") {
                    if (!value.empty()) skin->title = value.substr(0, 48);
                } else if (key == "author") {
                    skin->author = value.substr(0, 40);
                } else if (key == "version") {
                    skin->version = value.substr(0, 20);
                } else if (key == "description") {
                    skin->description = value.substr(0, 320);
                }
            }
        }
        if (nl == text.size()) break;
        pos = nl + 1;
    }
    (void)err;
    return true;
}

} // namespace

bool loadSkin(const char* zipPath, SkinDef* out, std::string* err) {
    if (!zipPath || !out) {
        if (err) *err = "invalid skin arguments";
        return false;
    }

    LOG_INFO("opening skin: %s", zipPath);
    {
        FILE* probe = fopen(zipPath, "rb");
        if (probe) {
            if (fseek(probe, 0, SEEK_END) == 0) {
                long sizeL = ftell(probe);
                if (sizeL > static_cast<long>(kMaxArchiveSize)) {
                    fclose(probe);
                    if (err) *err = std::string("skin file is too large (max 2 MB): ") + zipPath;
                    return false;
                }
            }
            fclose(probe);
        }
    }
    unzFile zf = unzOpen(zipPath);
    if (!zf) {
        if (err) *err = std::string("could not open skin: ") + zipPath;
        return false;
    }

    std::vector<uint8_t> model;
    std::vector<uint8_t> ini;
    std::vector<uint8_t> icon;
    std::vector<std::vector<uint8_t>> textureBlobs;
    textureBlobs.resize(32);
    bool ok = readEntry(zf, "model.nxmodel", kMaxModelSize, true, &model, err) &&
              readEntry(zf, "skin.ini", kMaxIniSize, false, &ini, err) &&
              readEntry(zf, "icon.png", kMaxPngSize, false, &icon, err);
    if (ok) {
        // texture 0: prefer texture_0.png, fall back to legacy texture.png
        {
            std::vector<uint8_t> tmp;
            bool got = false;
            if (readEntry(zf, "texture_0.png", kMaxPngSize, false, &tmp, nullptr) && !tmp.empty()) got = true;
            if (!got) {
                tmp.clear();
                if (readEntry(zf, "texture.png", kMaxPngSize, false, &tmp, nullptr) && !tmp.empty()) got = true;
            }
            if (got) textureBlobs[0] = std::move(tmp);
        }
        for (int i = 1; i < 32; ++i) {
            char name[64];
            snprintf(name, sizeof(name), "texture_%d.png", i);
            std::vector<uint8_t> tmp;
            if (readEntry(zf, name, kMaxPngSize, false, &tmp, nullptr) && !tmp.empty()) {
                textureBlobs[i] = std::move(tmp);
            } else {
                break;
            }
        }
    }
    unzClose(zf);
    if (!ok) return false;

    SkinDef skin;
    skin.sourcePath = zipPath;
    skin.name = zipPath;
    size_t slash = skin.name.find_last_of("/\\");
    if (slash != std::string::npos) skin.name = skin.name.substr(slash + 1);
    if (skin.name.size() > 7 && skin.name.substr(skin.name.size() - 7) == ".nxskin") {
        skin.name = skin.name.substr(0, skin.name.size() - 7);
    }

    std::string modelErr;
    if (!parseModelText(model.data(), model.size(), &skin.boxes, &skin.boundsCenter, &skin.half, &modelErr)) {
        if (err) *err = "model.nxmodel: " + modelErr;
        return false;
    }
    {
        float minX = 1e30f, minY = 1e30f, minZ = 1e30f;
        float maxX = -1e30f, maxY = -1e30f, maxZ = -1e30f;
        for (const ModelBox& b : skin.boxes) {
            minX = std::min(minX, b.pos.x - b.half.x);
            maxX = std::max(maxX, b.pos.x + b.half.x);
            minY = std::min(minY, b.pos.y - b.half.y);
            maxY = std::max(maxY, b.pos.y + b.half.y);
            minZ = std::min(minZ, b.pos.z - b.half.z);
            maxZ = std::max(maxZ, b.pos.z + b.half.z);
        }
        if (minX < -kSkinMaxHorizontal || maxX > kSkinMaxHorizontal ||
            minZ < -kSkinMaxHorizontal || maxZ > kSkinMaxHorizontal ||
            minY < kSkinMinY || maxY > kSkinMaxY) {
            if (err) {
                *err = "model.nxmodel: skin bounds must stay within x/z -0.75..0.75 and y -0.01..2.2";
            }
            return false;
        }
    }
    if (!ini.empty()) {
        if (!parseSkinIni(ini, &skin, err)) return false;
    }
    if (skin.title.empty()) {
        skin.title = prettyName(skin.name);
        if (skin.title.empty()) skin.title = "Untitled Skin";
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
        if (iconW == kSkinIconSize && iconH == kSkinIconSize) {
            skin.iconRgba = std::move(decoded);
        } else {
            resizeRgba(decoded, iconW, iconH, &skin.iconRgba, kSkinIconSize, kSkinIconSize);
        }
        roundIconCorners(&skin.iconRgba, kSkinIconSize, 40.0f);
        skin.hasIcon = true;
    }

    for (int i = 0; i < 32; ++i) {
        if (textureBlobs[i].empty()) break;
        std::vector<uint8_t> decoded;
        uint32_t texW = 0, texH = 0;
        std::string pngErr;
        char label[32];
        snprintf(label, sizeof(label), "texture_%d.png", i);
        if (!decodePng(textureBlobs[i].data(), textureBlobs[i].size(), &decoded, &texW, &texH, &pngErr)) {
            if (err) *err = std::string(label) + ": " + pngErr;
            return false;
        }
        SkinDef::SkinTexture t;
        t.w = texW;
        t.h = texH;
        t.rgba = std::move(decoded);
        skin.textures.push_back(std::move(t));
    }
    // Clamp box textureIndex to valid range.
    for (ModelBox& b : skin.boxes) {
        if (b.textureIndex >= static_cast<int>(skin.textures.size())) {
            b.textureIndex = skin.textures.empty() ? -1 : static_cast<int>(skin.textures.size()) - 1;
        }
    }

    LOG_INFO("skin '%s': title '%s', %d boxes, icon %s, textures %d",
             skin.name.c_str(), skin.title.c_str(), static_cast<int>(skin.boxes.size()),
             skin.hasIcon ? "present" : "placeholder",
             static_cast<int>(skin.textures.size()));
    *out = std::move(skin);
    return true;
}

std::string loadEquippedSkinName() {
    FILE* f = fopen(NXSPACES_SKIN_FILE, "rb");
    if (!f) return std::string();
    char buf[128];
    size_t got = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[got] = '\0';
    std::string name(buf, got);
    size_t a = 0;
    while (a < name.size() && std::isspace(static_cast<unsigned char>(name[a]))) ++a;
    size_t b = name.size();
    while (b > a && std::isspace(static_cast<unsigned char>(name[b - 1]))) --b;
    return name.substr(a, b - a);
}

bool saveEquippedSkinName(const std::string& name) {
    FILE* f = fopen(NXSPACES_SKIN_FILE, "wb");
    if (!f) {
        LOG_ERROR("could not save equipped skin to %s", NXSPACES_SKIN_FILE);
        return false;
    }
    bool ok = fwrite(name.data(), 1, name.size(), f) == name.size();
    if (ok) ok = fputc('\n', f) != EOF;
    if (fclose(f) != 0) ok = false;
    if (!ok) LOG_ERROR("could not write equipped skin to %s", NXSPACES_SKIN_FILE);
    return ok;
}
