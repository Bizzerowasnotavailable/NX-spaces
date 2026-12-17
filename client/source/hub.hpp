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
    int packIndex = -1;
    bool refreshOnline = false;
    bool download = false;
    int remoteIndex = -1;
};

// Content hub state: tab selection, pack grid cursor, search overlay.
class Hub {
public:
    static constexpr int kNumTabs = 3;  // Games, Maps, Add-ons
    static constexpr int kCols = 3;
    static constexpr int kRows = 2;
    static constexpr int kPageSize = kCols * kRows;

    void reset(const Catalog& catalog);
    void focusPack(const std::string& packName, const Catalog& catalog, const OnlineCatalog::Status& online);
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
    int kbRow_ = 0;
    int kbCol_ = 0;
};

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
