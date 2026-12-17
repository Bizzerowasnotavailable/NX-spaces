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

constexpr Color kBgPanel{0.075f, 0.105f, 0.165f, 0.96f};
constexpr Color kHeader{0.043f, 0.063f, 0.105f, 1.0f};
constexpr Color kCard{0.086f, 0.122f, 0.192f, 1.0f};
constexpr Color kCardSelected{0.125f, 0.180f, 0.275f, 1.0f};
constexpr Color kBorder{0.176f, 0.235f, 0.337f, 1.0f};
constexpr Color kBorderSoft{0.137f, 0.192f, 0.286f, 1.0f};
constexpr Color kAccent{1.0f, 0.541f, 0.239f, 1.0f};
constexpr Color kAccentSoft{0.941f, 0.435f, 0.157f, 1.0f};
constexpr Color kTeal{0.224f, 0.839f, 0.769f, 1.0f};
constexpr Color kWhite{0.95f, 0.97f, 1.0f, 1.0f};
constexpr Color kTextDim{0.62f, 0.69f, 0.80f, 1.0f};
constexpr Color kTextFaint{0.42f, 0.49f, 0.61f, 1.0f};
constexpr Color kDarkText{0.043f, 0.055f, 0.082f, 1.0f};
constexpr Color kIconBg{0.055f, 0.078f, 0.125f, 1.0f};
constexpr Color kBadgeSd{0.10f, 0.25f, 0.24f, 1.0f};
constexpr Color kBadgeBuiltin{0.13f, 0.17f, 0.27f, 1.0f};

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

struct Canvas {
    UiFrame* frame = nullptr;

    void rect(float x, float y, float w, float h, Color c) {
        pushQuad(&frame->back, x, y, w, h, ui_font::kWhiteU0, ui_font::kWhiteV0, ui_font::kWhiteU1, ui_font::kWhiteV1, c);
    }

    void rectFront(float x, float y, float w, float h, Color c) {
        pushQuad(&frame->front, x, y, w, h, ui_font::kWhiteU0, ui_font::kWhiteV0, ui_font::kWhiteU1, ui_font::kWhiteV1, c);
    }

    void icon(float x, float y, float w, float h, uint32_t textureIndex) {
        UiIconBatch batch;
        batch.textureIndex = textureIndex;
        pushQuad(&batch.verts, x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, Color{1.0f, 1.0f, 1.0f, 1.0f});
        frame->icons.push_back(std::move(batch));
    }

    void glyph(char ch, float x, float y, float scale, Color c) {
        unsigned char uc = static_cast<unsigned char>(ch);
        if (uc < ui_font::kFirstChar || uc > ui_font::kLastChar) {
            uc = '?';
        }
        int idx = uc - ui_font::kFirstChar;
        int col = idx % ui_font::kCols;
        int row = idx / ui_font::kCols;
        float u0 = static_cast<float>(col * ui_font::kCellW) / static_cast<float>(ui_font::kAtlasW);
        float u1 = static_cast<float>((col + 1) * ui_font::kCellW) / static_cast<float>(ui_font::kAtlasW);
        float v0 = static_cast<float>(row * ui_font::kCellH) / static_cast<float>(ui_font::kAtlasH);
        float v1 = static_cast<float>((row + 1) * ui_font::kCellH) / static_cast<float>(ui_font::kAtlasH);
        pushQuad(&frame->front, x, y, ui_font::kCellW * scale, ui_font::kCellH * scale, u0, v0, u1, v1, c);
    }

    void text(float x, float y, const std::string& s, float scale, Color c) {
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] != ' ') {
                glyph(s[i], x + static_cast<float>(i) * ui_font::kAdvance * scale, y, scale, c);
            }
        }
    }
};

float textWidth(const std::string& s, float scale) {
    if (s.empty()) return 0.0f;
    return (static_cast<float>(s.size() - 1) * ui_font::kAdvance + ui_font::kCellW) * scale;
}

