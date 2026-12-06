// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The window geometry rules of geometry.h, moved from main.cpp. Behaviour is unchanged: the same
// arithmetic, in the same order, with `MulDiv()` for the DIP-to-pixel scale (as `S()` in main.cpp).
#include "geometry.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

namespace geometry {
namespace {

constexpr int FRAME_DIP = 5;            // the window frame, unless maximized or fullscreen
constexpr int CHROME_DIP = 84;          // tab strip and address bar
constexpr int SIDE_TABS_MIN_DIP = 160;  // the vertical tab strip, expanded: the narrowest the user may drag it to
constexpr int SIDE_TABS_MAX_DIP = 400;  // ... and the widest
constexpr int SIDE_TABS_COLLAPSED_DIP = 48;  // ... and collapsed to its icons
constexpr int SIDE_TABS_ROW_DIP = 38;   // the tab row the vertical strip replaces
constexpr int BOOKMARKS_BAR_DIP = 28;   // the bookmarks row under the address bar
constexpr int FIND_DIP = 34;            // the find row under the address bar
constexpr int STATUS_DIP = 24;          // the GDI status bar
constexpr int DOCK_MIN_DIP = 300;       // the dock never gets narrower
constexpr int DOCK_KEEP_PAGE_DIP = 120; // ... and never takes more than this from the chrome row
constexpr int DOCK_HEADER_DIP = 30;     // the dock's title bar
constexpr int DOCK_GRIP_DIP = 4;        // the dock's drag handle at its right edge
constexpr int PAGE_MIN_DIP = 200;       // the page keeps this much beside the panel or the dock
constexpr int PANEL_DIP = 340;          // the performance panel
constexpr int SPLIT_GAP_DIP = 4;        // the divider between the panes
constexpr int PANE_MIN_DIP = 240;       // a pane never gets narrower, when there is room
constexpr int PANE_MIN_STACKED_DIP = 160;  // ... or shorter when stacked top/bottom

int Scale(int dip, unsigned dpi) { return MulDiv(dip, (int)dpi, 96); }

void SplitContent(const Rect& content, unsigned dpi, bool stacked, double ratio,
                  Rect& firstOut, Rect& divOut, Rect& secondOut) {
    const int gap = Scale(SPLIT_GAP_DIP, dpi);
    if (stacked) {
        const int contentH = std::max(1, content.bottom - content.top);
        const int avail = std::max(2, contentH - gap);
        const int minPane = std::min(Scale(PANE_MIN_STACKED_DIP, dpi), avail / 2);
        const int topH = std::max(minPane, std::min(avail - minPane, (int)std::lround(avail * ratio)));
        firstOut = {content.left, content.top, content.right, content.top + topH};
        divOut = {content.left, firstOut.bottom, content.right, firstOut.bottom + gap};
        secondOut = {content.left, divOut.bottom, content.right, content.bottom};
    } else {
        const int contentW = std::max(1, content.right - content.left);
        const int avail = std::max(2, contentW - gap);
        const int minPane = std::min(Scale(PANE_MIN_DIP, dpi), avail / 2);
        const int leftW = std::max(minPane, std::min(avail - minPane, (int)std::lround(avail * ratio)));
        firstOut = {content.left, content.top, content.left + leftW, content.bottom};
        divOut = {firstOut.right, content.top, firstOut.right + gap, content.bottom};
        secondOut = {divOut.right, content.top, content.right, content.bottom};
    }
}

}  // namespace

Frames Compute(const Inputs& in) {
    Frames f;
    f.frame = (in.zoomed || in.fullscreen) ? 0 : Scale(FRAME_DIP, in.dpi);
    const int frame = f.frame;

    // The chrome row, then the host window that covers the interior and is clipped by its region.
    // With the tabs on the side the row keeps only the address bar, and the strip takes the tab row.
    const bool sideTabs = in.sideTabs && !in.fullscreen;
    // With the tabs on the side the find row is not part of the chrome row: it sits at the top of the
    // page area, right of the strip, so it reads as part of the page and the strip does not move.
    const bool findInPage = sideTabs && in.findOpen;
    f.chrome = {frame, frame, in.clientWidth - frame,
                frame + Scale(CHROME_DIP - (sideTabs ? SIDE_TABS_ROW_DIP : 0) +
                                  (in.bookmarksBar ? BOOKMARKS_BAR_DIP : 0) + (in.findOpen && !sideTabs ? FIND_DIP : 0),
                              in.dpi)};
    const int pageTop = f.chrome.bottom + (findInPage ? Scale(FIND_DIP, in.dpi) : 0);
    f.chromeHost = f.chrome;
    if (!in.fullscreen) {
        f.chromeHost.bottom = std::max(f.chromeHost.bottom, in.clientHeight - frame - Scale(STATUS_DIP, in.dpi));
    }
    f.status = {frame, in.clientHeight - frame - Scale(STATUS_DIP, in.dpi), in.clientWidth - frame,
                in.clientHeight - frame};

    // The side tab strip takes the left edge below the chrome row. It gives way to the 200 DIP the
    // page keeps, the open panel and the dock's 300 DIP minimum, down to nothing when the window is
    // too narrow for all of them.
    const int chromeW = f.chrome.right - f.chrome.left;
    // While the panel or the dock slides open, `panelShown` and `dockShown` are the share of its width it has.
    const int panelPx = (int)std::lround(Scale(PANEL_DIP, in.dpi) * in.panelShown);
    const int panelW = (in.panelOpen && !in.fullscreen) ? panelPx : 0;
    int sideW = 0;
    if (sideTabs) {
        const int wide = std::max(SIDE_TABS_MIN_DIP, std::min(SIDE_TABS_MAX_DIP, in.sideTabsWidthDip));
        const int want = Scale(in.sideTabsCollapsed ? SIDE_TABS_COLLAPSED_DIP : wide, in.dpi);
        int keep = Scale(PAGE_MIN_DIP, in.dpi) + panelW;
        if (in.dockOpen) keep += (int)std::lround(Scale(DOCK_MIN_DIP, in.dpi) * in.dockShown);
        sideW = std::max(0, std::min(want, chromeW - keep));
    }
    f.sideTabs = {f.chrome.left, f.chrome.bottom, f.chrome.left + sideW, f.status.top};

    // The dock takes the left edge after the strip, never narrower than 300 DIP and never more than
    // 120 DIP narrower than the space beside the strip. Its header and grip are cut out of that
    // column. It also leaves the page its 200 DIP beside the open panel, as far as the 300 DIP
    // minimum allows.
    const int rowW = f.chrome.right - f.sideTabs.right;
    const int dockMaxW = std::max(Scale(DOCK_MIN_DIP, in.dpi),
                                  std::min(rowW - Scale(DOCK_KEEP_PAGE_DIP, in.dpi),
                                           rowW - Scale(PAGE_MIN_DIP, in.dpi) - panelW));
    const int dockFull = std::max(Scale(DOCK_MIN_DIP, in.dpi), std::min(dockMaxW, Scale(in.dockWidthDip, in.dpi)));
    const int dockW = (int)std::lround(dockFull * in.dockShown);
    f.find = findInPage ? Rect{f.sideTabs.right, f.chrome.bottom, f.chrome.right, pageTop} : Rect{};
    f.wa = {f.sideTabs.right, pageTop, f.sideTabs.right + dockW, f.status.top};
    f.waHeader = {f.wa.left, f.wa.top, f.wa.right, std::min(f.wa.bottom, f.wa.top + Scale(DOCK_HEADER_DIP, in.dpi))};
    f.waGrip = {std::max(f.wa.left, f.wa.right - Scale(DOCK_GRIP_DIP, in.dpi)), f.waHeader.bottom, f.wa.right,
                f.wa.bottom};
    f.waBrowser = {f.wa.left, f.waHeader.bottom, std::max(f.wa.left + 1, f.wa.right - Scale(DOCK_GRIP_DIP, in.dpi)),
                   f.wa.bottom};

    // The page area: the panel takes the right edge, the dock the left, and the page keeps 200 DIP.
    if (in.fullscreen) {
        f.content = {0, 0, in.clientWidth, in.clientHeight};
    } else {
        int left = f.sideTabs.right, right = f.chrome.right;
        if (in.panelOpen) right = std::max(left + Scale(PAGE_MIN_DIP, in.dpi), right - panelPx);
        if (in.dockOpen) left = std::min(right - Scale(PAGE_MIN_DIP, in.dpi), f.wa.right);
        f.content = {left, pageTop, right, f.status.top};
    }
    f.panel = {f.content.right, pageTop, f.chrome.right, f.status.top};

    // Split view: a 4 DIP divider, the left (or top) pane at the ratio, both at least 240 DIP wide
    // (or 160 DIP tall when stacked) when there is room for two of them.
    if (in.split) {
        SplitContent(f.content, in.dpi, in.splitStacked, in.splitRatio, f.leftPane, f.divider, f.rightPane);
    } else {
        f.leftPane = f.content;
        f.rightPane = f.content;
        f.divider = {};
    }

    // A window too small for its parts leaves a part empty, never with a negative size.
    for (Rect* r : {&f.find, &f.sideTabs, &f.wa, &f.waHeader, &f.waGrip, &f.waBrowser, &f.content, &f.panel, &f.leftPane,
                    &f.divider, &f.rightPane}) {
        r->right = std::max(r->right, r->left);
        r->bottom = std::max(r->bottom, r->top);
    }
    return f;
}

double ClampSplitRatio(double ratio, int contentSizePx, unsigned dpi, int minPaneDip) {
    if (!std::isfinite(ratio)) return 0.5;
    const int gap = Scale(SPLIT_GAP_DIP, dpi);
    const int avail = std::max(2, std::max(1, contentSizePx) - gap);
    const int minPane = std::max(0, Scale(minPaneDip, dpi));
    if (avail <= 2 * minPane) return 0.5;
    const double minRatio = (double)minPane / (double)avail;
    return std::clamp(ratio, minRatio, 1.0 - minRatio);
}

SplitDropSide HitTestSplitDrop(int px, int py, const Rect& content, unsigned dpi,
                               bool splitActive, bool splitStacked, double splitRatio) {
    const int w = Width(content);
    const int h = Height(content);
    if (w <= 0 || h <= 0) return SplitDropSide::None;
    if (py < content.top || py >= content.bottom || px < content.left || px >= content.right) {
        return SplitDropSide::None;
    }
    if (splitActive) {
        Rect first, div, second;
        SplitContent(content, dpi, splitStacked, splitRatio, first, div, second);
        auto contains = [px, py](const Rect& r) {
            return px >= r.left && px < r.right && py >= r.top && py < r.bottom;
        };
        if (contains(first)) return SplitDropSide::ReplaceLeft;
        if (contains(second)) return SplitDropSide::ReplaceRight;
        return SplitDropSide::None;
    }
    // Wide zones: a tab dropped a little short of the edge still counts. The middle stays free, so letting go
    // there means "not a split".
    const int zoneX = std::max(1, (int)std::lround(w * 0.40));
    if (px - content.left < zoneX) return SplitDropSide::Left;
    if (content.right - px < zoneX) return SplitDropSide::Right;
    const int zoneY = std::max(1, (int)std::lround(h * 0.25));
    if (py - content.top < zoneY) return SplitDropSide::Top;
    if (content.bottom - py < zoneY) return SplitDropSide::Bottom;
    return SplitDropSide::None;
}

}  // namespace geometry
