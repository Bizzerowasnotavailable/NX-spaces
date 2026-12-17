#include "hub.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "logger.hpp"
#include "ui_font.hpp"

namespace {

struct Color {
    float r, g, b, a;
};

// Dark, soft palette with one warm accent.
constexpr Color kBg{0.054f, 0.071f, 0.110f, 1.0f};
constexpr Color kFooter{0.062f, 0.081f, 0.124f, 1.0f};
constexpr Color kSurface{0.082f, 0.106f, 0.157f, 1.0f};
constexpr Color kSurfaceSelected{0.110f, 0.143f, 0.210f, 1.0f};
constexpr Color kSurfaceHigh{0.125f, 0.165f, 0.243f, 1.0f};
constexpr Color kKeyBg{0.155f, 0.200f, 0.286f, 1.0f};
constexpr Color kLine{0.125f, 0.163f, 0.235f, 1.0f};
constexpr Color kIconTile{0.066f, 0.088f, 0.136f, 1.0f};
constexpr Color kAccent{1.0f, 0.557f, 0.306f, 1.0f};
constexpr Color kAccentSoft{0.36f, 0.21f, 0.14f, 1.0f};
constexpr Color kTeal{0.341f, 0.855f, 0.776f, 1.0f};
constexpr Color kBlue{0.471f, 0.678f, 0.980f, 1.0f};
constexpr Color kPurple{0.635f, 0.553f, 0.965f, 1.0f};
constexpr Color kPink{0.937f, 0.518f, 0.722f, 1.0f};
constexpr Color kWhite{0.941f, 0.961f, 0.988f, 1.0f};
constexpr Color kTextDim{0.616f, 0.678f, 0.792f, 1.0f};
constexpr Color kTextFaint{0.416f, 0.482f, 0.604f, 1.0f};
constexpr Color kDarkText{0.082f, 0.063f, 0.047f, 1.0f};
constexpr Color kScrim{0.0f, 0.0f, 0.0f, 0.62f};

constexpr float kScreenW = 1280.0f;
constexpr float kScreenH = 720.0f;

float toClipX(float x) { return x * (2.0f / kScreenW) - 1.0f; }
float toClipY(float y) { return 1.0f - y * (2.0f / kScreenH); }

void pushQuad(std::vector<UiVertex>* out, float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c) {
    float x0 = toClipX(x);
    float y0 = toClipY(y);
    float x1 = toClipX(x + w);
    float y1 = toClipY(y + h);
    UiVertex a{x0, y0, u0, v0, c.r, c.g, c.b, c.a};
    UiVertex b{x1, y0, u1, v0, c.r, c.g, c.b, c.a};
    UiVertex d{x1, y1, u1, v1, c.r, c.g, c.b, c.a};
    UiVertex e{x0, y1, u0, v1, c.r, c.g, c.b, c.a};
    out->push_back(a);
    out->push_back(b);
    out->push_back(d);
    out->push_back(a);
    out->push_back(d);
    out->push_back(e);
}

std::string cleanText(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '\n' || c == '\r' || c == '\t') {
            out.push_back(' ');
        } else if (c < 32) {
            continue;
        } else if (c >= 127) {
            // Replace each UTF-8 sequence with one placeholder, since the
            // bitmap font covers printable ASCII only.
            if ((c & 0xC0) != 0x80) out.push_back('?');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

const ui_font::Glyph& glyphFor(int setIdx, unsigned char uc) {
    if (setIdx < 0 || setIdx >= ui_font::kNumSets) setIdx = ui_font::kBody;
    if (uc < ui_font::kFirstChar || uc > ui_font::kLastChar) uc = '?';
    return ui_font::kSets[setIdx].glyphs[uc - ui_font::kFirstChar];
}

float textWidth(const std::string& s, int setIdx) {
    float w = 0.0f;
    for (unsigned char ch : s) {
        w += glyphFor(setIdx, ch).advance;
    }
    return w;
}

// Fit text to maxWidth, adding "..." when clipped.
std::string fitText(const std::string& s, int setIdx, float maxWidth) {
    if (maxWidth <= 0.0f) return std::string();
    if (textWidth(s, setIdx) <= maxWidth) return s;
    const float dotsW = textWidth("...", setIdx);
    if (dotsW > maxWidth) return std::string();
    std::string out;
    float w = 0.0f;
    for (unsigned char ch : s) {
        float adv = glyphFor(setIdx, ch).advance;
        if (w + adv + dotsW > maxWidth) break;
        out.push_back(static_cast<char>(ch));
        w += adv;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "...";
}

struct Canvas {
    UiFrame* frame = nullptr;

    void rect(float x, float y, float w, float h, Color c, bool front = false) {
        std::vector<UiVertex>* list = front ? &frame->front : &frame->back;
        pushQuad(list, x, y, w, h, ui_font::kWhiteU0, ui_font::kWhiteV0, ui_font::kWhiteU1, ui_font::kWhiteV1, c);
    }

    // Filled rounded rectangle, built as a triangle fan in the vertex list.
    void roundRect(float x, float y, float w, float h, float radius, Color c, bool front = false) {
        if (w <= 0.0f || h <= 0.0f) return;
        if (radius < 0.0f) radius = 0.0f;
        if (radius > w * 0.5f) radius = w * 0.5f;
        if (radius > h * 0.5f) radius = h * 0.5f;
        std::vector<UiVertex>* out = front ? &frame->front : &frame->back;

        struct Pt {
            float x, y;
        };
        Pt ring[4 * 6 + 1];
        int n = 0;
        const int seg = 5;
        const float pi = 3.14159265358979323846f;

        auto addArc = [&](float cx, float cy, float startDeg) {
            for (int i = 0; i <= seg; ++i) {
                float a = (startDeg + (90.0f * static_cast<float>(i) / static_cast<float>(seg))) * pi / 180.0f;
                ring[n++] = {cx + cosf(a) * radius, cy + sinf(a) * radius};
            }
        };
        // Clockwise from the top-left corner.
        addArc(x + radius, y + radius, 180.0f);
        addArc(x + w - radius, y + radius, 270.0f);
        addArc(x + w - radius, y + h - radius, 0.0f);
        addArc(x + radius, y + h - radius, 90.0f);

        const float u = ui_font::kWhiteU0;
        const float v = ui_font::kWhiteV0;
        UiVertex center{toClipX(x + w * 0.5f), toClipY(y + h * 0.5f), u, v, c.r, c.g, c.b, c.a};
        for (int i = 0; i < n; ++i) {
            const Pt& p0 = ring[i];
            const Pt& p1 = ring[(i + 1) % n];
            UiVertex a{toClipX(p0.x), toClipY(p0.y), u, v, c.r, c.g, c.b, c.a};
            UiVertex b{toClipX(p1.x), toClipY(p1.y), u, v, c.r, c.g, c.b, c.a};
            out->push_back(center);
            out->push_back(a);
            out->push_back(b);
        }
    }

    void pill(float x, float y, float w, float h, Color c, bool front = false) {
        roundRect(x, y, w, h, h * 0.5f, c, front);
    }

    void roundOutline(float x, float y, float w, float h, float radius, float thickness, Color fill, Color border) {
        roundRect(x - thickness, y - thickness, w + thickness * 2.0f, h + thickness * 2.0f, radius + thickness, border);
        roundRect(x, y, w, h, radius, fill);
    }

    void icon(float x, float y, float w, float h, uint32_t textureIndex) {
        UiIconBatch batch;
        batch.textureIndex = textureIndex;
        pushQuad(&batch.verts, x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, Color{1.0f, 1.0f, 1.0f, 1.0f});
        frame->icons.push_back(std::move(batch));
    }

    void glyph(unsigned char uc, float x, float y, int setIdx, Color c) {
        const ui_font::Glyph& g = glyphFor(setIdx, uc);
        if (g.w == 0 || g.h == 0) return;
        float u0 = static_cast<float>(g.x) / static_cast<float>(ui_font::kAtlasW);
        float v0 = static_cast<float>(g.y) / static_cast<float>(ui_font::kAtlasH);
        float u1 = static_cast<float>(g.x + g.w) / static_cast<float>(ui_font::kAtlasW);
        float v1 = static_cast<float>(g.y + g.h) / static_cast<float>(ui_font::kAtlasH);
        pushQuad(&frame->front, x, y, static_cast<float>(g.w), static_cast<float>(g.h), u0, v0, u1, v1, c);
    }

    void text(float x, float y, const std::string& s, int setIdx, Color c) {
        int pen = static_cast<int>(lroundf(x));
        int top = static_cast<int>(lroundf(y));
        for (unsigned char ch : s) {
            const ui_font::Glyph& g = glyphFor(setIdx, ch);
            if (g.w != 0 && g.h != 0) {
                glyph(ch, static_cast<float>(pen + g.xoff), static_cast<float>(top + g.yoff), setIdx, c);
            }
            pen += g.advance;
        }
    }
};

void textRight(Canvas& c, float rightX, float y, const std::string& s, int setIdx, Color col) {
    c.text(rightX - textWidth(s, setIdx), y, s, setIdx, col);
}

void textCentered(Canvas& c, float centerX, float y, const std::string& s, int setIdx, Color col) {
    c.text(centerX - textWidth(s, setIdx) * 0.5f, y, s, setIdx, col);
}

// Draw text so its capital letters sit vertically centered on centerY.
void textVCentered(Canvas& c, float x, float centerY, const std::string& s, int setIdx, Color col) {
    int size = ui_font::kSets[setIdx].size;
    c.text(x, centerY - static_cast<float>(lroundf(size * 0.70f)), s, setIdx, col);
}

void textCenteredPill(Canvas& c, float x, float y, float w, float h, const std::string& s, int setIdx, Color col) {
    textVCentered(c, x + (w - textWidth(s, setIdx)) * 0.5f, y + h * 0.5f, s, setIdx, col);
}

std::string lowerAscii(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::string trimText(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && s[a] == ' ') ++a;
    size_t b = s.size();
    while (b > a && s[b - 1] == ' ') --b;
    return s.substr(a, b - a);
}

std::vector<std::string> wrapLines(const std::string& raw, int setIdx, float maxWidth, int maxLines) {
    std::vector<std::string> lines;
    if (maxWidth < 8.0f || maxLines <= 0) return lines;
    std::string text = cleanText(raw);
    std::vector<std::string> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        size_t start = i;
        while (i < text.size() && text[i] != ' ') ++i;
        if (i > start) words.push_back(text.substr(start, i - start));
    }

    std::string cur;
    for (const std::string& word : words) {
        std::string w = word;
        while (textWidth(w, setIdx) > maxWidth && w.size() > 1) {
            size_t take = w.size();
            while (take > 1 && textWidth(w.substr(0, take), setIdx) > maxWidth) --take;
            if (!cur.empty()) {
                lines.push_back(cur);
                cur.clear();
            }
            lines.push_back(w.substr(0, take));
            w = w.substr(take);
        }
        if (w.empty()) continue;
        std::string candidate = cur.empty() ? w : cur + " " + w;
        if (textWidth(candidate, setIdx) <= maxWidth) {
            cur = candidate;
        } else {
            if (!cur.empty()) lines.push_back(cur);
            cur = w;
        }
    }
    if (!cur.empty()) lines.push_back(cur);

    if (static_cast<int>(lines.size()) > maxLines) {
        lines.resize(static_cast<size_t>(maxLines));
        lines.back() = fitText(lines.back() + " ...", setIdx, maxWidth);
    }
    return lines;
}

// One item in the merged local + online list.
struct HubItem {
    bool installed = false;
    bool fromSd = false;
    int localIndex = -1;
    int remoteIndex = -1;
    std::string id;
    std::string title;
    std::string author;
    std::string version;
    std::string description;
};

std::vector<HubItem> buildItems(const Catalog& catalog, const OnlineCatalog::Status& online, const std::string& query) {
    std::vector<HubItem> items;
    const std::string q = lowerAscii(trimText(query));
    auto matches = [&](const HubItem& item) {
        if (q.empty()) return true;
        if (lowerAscii(item.title).find(q) != std::string::npos) return true;
        if (lowerAscii(item.author).find(q) != std::string::npos) return true;
        if (lowerAscii(item.description).find(q) != std::string::npos) return true;
        if (lowerAscii(item.id).find(q) != std::string::npos) return true;
        return false;
    };

    std::vector<std::string> installedNames;
    for (int i = 0; i < static_cast<int>(catalog.entries.size()); ++i) {
        const CatalogEntry& entry = catalog.entries[i];
        HubItem item;
        item.installed = true;
        item.fromSd = entry.fromSd;
        item.localIndex = i;
        item.id = entry.pack.name;
        item.title = entry.pack.title;
        item.author = entry.pack.author;
        item.version = entry.pack.version;
        item.description = entry.pack.description;
        installedNames.push_back(lowerAscii(entry.pack.name));
        if (matches(item)) {
            items.push_back(std::move(item));
        }
    }

    for (int i = 0; i < static_cast<int>(online.games.size()); ++i) {
        const RemoteGame& game = online.games[i];
        const std::string idLower = lowerAscii(game.id);
        bool have = false;
        for (const std::string& name : installedNames) {
            if (name == idLower) {
                have = true;
                break;
            }
        }
        if (have) continue;
        HubItem item;
        item.installed = false;
        item.remoteIndex = i;
        item.id = game.id;
        item.title = game.title;
        item.author = game.author;
        item.version = game.version;
        item.description = game.description;
        if (matches(item)) {
            items.push_back(std::move(item));
        }
    }
    return items;
}

std::string sourceLabel(const HubItem& item) {
    if (!item.installed) return "Online";
    return item.fromSd ? "SD card" : "Built in";
}

Color sourceColor(const HubItem& item) {
    if (!item.installed) return kTeal;
    return item.fromSd ? kBlue : kTextFaint;
}

Color placeholderColor(const std::string& id) {
    unsigned h = 2166136261u;
    for (unsigned char c : id) {
        h ^= c;
        h *= 16777619u;
    }
    static const Color palette[] = {
        {0.227f, 0.510f, 0.702f, 1.0f},
        {0.235f, 0.573f, 0.541f, 1.0f},
        {0.427f, 0.345f, 0.694f, 1.0f},
        {0.678f, 0.388f, 0.278f, 1.0f},
        {0.624f, 0.310f, 0.478f, 1.0f},
        {0.259f, 0.463f, 0.686f, 1.0f},
    };
    return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

std::string initialsFor(const std::string& title) {
    std::string t = cleanText(title);
    std::string out;
    bool newWord = true;
    for (unsigned char c : t) {
        if (c == ' ') {
            newWord = true;
            continue;
        }
        if (newWord && out.size() < 2) {
            out.push_back(static_cast<char>(std::toupper(c)));
            newWord = false;
        }
    }
    if (out.empty()) return "?";
    return out;
}

float drawPillButton(Canvas& c, float rightX, float y, const std::string& label, const std::string& key, bool active, Color labelCol) {
    const float h = 38.0f;
    const float pad = 16.0f;
    const float gap = 10.0f;
    float keyW = std::max(28.0f, textWidth(key, ui_font::kSmall) + 16.0f);
    float labelW = textWidth(label, ui_font::kBody);
    float w = pad + labelW + gap + keyW + pad;
    float x = rightX - w;
    Color bg = active ? kAccent : kSurfaceHigh;
    Color fg = active ? kDarkText : labelCol;
    c.roundRect(x, y, w, h, h * 0.5f, bg);
    textVCentered(c, x + pad, y + h * 0.5f, label, ui_font::kBody, fg);
    Color keyBg = active ? Color{0.98f, 0.84f, 0.74f, 1.0f} : kKeyBg;
    Color keyFg = active ? kDarkText : kTextDim;
    c.roundRect(x + w - pad - keyW, y + (h - 26.0f) * 0.5f, keyW, 26.0f, 8.0f, keyBg);
    textCenteredPill(c, x + w - pad - keyW, y + (h - 26.0f) * 0.5f, keyW, 26.0f, key, ui_font::kSmall, keyFg);
    return x;
}

int onlineCount(const OnlineCatalog::Status& online, const Catalog& catalog) {
    std::vector<std::string> installedNames;
    for (const CatalogEntry& e : catalog.entries) installedNames.push_back(lowerAscii(e.pack.name));
    int count = 0;
    for (const RemoteGame& game : online.games) {
        bool have = false;
        for (const std::string& name : installedNames) {
            if (name == lowerAscii(game.id)) {
                have = true;
                break;
            }
        }
        if (!have) ++count;
    }
    return count;
}

std::string pillLabelForStatus(const OnlineCatalog::Status& online) {
    if (online.downloading) return "Downloading";
    if (online.indexState == OnlineCatalog::IndexState::Loading) return "Checking";
    return "Check online";
}

void drawHeader(Canvas& c, int activeTab, int itemCount, const Catalog& catalog,
                const OnlineCatalog::Status& online, const std::string& query) {
    // Logo mark.
    c.roundRect(48, 20, 44, 44, 14, kAccent);
    textCentered(c, 70, 15, "N", ui_font::kTitle, kDarkText);
    c.text(106, 14, "NX-spaces", ui_font::kTitle, kWhite);
    c.text(108, 55, "Content Hub", ui_font::kBody, kTextDim);

    // Right buttons: Search, then Check online.
    const std::string onlineLabel = pillLabelForStatus(online);
    float onlineRight = kScreenW - 48.0f;
    bool onlineBusy = online.indexState == OnlineCatalog::IndexState::Loading || online.downloading;
    float onlineX = drawPillButton(c, onlineRight, 22, onlineLabel, "X", false, onlineBusy ? kTeal : kWhite);
    std::string searchLabel = "Search";
    bool searchActive = !query.empty();
    if (searchActive) {
        searchLabel = "Search: " + fitText(cleanText(query), ui_font::kBody, 150.0f);
    }
    drawPillButton(c, onlineX - 12.0f, 22, searchLabel, "Y", searchActive, kWhite);

    // Status line under the buttons.
    std::string status;
    Color statusCol = kTextFaint;
    if (!online.notice.empty()) {
        status = fitText(cleanText(online.notice), ui_font::kSmall, 520.0f);
        statusCol = online.noticeError ? kAccent : kTeal;
    } else if (online.indexState == OnlineCatalog::IndexState::Loading) {
        status = "Checking the content repo...";
        statusCol = kTeal;
    } else if (online.downloading) {
        status = "Downloading " + fitText(cleanText(online.downloadTitle), ui_font::kSmall, 420.0f);
        statusCol = kTeal;
    } else if (online.indexState == OnlineCatalog::IndexState::Ready) {
        int fresh = onlineCount(online, catalog);
        if (fresh > 0) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%d new game%s online", fresh, fresh == 1 ? "" : "s");
            status = buf;
            statusCol = kTeal;
        } else {
            status = "Online catalog is up to date";
            statusCol = kTextFaint;
        }
    } else if (online.indexState == OnlineCatalog::IndexState::Error) {
        status = "Online check failed - see log.txt";
        statusCol = kAccent;
    } else {
        status = "Offline";
        statusCol = kTextFaint;
    }
    if (!status.empty()) {
        textRight(c, kScreenW - 48.0f, 62, status, ui_font::kSmall, statusCol);
    }

    // Tabs row.
    struct TabDef {
        const char* name;
        const char* suffix;
    };
    char gamesSuffix[32];
    snprintf(gamesSuffix, sizeof(gamesSuffix), "%d", itemCount);
    TabDef tabs[Hub::kNumTabs] = {
        {"Games", gamesSuffix},
        {"Maps", "Soon"},
        {"Add-ons", "Soon"},
    };
    float x = 48.0f;
    for (int i = 0; i < Hub::kNumTabs; ++i) {
        bool active = i == activeTab;
        std::string label = tabs[i].name;
        float w = 32.0f + textWidth(label, ui_font::kBody);
        if (tabs[i].suffix && tabs[i].suffix[0]) {
            w += 10.0f + textWidth(tabs[i].suffix, ui_font::kSmall);
        }
        Color bg = active ? kAccent : kSurface;
        Color fg = active ? kDarkText : kTextDim;
        Color suffixCol = active ? kDarkText : kTextFaint;
        c.roundRect(x, 100, w, 36, 18, bg);
        textVCentered(c, x + 16, 118, label, ui_font::kBody, fg);
        if (tabs[i].suffix && tabs[i].suffix[0]) {
            textVCentered(c, x + 16 + textWidth(label, ui_font::kBody) + 10.0f, 119,
                          tabs[i].suffix, ui_font::kSmall, suffixCol);
        }
        x += w + 10.0f;
    }

    (void)activeTab;
}

void drawGameCard(Canvas& c, const HubItem& item, float x, float y, bool selected) {
    const float w = hub_layout::kCardW;
    const float h = hub_layout::kCardH;

    if (selected) {
        c.roundRect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, 22.0f, kAccent);
        c.roundRect(x, y, w, h, 20.0f, kSurfaceSelected);
    } else {
        c.roundRect(x, y, w, h, 20.0f, kSurface);
    }

    // Icon tile.
    const float tileX = x + 18.0f;
    const float tileY = y + 20.0f;
    const float tileSize = 96.0f;
    if (item.installed) {
        c.roundRect(tileX - 4.0f, tileY - 4.0f, tileSize + 8.0f, tileSize + 8.0f, 20.0f, kIconTile);
        c.icon(tileX, tileY, tileSize, tileSize, static_cast<uint32_t>(item.localIndex + 1));
    } else {
        c.roundRect(tileX, tileY, tileSize, tileSize, 22.0f, placeholderColor(item.id));
        std::string initials = initialsFor(item.title);
        textCentered(c, tileX + tileSize * 0.5f, tileY + 31.0f, initials, ui_font::kTitle, kWhite);
    }

    // Source tag under the icon.
    {
        std::string tag = sourceLabel(item);
        float tagW = textWidth(tag, ui_font::kSmall) + 20.0f;
        c.roundRect(tileX, y + 134.0f, tagW, 26.0f, 13.0f, kSurfaceHigh);
        textCenteredPill(c, tileX, y + 134.0f, tagW, 26.0f, tag, ui_font::kSmall, sourceColor(item));
    }

    // Text column.
    const float tx = x + 132.0f;
    const float textW = w - 132.0f - 18.0f;
    std::string title = item.title.empty() ? "Untitled game" : cleanText(item.title);
    std::vector<std::string> titleLines = wrapLines(title, ui_font::kLabel, textW, 2);
    if (titleLines.empty()) titleLines.push_back("Untitled game");
    float ty = y + 14.0f;
    for (size_t i = 0; i < titleLines.size(); ++i) {
        c.text(tx, ty, titleLines[i], ui_font::kLabel, kWhite);
        ty += 32.0f;
    }

    std::string author = item.author.empty() ? "Unknown creator" : cleanText(item.author);
    if (!item.version.empty()) author += "  /  v" + cleanText(item.version);
    c.text(tx, ty + 2.0f, fitText(author, ui_font::kBody, textW), ui_font::kBody, sourceColor(item));
    ty += 26.0f;

    std::string desc = item.description.empty() ? "No description." : cleanText(item.description);
    std::vector<std::string> descLines = wrapLines(desc, ui_font::kSmall, textW, 2);
    float dy = ty + 4.0f;
    for (const std::string& line : descLines) {
        c.text(tx, dy, line, ui_font::kSmall, kTextDim);
        dy += 22.0f;
    }
}

void drawEmptyState(Canvas& c, const std::string& query, const std::string& onlineHint) {
    c.roundRect(280, 236, 720, 236, 28, kSurface);
    if (!query.empty()) {
        textCentered(c, 640, 264, "No games match", ui_font::kTitle, kWhite);
        textCentered(c, 640, 330, "\"" + fitText(cleanText(query), ui_font::kLabel, 560.0f) + "\"", ui_font::kLabel, kAccent);
        textCentered(c, 640, 396, "Press Y to edit the search, or B to clear it.", ui_font::kBody, kTextDim);
    } else {
        textCentered(c, 640, 264, "No games yet", ui_font::kTitle, kWhite);
        textCentered(c, 640, 332, onlineHint, ui_font::kBody, kTextDim);
        textCentered(c, 640, 368, "Or copy .nxgame files to sdmc:/switch/NX-spaces/games/", ui_font::kSmall, kTextFaint);
    }
}

void drawGamesTab(Canvas& c, const std::vector<HubItem>& items, int selected, int page,
                  const Catalog& catalog, const OnlineCatalog::Status& online, const std::string& query) {
    const int count = static_cast<int>(items.size());
    if (count == 0) {
        std::string hint = "Press X to check the online catalog for new games.";
        if (online.indexState == OnlineCatalog::IndexState::Loading) hint = "Checking the content repo...";
        else if (online.indexState == OnlineCatalog::IndexState::Ready) hint = "The online catalog has no new games right now.";
        drawEmptyState(c, query, hint);
    } else {
        int first = page * Hub::kPageSize;
        for (int slot = 0; slot < Hub::kPageSize; ++slot) {
            int idx = first + slot;
            if (idx >= count) break;
            int col = slot % Hub::kCols;
            int row = slot / Hub::kCols;
            float x = hub_layout::kStartX + static_cast<float>(col) * (hub_layout::kCardW + hub_layout::kGapX);
            float y = hub_layout::kStartY + static_cast<float>(row) * (hub_layout::kCardH + hub_layout::kGapY);
            drawGameCard(c, items[static_cast<size_t>(idx)], x, y, idx == selected);
        }
    }

    // Page or result count on the tab row, right aligned.
    if (count > 0) {
        int pages = (count + Hub::kPageSize - 1) / Hub::kPageSize;
        char info[64];
        if (!query.empty()) {
            snprintf(info, sizeof(info), "%d result%s  /  page %d of %d", count, count == 1 ? "" : "s",
                     page + 1, pages);
        } else {
            snprintf(info, sizeof(info), "Page %d of %d  /  %d game%s", page + 1, pages,
                     count, count == 1 ? "" : "s");
        }
        textRight(c, kScreenW - 48.0f, 107, info, ui_font::kSmall, kTextDim);
    }
    (void)catalog;
    (void)online;
}

void drawComingSoonTab(Canvas& c, int tab) {
    const char* name = tab == 1 ? "Maps" : "Add-ons";
    c.roundRect(240, 208, 800, 292, 30, kSurface);
    c.roundRect(240 + 36, 208 + 40, 64, 64, 20, tab == 1 ? kTeal : kPurple);
    textCentered(c, 240 + 68, 208 + 56, tab == 1 ? "M" : "A", ui_font::kTitle, kBg);
    c.text(376, 236, name, ui_font::kTitle, kWhite);
    float pillW = textWidth("Coming later", ui_font::kSmall) + 28.0f;
    c.roundRect(378, 296, pillW, 28, 14, kSurfaceHigh);
    textCenteredPill(c, 378, 296, pillW, 28, "Coming later", ui_font::kSmall, kTeal);
    const char* body = tab == 1
                           ? "Maps will let you browse and launch standalone map packs from the hub."
                           : "Add-ons will let you turn extra content on for the games you install.";
    c.text(378, 346, body, ui_font::kBody, kTextDim);
    c.text(378, 410, "Games are ready now. More tabs are on the roadmap.", ui_font::kBody, kTextFaint);
}

void drawFooter(Canvas& c, const std::vector<HubItem>& items, int selected, const Catalog& catalog, int tab) {
    c.rect(0, 588, kScreenW, 132, kFooter);
    c.rect(0, 588, kScreenW, 1, kLine);

    if (tab == 0) {
        if (selected >= 0 && selected < static_cast<int>(items.size())) {
            const HubItem& item = items[static_cast<size_t>(selected)];
            std::string title = item.title.empty() ? "Untitled game" : cleanText(item.title);
            c.text(48, 592, fitText(title, ui_font::kLabel, 880.0f), ui_font::kLabel, kWhite);

            std::string meta = "by " + std::string(item.author.empty() ? "Unknown creator" : cleanText(item.author));
            if (!item.version.empty()) meta += "  /  v" + cleanText(item.version);
            meta += "  /  " + sourceLabel(item);
            c.text(48, 623, fitText(meta, ui_font::kSmall, 900.0f), ui_font::kSmall, sourceColor(item));

            std::string desc = item.description.empty() ? "No description." : cleanText(item.description);
            std::vector<std::string> lines = wrapLines(desc, ui_font::kBody, 940.0f, 2);
            float dy = 640.0f;
            for (const std::string& line : lines) {
                c.text(48, dy, line, ui_font::kBody, kTextDim);
                dy += 23.0f;
            }
            if (catalog.failed > 0) {
                char skipped[64];
                snprintf(skipped, sizeof(skipped), "%d pack%s skipped - see log.txt", catalog.failed,
                         catalog.failed == 1 ? "" : "s");
                textRight(c, kScreenW - 48.0f, 623, skipped, ui_font::kSmall, kAccent);
            }

            std::string hintA = item.installed ? "A  Launch" : "A  Download";
            c.text(48, 692, "D-pad  Move     " + hintA + "     Y  Search     X  Check online     L / R  Page     ZL / ZR  Tab     +  Exit",
                   ui_font::kSmall, kTextFaint);
        } else {
            c.text(48, 602, "No games to show", ui_font::kLabel, kWhite);
            c.text(48, 640, "Check the online catalog with X, or copy packs to the SD card.", ui_font::kBody, kTextDim);
            c.text(48, 692, "D-pad  Move     Y  Search     X  Check online     ZL / ZR  Tab     +  Exit",
                   ui_font::kSmall, kTextFaint);
        }
    } else {
        c.text(48, 606, tab == 1 ? "Maps" : "Add-ons", ui_font::kLabel, kWhite);
        c.text(48, 644, "This tab is reserved for future content types.", ui_font::kBody, kTextDim);
        c.text(48, 692, "ZL / ZR  Tab     B  Back to Games     +  Exit", ui_font::kSmall, kTextFaint);
    }
    textRight(c, kScreenW - 48.0f, 692, "v0.3.1", ui_font::kSmall, kTextFaint);
}

void drawSearchOverlay(Canvas& c, const std::string& query, int kbRow, int kbCol) {
    c.rect(0, 0, kScreenW, kScreenH, kScrim, true);

    const float px = 120.0f;
    const float py = 322.0f;
    const float pw = 1040.0f;
    const float ph = 374.0f;
    c.roundRect(px, py, pw, ph, 28.0f, kSurface, true);

    // Search field.
    const float fx = px + 32.0f;
    const float fy = py + 22.0f;
    const float fw = pw - 64.0f;
    const float fh = 50.0f;
    c.roundRect(fx - 2.0f, fy - 2.0f, fw + 4.0f, fh + 4.0f, 27.0f, kAccent, true);
    c.roundRect(fx, fy, fw, fh, 25.0f, kBg, true);
    if (query.empty()) {
        textVCentered(c, fx + 22.0f, fy + fh * 0.5f, "Type to search games", ui_font::kBody, kTextFaint);
    } else {
        std::string shown = fitText(query, ui_font::kBody, fw - 150.0f);
        textVCentered(c, fx + 22.0f, fy + fh * 0.5f, shown, ui_font::kBody, kWhite);
        float cursorX = fx + 22.0f + textWidth(shown, ui_font::kBody) + 2.0f;
        c.roundRect(cursorX, fy + 14.0f, 2.0f, 22.0f, 1.0f, kAccent, true);
    }
    textRight(c, fx + fw - 20.0f, fy + 10.0f, "Y  Close", ui_font::kSmall, kTextFaint);

    // Keyboard grid: 9 columns, rows A-I, J-R, S-Z+0, 1-9, then Space / Delete / Done.
    const float gx = px + 32.0f;
    const float gy = py + 88.0f;
    const float gw = pw - 64.0f;
    const float colW = gw / 9.0f;
    const float rowH = 44.0f;
    const float gap = 8.0f;
    static const char* rows[4] = {
        "ABCDEFGHI",
        "JKLMNOPQR",
        "STUVWXYZ0",
        "123456789",
    };

    for (int row = 0; row < 5; ++row) {
        float ry = gy + static_cast<float>(row) * (rowH + gap);
        if (row < 4) {
            for (int col = 0; col < 9; ++col) {
                float kx = gx + static_cast<float>(col) * colW + gap * 0.5f;
                float kw = colW - gap;
                bool sel = row == kbRow && col == kbCol;
                c.roundRect(kx, ry, kw, rowH, 11.0f, sel ? kAccent : kKeyBg, true);
                std::string label(1, rows[row][col]);
                textCenteredPill(c, kx, ry, kw, rowH, label, ui_font::kBody, sel ? kDarkText : kWhite);
            }
        } else {
            struct WideKey {
                const char* label;
                int startCol;
                int span;
                const char* action;
            };
            WideKey keys[3] = {
                {"Space", 0, 6, "space"},
                {"Delete", 6, 2, "del"},
                {"Done", 8, 1, "done"},
            };
            for (const WideKey& key : keys) {
                float kx = gx + static_cast<float>(key.startCol) * colW + gap * 0.5f;
                float kw = colW * static_cast<float>(key.span) - gap;
                bool sel = false;
                if (kbRow == 4) {
                    if (key.startCol == 0) sel = kbCol <= 5;
                    else if (key.startCol == 6) sel = kbCol >= 6 && kbCol <= 7;
                    else sel = kbCol == 8;
                }
                c.roundRect(kx, ry, kw, rowH, 11.0f, sel ? kAccent : kKeyBg, true);
                textCenteredPill(c, kx, ry, kw, rowH, key.label, ui_font::kBody, sel ? kDarkText : kWhite);
            }
        }
    }
    textCentered(c, kScreenW * 0.5f, 668.0f, "A  Type     B  Delete     X  Clear     Y  Close", ui_font::kSmall, kTextFaint);
}

} // namespace