void drawTextRight(Canvas& c, float rightX, float y, const std::string& s, float scale, Color col) {
    float w = textWidth(s, scale);
    c.text(rightX - w, y, s, scale, col);
}

void drawTextCentered(Canvas& c, float centerX, float y, const std::string& s, float scale, Color col) {
    float w = textWidth(s, scale);
    c.text(centerX - w * 0.5f, y, s, scale, col);
}

std::string upper(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

std::string truncate(const std::string& s, size_t maxChars) {
    if (s.size() <= maxChars) return s;
    if (maxChars <= 2) return s.substr(0, maxChars);
    return s.substr(0, maxChars - 2) + "..";
}

// Word wrap with hard splits for long words. Adds ".." when clipped.
std::vector<std::string> wrapLines(const std::string& text, size_t maxChars, size_t maxLines) {
    std::vector<std::string> lines;
    if (maxChars < 4 || maxLines == 0) return lines;
    std::string cur;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        size_t start = i;
        while (i < text.size() && text[i] != ' ') ++i;
        if (i == start) break;
        std::string word = text.substr(start, i - start);
        // Hard-split very long words.
        while (word.size() > maxChars) {
            if (!cur.empty()) {
                lines.push_back(cur);
                cur.clear();
            }
            lines.push_back(word.substr(0, maxChars));
            word = word.substr(maxChars);
        }
        if (word.empty()) continue;
        if (cur.empty()) {
            cur = word;
        } else if (cur.size() + 1 + word.size() <= maxChars) {
            cur += ' ';
            cur += word;
        } else {
            lines.push_back(cur);
            cur = word;
        }
    }
    if (!cur.empty()) lines.push_back(cur);

    if (lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() = truncate(lines.back(), maxChars);
    }
    return lines;
}

void drawPanel(Canvas& c, float x, float y, float w, float h, Color fill, Color border, float borderW = 2.0f) {
    c.rect(x, y, w, h, border);
    c.rect(x + borderW, y + borderW, w - borderW * 2.0f, h - borderW * 2.0f, fill);
}

void drawHeader(Canvas& c) {
    c.rect(0, 0, kScreenW, 86, kHeader);
    c.rect(0, 86, kScreenW, 4, kAccent);
    c.rect(48, 20, 8, 46, kAccent);
    c.text(68, 10, "NX-SPACES", 2.0f, kWhite);
    c.text(386, 42, "CONTENT HUB", 1.0f, kTeal);
    drawTextRight(c, kScreenW - 48, 26, "OFFLINE SANDBOX PLATFORM", 1.0f, kTextDim);
    drawTextRight(c, kScreenW - 48, 52, "V0.2.2", 1.0f, kTextFaint);
}

