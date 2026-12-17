#pragma once

#include <string>
#include <vector>

#include "catalog.hpp"
#include "online.hpp"
#include "renderer.hpp"

// Result of one hub frame of input.
struct HubAction {
    bool launch = false;
    bool quit = false;
    bool launchMap = false;
    int packIndex = -1;  // activity index in catalog.entries
    int mapIndex = -1;   // map index in catalog.maps
    bool refreshOnline = false;
    bool download = false;
    RemoteKind remoteKind = RemoteKind::Game;
    int remoteIndex = -1;
    bool equipSkin = false;
    int skinIndex = -1;  // skin index in catalog.skins
};

// In-game HUD state (crosshair, spawn menu, toast).
struct HudState {
    bool sandbox = false;
    bool menuOpen = false;
    bool holding = false;
    int selectedAddon = 0;
    int spawnedTotal = 0;
    int spawnedByAddon[MAX_ADDONS] = {};
    std::string toast;
    bool toastError = false;
};

// Content hub state: tab selection, card grid cursor, search overlay.
class Hub {
public:
    static constexpr int kNumTabs = 4;  // Activities, Maps, Add-ons, You
    static constexpr int kTabActivities = 0;
    static constexpr int kTabMaps = 1;
    static constexpr int kTabAddons = 2;
    static constexpr int kTabYou = 3;
    static constexpr int kCols = 3;
    static constexpr int kRows = 2;
    static constexpr int kPageSize = kCols * kRows;

    void reset(const Catalog& catalog);
    void setEquippedSkin(const std::string& name) { equippedSkin_ = name; }
    void focusDownload(RemoteKind kind, const std::string& id, const Catalog& catalog,
                       const OnlineCatalog::Status& online);
    HubAction update(const PadState& pad, const Catalog& catalog, const OnlineCatalog::Status& online);
    void buildFrame(const Catalog& catalog, const OnlineCatalog::Status& online, UiFrame* frame) const;

    int selectedIndex() const { return selected_; }
    int tab() const { return tab_; }

private:
    bool dirPulse(int dir, bool held);

    int tab_ = 0;
    int selected_ = 0;
    int prevHeld_[4] = {0, 0, 0, 0};
    int heldFrames_[4] = {0, 0, 0, 0};
    bool prevTabL_ = false;
    bool prevTabR_ = false;
    bool prevAccept_ = false;
    bool prevBack_ = false;
    bool prevSearch_ = false;
    bool prevOnline_ = false;
    bool searchOpen_ = false;
    std::string query_;
    std::string equippedSkin_;
    int kbRow_ = 0;
    int kbCol_ = 0;
};

// Builds the in-game UI overlay: crosshair, spawn menu (maps only), and toast.
void buildGameHudFrame(const Catalog& catalog, const HudState& hud, UiFrame* frame);

// Card grid layout in 1280x720 logical pixels.
namespace hub_layout {
constexpr float kCols = 3.0f;
constexpr float kRows = 2.0f;
constexpr float kCardW = 376.0f;
constexpr float kCardH = 196.0f;
constexpr float kGapX = 24.0f;
constexpr float kGapY = 16.0f;
constexpr float kStartX = 52.0f;
constexpr float kStartY = 160.0f;
} // namespace hub_layout