void Hub::reset(const Catalog& catalog) {
    int count = static_cast<int>(catalog.entries.size());
    if (selected_ >= count) selected_ = count > 0 ? count - 1 : 0;
    if (selected_ < 0) selected_ = 0;
    if (tab_ < 0 || tab_ >= kNumTabs) tab_ = 0;
    searchOpen_ = false;
    for (int i = 0; i < 4; ++i) {
        prevHeld_[i] = 0;
        heldFrames_[i] = 0;
    }
    prevTabL_ = prevTabR_ = prevAccept_ = prevBack_ = prevSearch_ = prevOnline_ = false;
    LOG_INFO("hub: reset with %d local pack(s)", static_cast<int>(catalog.entries.size()));
}

void Hub::focusPack(const std::string& packName, const Catalog& catalog, const OnlineCatalog::Status& online) {
    std::vector<HubItem> items = buildItems(catalog, online, query_);
    const std::string want = lowerAscii(packName);
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items[static_cast<size_t>(i)].installed && lowerAscii(items[static_cast<size_t>(i)].id) == want) {
            selected_ = i;
            return;
        }
    }
}

bool Hub::dirPulse(int dir, bool held) {
    bool fire = false;
    if (held) {
        if (!prevHeld_[dir]) {
            fire = true;
            heldFrames_[dir] = 0;
        } else {
            ++heldFrames_[dir];
            if (heldFrames_[dir] >= 22 && ((heldFrames_[dir] - 22) % 5) == 0) {
                fire = true;
            }
        }
    } else {
        heldFrames_[dir] = 0;
    }
    prevHeld_[dir] = held ? 1 : 0;
    return fire;
}