void drawFooter(Canvas& c, const CatalogEntry* selected, int failed, int tab) {
    c.rect(0, 580, kScreenW, 140, kHeader);
    c.rect(0, 580, kScreenW, 2, kBorder);
    if (tab == 0) {
        if (selected) {
            c.text(48, 588, truncate(upper(selected->pack.title), 46), 1.0f, kWhite);
            std::string meta = "BY ";
            meta += selected->pack.author.empty() ? "UNKNOWN AUTHOR" : upper(selected->pack.author);
            if (!selected->pack.version.empty()) {
                meta += "  V";
                meta += upper(selected->pack.version);
            }
            meta += selected->fromSd ? "  /  SD CARD" : "  /  BUILT-IN";
            drawTextRight(c, kScreenW - 48, 588, meta, 1.0f, kTeal);

            std::string desc = selected->pack.description.empty()
                                   ? "A user content pack. Map and Lua script are included in the .nxgame file."
                                   : selected->pack.description;
            c.text(48, 616, truncate(upper(desc), 68), 1.0f, kTextDim);
            char stats[96];
            snprintf(stats, sizeof(stats), "%d BOX%s  %d TRIGGER%s", selected->boxCount,
                     selected->boxCount == 1 ? "" : "ES", selected->triggerCount,
                     selected->triggerCount == 1 ? "" : "S");
            c.text(48, 644, stats, 1.0f, kTextFaint);
        } else {
            c.text(48, 588, "NO GAMES INSTALLED", 1.0f, kWhite);
            c.text(48, 616, "Put .nxgame packs in sdmc:/switch/NX-spaces/games/ and reboot.", 1.0f, kTextDim);
        }
        if (failed > 0) {
            char msg[96];
            snprintf(msg, sizeof(msg), "%d PACK(S) SKIPPED - CHECK LOG.TXT", failed);
            drawTextRight(c, kScreenW - 48, 644, msg, 1.0f, kAccent);
        }
        c.text(48, 674, "D-PAD: MOVE   L/R: PAGE   ZL/ZR: TAB   A: LAUNCH   +: EXIT", 1.0f, kTextFaint);
    } else {
        c.text(48, 588, tab == 1 ? "MAPS" : "ADD-ONS", 1.0f, kWhite);
        c.text(48, 616, "THIS TAB IS RESERVED FOR FUTURE CONTENT TYPES.", 1.0f, kTextDim);
        c.text(48, 674, "ZL/ZR: TAB   B: BACK TO GAMES   +: EXIT", 1.0f, kTextFaint);
    }
}

void drawTabs(Canvas& c, int activeTab, int gameCount) {
    struct TabDef {
        const char* label;
        float w;
    };
    char games[48];
    snprintf(games, sizeof(games), "GAMES (%d)", gameCount);
    TabDef tabs[3] = {
        {games, 220.0f},
        {"MAPS  SOON", 220.0f},
        {"ADD-ONS  SOON", 250.0f},
    };
    float x = 48.0f;
    for (int i = 0; i < 3; ++i) {
        float w = tabs[i].w;
        bool active = i == activeTab;
        if (active) {
            c.rect(x, 98, w, 34, kAccent);
            c.text(x + 16, 98, tabs[i].label, 1.0f, kDarkText);
        } else {
            c.rect(x, 98, w, 34, kBorder);
            c.rect(x + 2, 100, w - 4, 28, kCard);
            c.text(x + 16, 98, tabs[i].label, 1.0f, kTextDim);
        }
        x += w + 12.0f;
    }
}

void drawGameCard(Canvas& c, const CatalogEntry& entry, int catalogIndex, float x, float y, bool selected) {
    float w = hub_layout::kCardW;
    float h = hub_layout::kCardH;

    // Shadow.
    c.rect(x + 5, y + 6, w, h, Color{0.02f, 0.03f, 0.055f, 0.55f});

    float borderW = selected ? 3.0f : 2.0f;
    Color border = selected ? kAccent : kBorderSoft;
    drawPanel(c, x, y, w, h, selected ? kCardSelected : kCard, border, borderW);

    if (selected) {
        c.rect(x + borderW, y + borderW, w - borderW * 2.0f, 4, kAccentSoft);
    }

    // Icon frame.
    const float iconX = x + 16.0f;
    const float iconY = y + 16.0f;
    const float iconSize = 96.0f;
    c.rect(iconX - 2, iconY - 2, iconSize + 4, iconSize + 4, selected ? kAccent : kBorder);
    c.rect(iconX, iconY, iconSize, iconSize, kIconBg);
    c.icon(iconX, iconY, iconSize, iconSize, static_cast<uint32_t>(catalogIndex + 1));

    // Text column.
    const float tx = x + 128.0f;
    const size_t chars = 14;
    std::vector<std::string> titleLines = wrapLines(upper(entry.pack.title), chars, 2);
    while (titleLines.size() < 2) titleLines.push_back("");
    c.text(tx, y + 10, titleLines[0], 1.0f, kWhite);
    c.text(tx, y + 38, titleLines[1], 1.0f, kWhite);

    std::string author = entry.pack.author.empty() ? "UNKNOWN AUTHOR" : upper(entry.pack.author);
    if (!entry.pack.version.empty()) author += " V" + upper(entry.pack.version);
    c.text(tx, y + 70, truncate(author, chars), 1.0f, kTeal);

    std::vector<std::string> descLines = wrapLines(entry.pack.description, chars, 2);
    if (descLines.empty()) descLines.push_back("NO DESCRIPTION");
    if (descLines.size() < 2) descLines.push_back("");
    c.text(tx, y + 100, descLines[0], 1.0f, kTextDim);
    c.text(tx, y + 126, descLines[1], 1.0f, kTextDim);

    // Source badge.
    std::string badge = entry.fromSd ? "SD CARD" : "BUILT-IN";
    float badgeW = textWidth(badge, 1.0f) + 18.0f;
    float badgeY = y + h - 30.0f;
    c.rect(iconX, badgeY, badgeW, 24, entry.fromSd ? kBadgeSd : kBadgeBuiltin);
    c.text(iconX + 9, badgeY - 6, badge, 1.0f, entry.fromSd ? kTeal : kTextDim);

    char count[32];
    snprintf(count, sizeof(count), "%02d", catalogIndex + 1);
    drawTextRight(c, x + w - 16, badgeY - 6, count, 1.0f, kTextFaint);
}

