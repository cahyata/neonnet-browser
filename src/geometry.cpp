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

int Scale(int dip, unsigned dpi) { return MulDiv(dip, (int)dpi, 96); }

}  // namespace

Frames Compute(const Inputs& in) {
    Frames f;
    f.frame = (in.zoomed || in.fullscreen) ? 0 : Scale(FRAME_DIP, in.dpi);
    const int frame = f.frame;

    // The chrome row, then the host window that covers the interior and is clipped by its region.
    f.chrome = {frame, frame, in.clientWidth - frame,
                frame + Scale(CHROME_DIP + (in.bookmarksBar ? BOOKMARKS_BAR_DIP : 0) +
                                  (in.findOpen ? FIND_DIP : 0),
                              in.dpi)};
    f.chromeHost = f.chrome;
    if (!in.fullscreen) {
        f.chromeHost.bottom = std::max(f.chromeHost.bottom, in.clientHeight - frame - Scale(STATUS_DIP, in.dpi));
    }
    f.status = {frame, in.clientHeight - frame - Scale(STATUS_DIP, in.dpi), in.clientWidth - frame,
                in.clientHeight - frame};

    // The dock takes the left edge, never narrower than 300 DIP and never more than 120 DIP
    // narrower than the chrome row. Its header and grip are cut out of that column.
    // It also leaves the page its 200 DIP beside the open panel, as far as the 300 DIP minimum allows.
    const int chromeW = f.chrome.right - f.chrome.left;
    const int panelW = (in.panelOpen && !in.fullscreen) ? Scale(PANEL_DIP, in.dpi) : 0;
    const int dockMaxW = std::max(Scale(DOCK_MIN_DIP, in.dpi),
                                  std::min(chromeW - Scale(DOCK_KEEP_PAGE_DIP, in.dpi),
                                           chromeW - Scale(PAGE_MIN_DIP, in.dpi) - panelW));
    const int dockW = std::max(Scale(DOCK_MIN_DIP, in.dpi), std::min(dockMaxW, Scale(in.dockWidthDip, in.dpi)));
    f.wa = {f.chrome.left, f.chrome.bottom, f.chrome.left + dockW, f.status.top};
    f.waHeader = {f.wa.left, f.wa.top, f.wa.right, std::min(f.wa.bottom, f.wa.top + Scale(DOCK_HEADER_DIP, in.dpi))};
    f.waGrip = {std::max(f.wa.left, f.wa.right - Scale(DOCK_GRIP_DIP, in.dpi)), f.waHeader.bottom, f.wa.right,
                f.wa.bottom};
    f.waBrowser = {f.wa.left, f.waHeader.bottom, std::max(f.wa.left + 1, f.wa.right - Scale(DOCK_GRIP_DIP, in.dpi)),
                   f.wa.bottom};

    // The page area: the panel takes the right edge, the dock the left, and the page keeps 200 DIP.
    if (in.fullscreen) {
        f.content = {0, 0, in.clientWidth, in.clientHeight};
    } else {
        int left = f.chrome.left, right = f.chrome.right;
        if (in.panelOpen) right = std::max(left + Scale(PAGE_MIN_DIP, in.dpi), right - Scale(PANEL_DIP, in.dpi));
        if (in.dockOpen) left = std::min(right - Scale(PAGE_MIN_DIP, in.dpi), f.wa.right);
        f.content = {left, f.chrome.bottom, right, f.status.top};
    }
    f.panel = {f.content.right, f.chrome.bottom, f.chrome.right, f.status.top};

    // Split view: a 4 DIP divider, the left pane at the ratio, both at least 240 DIP when there is
    // room for two of them.
    if (in.split) {
        const int gap = Scale(SPLIT_GAP_DIP, in.dpi);
        const int contentW = std::max(1, f.content.right - f.content.left);
        const int avail = std::max(2, contentW - gap);
        const int minPane = std::min(Scale(PANE_MIN_DIP, in.dpi), avail / 2);
        const int leftW = std::max(minPane, std::min(avail - minPane, (int)std::lround(avail * in.splitRatio)));
        f.leftPane = {f.content.left, f.content.top, f.content.left + leftW, f.content.bottom};
        f.divider = {f.leftPane.right, f.content.top, f.leftPane.right + gap, f.content.bottom};
        f.rightPane = {f.divider.right, f.content.top, f.content.right, f.content.bottom};
    } else {
        f.leftPane = f.content;
        f.rightPane = f.content;
        f.divider = {};
    }

    // A window too small for its parts leaves a part empty, never with a negative size.
    for (Rect* r : {&f.wa, &f.waHeader, &f.waGrip, &f.waBrowser, &f.content, &f.panel, &f.leftPane, &f.divider,
                    &f.rightPane}) {
        r->right = std::max(r->right, r->left);
        r->bottom = std::max(r->bottom, r->top);
    }
    return f;
}

}  // namespace geometry