HubAction Hub::update(const PadState& pad, const Catalog& catalog, const OnlineCatalog::Status& online) {
    HubAction action;
    uint64_t buttons = padGetButtonsDown(&pad);
    uint64_t held = padGetButtons(&pad);
    if (buttons & HidNpadButton_Plus) {
        action.quit = true;
        return action;
    }

    bool tabL = (buttons & HidNpadButton_ZL) != 0;
    bool tabR = (buttons & HidNpadButton_ZR) != 0;
    bool accept = (buttons & HidNpadButton_A) != 0;
    bool back = (buttons & HidNpadButton_B) != 0;
    bool searchBtn = (buttons & HidNpadButton_Y) != 0;
    bool onlineBtn = (buttons & HidNpadButton_X) != 0;

    // Left stick navigation with repeat, plus D-pad.
    HidAnalogStickState stick = padGetStickPos(&pad, 0);
    float sx = static_cast<float>(stick.x) / 32767.0f;
    float sy = static_cast<float>(stick.y) / 32767.0f;
    bool upHeld = (held & HidNpadButton_Up) != 0 || sy > 0.55f;
    bool downHeld = (held & HidNpadButton_Down) != 0 || sy < -0.55f;
    bool leftHeld = (held & HidNpadButton_Left) != 0 || sx < -0.55f;
    bool rightHeld = (held & HidNpadButton_Right) != 0 || sx > 0.55f;
    bool up = dirPulse(0, upHeld);
    bool down = dirPulse(1, downHeld);
    bool left = dirPulse(2, leftHeld);
    bool right = dirPulse(3, rightHeld);
    bool pageL = (buttons & HidNpadButton_L) != 0;
    bool pageR = (buttons & HidNpadButton_R) != 0;

    // Search keyboard overlay captures input while it is open.
    if (searchOpen_) {
        static const int kRowCols[5] = {9, 9, 9, 9, 9};
        if (left && kbCol_ > 0) --kbCol_;
        if (right && kbCol_ + 1 < kRowCols[kbRow_]) ++kbCol_;
        if (up && kbRow_ > 0) --kbRow_;
        if (down && kbRow_ < 4) ++kbRow_;

        auto appendChar = [&](char ch) {
            if (query_.size() >= 28) return;
            if (ch == ' ' && (query_.empty() || query_.back() == ' ')) return;
            query_.push_back(ch);
            selected_ = 0;
        };
        auto backspace = [&]() {
            if (!query_.empty()) {
                query_.pop_back();
                selected_ = 0;
            }
        };

        if (accept) {
            static const char* rows[4] = {
                "ABCDEFGHI",
                "JKLMNOPQR",
                "STUVWXYZ0",
                "123456789",
            };
            if (kbRow_ < 4) {
                appendChar(rows[kbRow_][kbCol_]);
            } else if (kbCol_ <= 5) {
                appendChar(' ');
            } else if (kbCol_ <= 7) {
                backspace();
            } else {
                searchOpen_ = false;
            }
        }
        if (back) backspace();
        if (onlineBtn) query_.clear();
        if (searchBtn) searchOpen_ = false;
        prevAccept_ = accept;
        prevBack_ = back;
        prevSearch_ = searchBtn;
        prevOnline_ = onlineBtn;
        prevTabL_ = tabL;
        prevTabR_ = tabR;
        return action;
    }

    // Normal hub input.
    if (tabL && !prevTabL_) {
        tab_ = (tab_ + kNumTabs - 1) % kNumTabs;
        selected_ = 0;
        searchOpen_ = false;
    }
    if (tabR && !prevTabR_) {
        tab_ = (tab_ + 1) % kNumTabs;
        selected_ = 0;
        searchOpen_ = false;
    }
    prevTabL_ = tabL;
    prevTabR_ = tabR;

    if (searchBtn && !prevSearch_) {
        searchOpen_ = true;
        kbRow_ = 0;
        kbCol_ = 0;
    }
    if (onlineBtn && !prevOnline_) {
        action.refreshOnline = true;
    }
    if (!query_.empty() && back && !prevBack_) {
        query_.clear();
        selected_ = 0;
    }

    std::vector<HubItem> items = buildItems(catalog, online, query_);
    const int count = static_cast<int>(items.size());
    if (selected_ >= count) selected_ = count > 0 ? count - 1 : 0;
    if (selected_ < 0) selected_ = 0;

    if (tab_ == 0) {
        if (count > 0) {
            int page = selected_ / kPageSize;
            if (down) {
                int row = selected_ / kCols;
                int col = selected_ % kCols;
                if (row + 1 < kRows) {
                    int next = (row + 1) * kCols + col;
                    if (next < count) selected_ = next;
                }
            }
            if (up) {
                int row = selected_ / kCols;
                int col = selected_ % kCols;
                if (row > 0) {
                    selected_ = (row - 1) * kCols + col;
                }
            }
            if (right) {
                int row = selected_ / kCols;
                int col = selected_ % kCols;
                if (col + 1 < kCols) {
                    int next = row * kCols + col + 1;
                    if (next < count) selected_ = next;
                }
            }
            if (left) {
                int row = selected_ / kCols;
                int col = selected_ % kCols;
                if (col > 0) {
                    selected_ = row * kCols + col - 1;
                }
            }
            if (pageL && page > 0) {
                selected_ = (page - 1) * kPageSize;
            }
            if (pageR) {
                int pages = (count + kPageSize - 1) / kPageSize;
                if (page + 1 < pages) {
                    selected_ = (page + 1) * kPageSize;
                }
            }
        }
        if (accept && !prevAccept_ && count > 0) {
            const HubItem& item = items[static_cast<size_t>(selected_)];
            if (item.installed) {
                if (item.localIndex >= 0 && item.localIndex < static_cast<int>(catalog.entries.size()) &&
                    catalog.entries[item.localIndex].mapOk) {
                    action.launch = true;
                    action.packIndex = item.localIndex;
                }
            } else {
                action.download = true;
                action.remoteIndex = item.remoteIndex;
            }
        }
    } else {
        if ((back && !prevBack_) || (accept && !prevAccept_)) {
            tab_ = 0;
            selected_ = 0;
        }
    }

    prevAccept_ = accept;
    prevBack_ = back;
    prevSearch_ = searchBtn;
    prevOnline_ = onlineBtn;
    return action;
}

void Hub::buildFrame(const Catalog& catalog, const OnlineCatalog::Status& online, UiFrame* frame) const {
    frame->back.clear();
    frame->icons.clear();
    frame->front.clear();

    Canvas c;
    c.frame = frame;

    std::vector<HubItem> items = buildItems(catalog, online, query_);
    const int count = static_cast<int>(items.size());
    int selected = selected_;
    if (selected >= count) selected = count > 0 ? count - 1 : 0;
    if (selected < 0) selected = 0;
    int page = selected / kPageSize;

    drawHeader(c, tab_, count, catalog, online, query_);
    if (tab_ == 0) {
        drawGamesTab(c, items, selected, page, catalog, online, query_);
    } else {
        drawComingSoonTab(c, tab_);
    }
    drawFooter(c, items, selected, catalog, tab_);
    if (searchOpen_) {
        drawSearchOverlay(c, query_, kbRow_, kbCol_);
    }
}