void drawGamesTab(Canvas& c, const Catalog& catalog, int selected) {
    const int count = static_cast<int>(catalog.entries.size());
    if (count == 0) {
        drawPanel(c, 140, 190, 1000, 300, kCard, kBorderSoft, 2.0f);
        drawTextCentered(c, 640, 230, "NO GAMES FOUND", 2.0f, kWhite);
        drawTextCentered(c, 640, 320, "DROP .NXGAME PACKS INTO SDMC:/SWITCH/NX-SPACES/GAMES/", 1.0f, kTextDim);
        drawTextCentered(c, 640, 350, "EACH PACK NEEDS ACTIVITY.PNG, MAP.NXMAP AND MAIN.LUA", 1.0f, kTextDim);
        return;
    }

    int page = selected / Hub::kPageSize;
    int first = page * Hub::kPageSize;
    for (int slot = 0; slot < Hub::kPageSize; ++slot) {
        int idx = first + slot;
        if (idx >= count) break;
        int col = slot % Hub::kCols;
        int row = slot / Hub::kCols;
        float x = hub_layout::kStartX + static_cast<float>(col) * (hub_layout::kCardW + hub_layout::kGapX);
        float y = hub_layout::kStartY + static_cast<float>(row) * (hub_layout::kCardH + hub_layout::kGapY);
        drawGameCard(c, catalog.entries[idx], idx, x, y, idx == selected);
    }

    int pages = (count + Hub::kPageSize - 1) / Hub::kPageSize;
    char pageText[48];
    snprintf(pageText, sizeof(pageText), "PAGE %d/%d  -  %d PACK%s", page + 1, pages, count, count == 1 ? "" : "S");
    drawTextRight(c, kScreenW - 48, 100, pageText, 1.0f, kTextDim);
}

