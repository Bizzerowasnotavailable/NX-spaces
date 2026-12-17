#pragma once

#include <string>
#include <vector>

#include "catalog.hpp"
#include "renderer.hpp"

// Result of one hub frame of input.
struct HubAction {
    bool launch = false;
    bool quit = false;
    int packIndex = -1;
};

// Content hub state: tab selection, pack grid cursor, page.
class Hub {
public:
    static constexpr int kNumTabs = 3; // Games, Maps, Add-ons
    static constexpr int kCols = 3;
    static constexpr int kRows = 2;
    static constexpr int kPageSize = kCols * kRows;

    void reset(const Catalog& catalog);
    HubAction update(const PadState& pad, const Catalog& catalog);
    void buildFrame(const Catalog& catalog, UiFrame* frame) const;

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
};

// Card grid layout in 1280x720 logical pixels.
namespace hub_layout {
constexpr float kCols = 3.0f;
constexpr float kRows = 2.0f;
constexpr float kCardW = 372.0f;
constexpr float kCardH = 200.0f;
constexpr float kGapX = 24.0f;
constexpr float kGapY = 16.0f;
constexpr float kStartX = 58.0f;
constexpr float kStartY = 144.0f;
} // namespace hub_layout