void drawComingSoonTab(Canvas& c, int tab) {
    const char* name = tab == 1 ? "MAPS" : "ADD-ONS";
    drawPanel(c, 140, 186, 1000, 340, kCard, kBorderSoft, 2.0f);
    c.rect(140, 186, 1000, 4, kTeal);
    drawTextCentered(c, 640, 222, name, 2.0f, kWhite);
    drawTextCentered(c, 640, 316, "COMING LATER", 1.0f, kAccent);
    if (tab == 1) {
        drawTextCentered(c, 640, 366, "MAPS WILL LET YOU BROWSE AND LAUNCH STANDALONE MAP PACKS.", 1.0f, kTextDim);
        drawTextCentered(c, 640, 396, "THE HUB IS BUILT FOR MORE CONTENT TYPES THAN GAMES.", 1.0f, kTextDim);
    } else {
        drawTextCentered(c, 640, 366, "ADD-ONS WILL LET YOU ENABLE EXTRAS FOR INSTALLED GAMES.", 1.0f, kTextDim);
        drawTextCentered(c, 640, 396, "THE HUB IS BUILT FOR MORE CONTENT TYPES THAN GAMES.", 1.0f, kTextDim);
    }
    drawTextCentered(c, 640, 456, "USE GAMES NOW  -  MORE TABS ARE ON THE ROADMAP.", 1.0f, kTextFaint);
}

} // namespace

void Hub::reset(const Catalog& catalog) {
    // Keep the current selection when returning from a game; clamp it on rescan.
    int count = static_cast<int>(catalog.entries.size());
    if (selected_ >= count) selected_ = count > 0 ? count - 1 : 0;
    if (selected_ < 0) selected_ = 0;
    if (tab_ < 0 || tab_ >= kNumTabs) tab_ = 0;
    for (int i = 0; i < 4; ++i) {
        prevHeld_[i] = 0;
        heldFrames_[i] = 0;
    }
    prevTabL_ = prevTabR_ = prevAccept_ = prevBack_ = false;
    if (static_cast<int>(catalog.entries.size()) > selected_) {
        LOG_INFO("hub: reset with %d pack(s)", static_cast<int>(catalog.entries.size()));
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

HubAction Hub::update(const PadState& pad, const Catalog& catalog) {
    HubAction action;
    uint64_t buttons = padGetButtonsDown(&pad);
    uint64_t held = padGetButtons(&pad);
    if (buttons & HidNpadButton_Plus) {
        action.quit = true;
        return action;
    }

    bool tabL = (buttons & HidNpadButton_ZL) != 0;
    bool tabR = (buttons & HidNpadButton_ZR) != 0;
    if (tabL && !prevTabL_) {
        tab_ = (tab_ + kNumTabs - 1) % kNumTabs;
    }
    if (tabR && !prevTabR_) {
        tab_ = (tab_ + 1) % kNumTabs;
    }
    prevTabL_ = tabL;
    prevTabR_ = tabR;

    bool accept = (buttons & HidNpadButton_A) != 0;
    bool back = (buttons & HidNpadButton_B) != 0;

    // Left stick navigation with repeat, plus D-pad.
    float sx = 0.0f, sy = 0.0f;
    HidAnalogStickState stick = padGetStickPos(&pad, 0);
    sx = static_cast<float>(stick.x) / 32767.0f;
    sy = static_cast<float>(stick.y) / 32767.0f;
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

    const int count = static_cast<int>(catalog.entries.size());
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
        if (accept && !prevAccept_ && count > 0 && catalog.entries[selected_].mapOk) {
            action.launch = true;
            action.packIndex = selected_;
        }
    } else {
        if ((back && !prevBack_) || (accept && !prevAccept_)) {
            tab_ = 0;
        }
    }
    prevAccept_ = accept;
    prevBack_ = back;
    return action;
}

void Hub::buildFrame(const Catalog& catalog, UiFrame* frame) const {
    frame->back.clear();
    frame->icons.clear();
    frame->front.clear();

    Canvas c;
    c.frame = frame;

    drawHeader(c);
    drawTabs(c, tab_, static_cast<int>(catalog.entries.size()));

    const CatalogEntry* selected = nullptr;
    if (tab_ == 0) {
        if (!catalog.entries.empty() && selected_ >= 0 && selected_ < static_cast<int>(catalog.entries.size())) {
            selected = &catalog.entries[selected_];
        }
        drawGamesTab(c, catalog, selected_);
    } else {
        drawComingSoonTab(c, tab_);
    }
    drawFooter(c, selected, catalog.failed, tab_);
}
