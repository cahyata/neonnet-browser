// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the window geometry rules (geometry.h): every rectangle from the client size, the DPI
// and the layout flags, each flag alone and in combination, the split view, the DIP rounding, and
// the odd shapes the window's minimum size keeps out of reach. No window is created.
// Run with: build.ps1 -Test
#include "geometry.h"
#include "test.h"

#include <limits>

namespace {

using geometry::Compute;
using geometry::Frames;
using geometry::Height;
using geometry::Inputs;
using geometry::Rect;
using geometry::Width;

Inputs In(int w = 1280, int h = 800) {
    Inputs in;
    in.clientWidth = w;
    in.clientHeight = h;
    return in;
}

bool Same(const Rect& r, int left, int top, int right, int bottom) {
    return r.left == left && r.top == top && r.right == right && r.bottom == bottom;
}

bool Empty(const Rect& r) { return r.right <= r.left || r.bottom <= r.top; }

// A positive-area intersection: touching edges do not count.
bool Overlap(const Rect& a, const Rect& b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

void DefaultLayout() {
    const Frames f = Compute(In());
    CHECK(f.frame == 5);
    CHECK(Same(f.chrome, 5, 5, 1275, 89));
    // The host stretches down to the status bar, the visible chrome row does not.
    CHECK(Same(f.chromeHost, 5, 5, 1275, 771));
    CHECK(Same(f.status, 5, 771, 1275, 795));
    CHECK(Same(f.content, 5, 89, 1275, 771));
    CHECK(Same(f.panel, 1275, 89, 1275, 771));
    CHECK(Empty(f.panel));

    // The dock is 500 DIP wide even while it is closed; its header is 30 DIP, its grip 4.
    CHECK(Same(f.wa, 5, 89, 505, 771));
    CHECK(Same(f.waHeader, 5, 89, 505, 119));
    CHECK(Same(f.waGrip, 501, 119, 505, 771));
    CHECK(Same(f.waBrowser, 5, 119, 501, 771));

    // Without split view both panes are the content and the divider is empty.
    CHECK(Same(f.leftPane, 5, 89, 1275, 771));
    CHECK(Same(f.rightPane, 5, 89, 1275, 771));
    CHECK(Same(f.divider, 0, 0, 0, 0));

    // The page starts where the chrome ends and stops where the status bar starts.
    CHECK(f.content.top == f.chrome.bottom);
    CHECK(f.content.bottom == f.status.top);
    CHECK(f.content.left == f.chrome.left);
    CHECK(f.content.right == f.chrome.right);
    CHECK(f.chromeHost.bottom == f.status.top);
}

void BarsAddRows() {
    Inputs in = In();
    in.bookmarksBar = true;
    CHECK(Same(Compute(in).chrome, 5, 5, 1275, 117));   // 84 + 28
    in = In();
    in.findOpen = true;
    CHECK(Same(Compute(in).chrome, 5, 5, 1275, 123));   // 84 + 34
    in.bookmarksBar = true;
    CHECK(Same(Compute(in).chrome, 5, 5, 1275, 151));   // 84 + 28 + 34
    CHECK(Compute(in).content.top == 151);
    CHECK(Compute(in).chromeHost.bottom == 771);        // the host is still the interior
}

void SideTabs() {
    // The tabs on the side: the chrome row keeps the 46 DIP address bar, and the 240 DIP strip
    // takes the left edge from there down to the status bar.
    Inputs in = In();
    in.sideTabs = true;
    Frames f = Compute(in);
    CHECK(Same(f.chrome, 5, 5, 1275, 51));
    CHECK(Same(f.chromeHost, 5, 5, 1275, 771));
    CHECK(Same(f.sideTabs, 5, 51, 245, 771));
    CHECK(Same(f.content, 245, 51, 1275, 771));
    CHECK(Same(f.panel, 1275, 51, 1275, 771));
    CHECK(Empty(f.panel));
    CHECK(f.content.left == f.sideTabs.right);
    CHECK(f.content.top == f.chrome.bottom);
    CHECK(f.content.bottom == f.status.top);
    // The dock keeps its width, pushed right by the strip.
    CHECK(Same(f.wa, 245, 51, 745, 771));
    CHECK(Same(f.waHeader, 245, 51, 745, 81));
    CHECK(Same(f.waGrip, 741, 81, 745, 771));
    CHECK(Same(f.waBrowser, 245, 81, 741, 771));

    // Collapsed: 48 DIP, icons only.
    in.sideTabsCollapsed = true;
    f = Compute(in);
    CHECK(Same(f.sideTabs, 5, 51, 53, 771));
    CHECK(Same(f.content, 53, 51, 1275, 771));

    // The bookmarks row stays in the chrome row. The find row does not: it is the top of the page
    // area, right of the strip, and the strip keeps its place.
    in = In();
    in.sideTabs = true;
    in.bookmarksBar = true;
    in.findOpen = true;
    f = Compute(in);
    CHECK(Same(f.chrome, 5, 5, 1275, 79));    // 5 + 46 + 28
    CHECK(Same(f.sideTabs, 5, 79, 245, 771));
    CHECK(Same(f.find, 245, 79, 1275, 113));  // + 34
    CHECK(Same(f.content, 245, 113, 1275, 771));
    CHECK(Same(f.wa, 245, 113, 745, 771));
    in.findOpen = false;
    CHECK(Empty(Compute(in).find));
    in.sideTabs = false;
    in.findOpen = true;
    CHECK(Empty(Compute(in).find));           // tabs on top: the find row is part of the chrome row

    // With the panel open the strip keeps its width and the page keeps its 200 DIP.
    in = In();
    in.sideTabs = true;
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Same(f.sideTabs, 5, 51, 245, 771));
    CHECK(Same(f.content, 245, 51, 935, 771));
    CHECK(Same(f.panel, 935, 51, 1275, 771));

    // The dock comes after the strip.
    in = In();
    in.sideTabs = true;
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Same(f.sideTabs, 5, 51, 245, 771));
    CHECK(Same(f.wa, 245, 51, 745, 771));
    CHECK(Same(f.content, 745, 51, 1275, 771));

    // In the smallest window the strip gives way before the dock and the page do.
    in = In(640, 420);
    in.sideTabs = true;
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Width(f.sideTabs) == 130);          // 630 - 200 for the page - 300 for the dock
    CHECK(Same(f.wa, 135, 51, 435, 391));
    CHECK(Same(f.content, 435, 51, 635, 391));
    CHECK(Width(f.content) == 200);

    // ... and it is gone when the panel is open too: there is no room for four columns.
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Empty(f.sideTabs));
    CHECK(f.content.left == 95);              // the dock still takes its 300 DIP at the left

    // The panel squeezes the strip on its own just as well.
    in = In(640, 420);
    in.sideTabs = true;
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Width(f.sideTabs) == 90);           // 630 - 200 for the page - 340 for the panel
    CHECK(Same(f.content, 95, 51, 295, 391));
    CHECK(Same(f.panel, 295, 51, 635, 391));

    // Fullscreen ignores the side tabs: the strip is empty and the content is the whole client.
    in = In();
    in.sideTabs = true;
    in.sideTabsCollapsed = true;
    in.fullscreen = true;
    f = Compute(in);
    CHECK(Same(f.chrome, 0, 0, 1280, 84));
    CHECK(Empty(f.sideTabs));
    CHECK(Same(f.content, 0, 0, 1280, 800));

    // Maximized: no frame, the strip follows the row.
    in = In();
    in.sideTabs = true;
    in.zoomed = true;
    f = Compute(in);
    CHECK(Same(f.chrome, 0, 0, 1280, 46));
    CHECK(Same(f.sideTabs, 0, 46, 240, 776));
    CHECK(Same(f.content, 240, 46, 1280, 776));

    // 125%: the 46 DIP row and the strip's two widths scale like every other DIP.
    in = In();
    in.sideTabs = true;
    in.dpi = 125;
    f = Compute(in);
    CHECK(Same(f.chrome, 7, 7, 1273, 67));    // 46 DIP -> 59.9 -> 60
    CHECK(Same(f.sideTabs, 7, 67, 320, 762)); // 240 DIP -> 312.5 -> 313
    CHECK(Same(f.content, 320, 67, 1273, 762));
    in.sideTabsCollapsed = true;
    f = Compute(in);
    CHECK(Same(f.sideTabs, 7, 67, 70, 762));  // 48 DIP -> 62.5 -> 63

    // Dragged: the full width follows the setting, kept between 160 and 400 DIP; collapsed ignores it.
    in = In();
    in.sideTabs = true;
    in.sideTabsWidthDip = 300;
    f = Compute(in);
    CHECK(Same(f.sideTabs, 5, 51, 305, 771));
    CHECK(Same(f.content, 305, 51, 1275, 771));
    in.sideTabsWidthDip = 50;
    CHECK(Same(Compute(in).sideTabs, 5, 51, 165, 771));
    in.sideTabsWidthDip = 900;
    CHECK(Same(Compute(in).sideTabs, 5, 51, 405, 771));
    in.sideTabsCollapsed = true;
    CHECK(Same(Compute(in).sideTabs, 5, 51, 53, 771));
}

void MaximizedAndFullscreen() {
    // Maximized: no frame, the host still reaches the status bar.
    Inputs in = In();
    in.zoomed = true;
    Frames f = Compute(in);
    CHECK(f.frame == 0);
    CHECK(Same(f.chrome, 0, 0, 1280, 84));
    CHECK(Same(f.chromeHost, 0, 0, 1280, 776));
    CHECK(Same(f.status, 0, 776, 1280, 800));
    CHECK(Same(f.content, 0, 84, 1280, 776));

    // Fullscreen: the content is the whole client and the host is not stretched.
    in = In();
    in.fullscreen = true;
    f = Compute(in);
    CHECK(f.frame == 0);
    CHECK(Same(f.content, 0, 0, 1280, 800));
    CHECK(Same(f.chrome, 0, 0, 1280, 84));
    CHECK(Same(f.chromeHost, 0, 0, 1280, 84));
    CHECK(Same(f.status, 0, 776, 1280, 800));
    CHECK(Empty(f.panel));

    // Fullscreen with split view divides the whole client, not the rows.
    in.split = true;
    f = Compute(in);
    CHECK(Same(f.leftPane, 0, 0, 638, 800));
    CHECK(Same(f.divider, 638, 0, 642, 800));
    CHECK(Same(f.rightPane, 642, 0, 1280, 800));
}

void PanelAndDock() {
    // The panel takes the right edge and leaves the page 930 of the 1270.
    Inputs in = In();
    in.panelOpen = true;
    Frames f = Compute(in);
    CHECK(Same(f.content, 5, 89, 935, 771));
    CHECK(Same(f.panel, 935, 89, 1275, 771));
    CHECK(Width(f.panel) == 340);

    // The dock takes the left edge: the page starts where the dock ends.
    in = In();
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Same(f.content, 505, 89, 1275, 771));
    CHECK(Empty(f.panel));

    // Both: page in the middle, panel on the right, dock on the left.
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Same(f.content, 505, 89, 935, 771));
    CHECK(Same(f.panel, 935, 89, 1275, 771));
    CHECK(Width(f.content) == 430);

    // At the smallest window the panel keeps the page at 200 DIP, not the other way round.
    in = In(640, 420);
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Same(f.content, 5, 89, 295, 391));
    CHECK(Width(f.content) == 290);
    CHECK(Same(f.panel, 295, 89, 635, 391));

    // The dock keeps the page at 200 DIP too.
    in = In(640, 420);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Same(f.content, 435, 89, 635, 391));
    CHECK(Width(f.content) == 200);
}

void DockWidth() {
    // The dock is clamped to at least 300 DIP and to 200 DIP less than the chrome row (the page keeps that).
    Inputs in = In();
    in.dockWidthDip = 10;
    CHECK(Width(Compute(in).wa) == 300);
    in.dockWidthDip = 700;
    CHECK(Width(Compute(in).wa) == 700);
    in.dockWidthDip = 2000;
    CHECK(Width(Compute(in).wa) == 1070);   // 1270 - 200: the page keeps its 200 DIP
    in.dockWidthDip = 0;
    CHECK(Width(Compute(in).wa) == 300);

    // The header is cut from the top, the grip from the right, and the page gets the rest.
    in = In();
    in.dockWidthDip = 400;
    const Frames f = Compute(in);
    CHECK(Same(f.wa, 5, 89, 405, 771));
    CHECK(Same(f.waHeader, 5, 89, 405, 119));
    CHECK(Same(f.waGrip, 401, 119, 405, 771));
    CHECK(Same(f.waBrowser, 5, 119, 401, 771));

    // A window shorter than the header leaves the header at the dock's bottom, not below it.
    in = In(1280, 110);
    const Frames shortDock = Compute(in);
    CHECK(shortDock.waHeader.bottom <= shortDock.wa.bottom);
}

void SplitView() {
    Inputs in = In();
    in.split = true;
    Frames f = Compute(in);
    CHECK(Same(f.leftPane, 5, 89, 638, 771));
    CHECK(Same(f.divider, 638, 89, 642, 771));
    CHECK(Same(f.rightPane, 642, 89, 1275, 771));
    CHECK(Width(f.divider) == 4);
    CHECK(Width(f.leftPane) == 633 && Width(f.rightPane) == 633);

    // The ratio moves the divider but never below the 240 DIP minimum pane.
    in.splitRatio = 0.3;
    CHECK(Width(Compute(in).leftPane) == 380);
    in.splitRatio = 0.75;
    CHECK(Width(Compute(in).leftPane) == 950);
    in.splitRatio = 0.0;
    CHECK(Width(Compute(in).leftPane) == 240);
    in.splitRatio = 1.0;
    f = Compute(in);
    CHECK(Width(f.leftPane) == 1026);
    CHECK(Width(f.rightPane) == 240);

    // Both panes keep 240 DIP at the smallest window.
    in = In(640, 420);
    in.split = true;
    in.splitRatio = 0.5;
    f = Compute(in);
    CHECK(Same(f.leftPane, 5, 89, 318, 391));
    CHECK(Same(f.divider, 318, 89, 322, 391));
    CHECK(Same(f.rightPane, 322, 89, 635, 391));
    CHECK(Width(f.leftPane) == 313 && Width(f.rightPane) == 313);

    // When the content is narrower than two 240 DIP panes, each gets half of what there is.
    in = In(640, 420);
    in.dockOpen = true;
    in.panelOpen = true;
    in.split = true;
    f = Compute(in);
    CHECK(Width(f.content) == 200);
    CHECK(Width(f.leftPane) == 98);
    CHECK(Width(f.rightPane) == 98);

    // The panes tile the content: no gap at either end and none but the divider in between.
    in = In();
    in.split = true;
    f = Compute(in);
    CHECK(f.leftPane.left == f.content.left);
    CHECK(f.leftPane.right == f.divider.left);
    CHECK(f.divider.right == f.rightPane.left);
    CHECK(f.rightPane.right == f.content.right);
    CHECK(f.leftPane.top == f.content.top && f.leftPane.bottom == f.content.bottom);
    CHECK(f.rightPane.top == f.content.top && f.rightPane.bottom == f.content.bottom);

    // Stacked split view: horizontal 4 DIP divider, top/bottom panes, 160 DIP minimum height.
    in = In();
    in.split = true;
    in.splitStacked = true;
    f = Compute(in);
    // Content is 5..1275 x 89..771 (height = 682, avail = 678, top = 339).
    CHECK(Same(f.leftPane, 5, 89, 1275, 428));
    CHECK(Same(f.divider, 5, 428, 1275, 432));
    CHECK(Same(f.rightPane, 5, 432, 1275, 771));
    CHECK(Height(f.divider) == 4);
    CHECK(Height(f.leftPane) == 339 && Height(f.rightPane) == 339);

    // Stacked ratio clamps to the 160 DIP minimum height.
    in.splitRatio = 0.0;
    f = Compute(in);
    CHECK(Height(f.leftPane) == 160);
    CHECK(Height(f.rightPane) == 518);
    in.splitRatio = 1.0;
    f = Compute(in);
    CHECK(Height(f.leftPane) == 518);
    CHECK(Height(f.rightPane) == 160);

    // When content is shorter than two 160 DIP panes, each gets half of what there is.
    in = In(640, 420);   // content height = 391 - 89 = 302 < 2 * 160 + 4
    in.split = true;
    in.splitStacked = true;
    in.splitRatio = 0.1;
    f = Compute(in);
    CHECK(Height(f.content) == 302);
    CHECK(Height(f.leftPane) == 149);
    CHECK(Height(f.rightPane) == 149);
}

void DpiRounding() {
    // 125%: the scale rounds to the nearest pixel, and the chrome rows are added before it.
    Inputs in = In();
    in.dpi = 125;
    Frames f = Compute(in);
    CHECK(f.frame == 7);                                   // 5 DIP -> 6.51 -> 7
    CHECK(Same(f.chrome, 7, 7, 1273, 116));                // 84 DIP -> 109.375 -> 109
    CHECK(Same(f.status, 7, 762, 1273, 793));              // 24 DIP -> 31.25 -> 31
    CHECK(Same(f.chromeHost, 7, 7, 1273, 762));
    CHECK(Same(f.content, 7, 116, 1273, 762));

    // 84 + 28 + 34 = 146 DIP is scaled once (190), not row by row (109 + 36 + 44 = 189).
    in.bookmarksBar = true;
    in.findOpen = true;
    f = Compute(in);
    CHECK(f.chrome.bottom == 197);
    CHECK(f.chrome.bottom != 7 + 109 + 36 + 44);

    // The dock width, its header and its grip go through the same scale.
    in = In();
    in.dpi = 125;
    f = Compute(in);
    CHECK(Same(f.wa, 7, 116, 658, 762));                   // 500 DIP -> 651
    CHECK(Same(f.waHeader, 7, 116, 658, 155));             // 30 DIP -> 39
    CHECK(Same(f.waGrip, 653, 155, 658, 762));             // 4 DIP -> 5
    CHECK(Same(f.waBrowser, 7, 155, 653, 762));

    // 120%: exact multiples stay exact.
    in = In();
    in.dpi = 120;
    f = Compute(in);
    CHECK(f.frame == 6);
    CHECK(Same(f.chrome, 6, 6, 1274, 111));
    CHECK(Same(f.status, 6, 764, 1274, 794));
    CHECK(Same(f.wa, 6, 111, 631, 764));                   // 500 DIP -> 625
    CHECK(Same(f.waHeader, 6, 111, 631, 149));             // 30 DIP -> 37.5 -> 38
    CHECK(Width(f.waGrip) == 5);                           // 4 DIP -> 5
}

void TinyWindowsStayNonNegative() {
    // The window cannot be dragged below 640x420 DIP (WM_GETMINMAXINFO), and 320x240 is still
    // sane; every rectangle has a width and a height that is not negative.
    const int sizes[][2] = { {640, 420}, {320, 240} };
    for (const auto& s : sizes) {
        for (int flags = 0; flags < 128; flags++) {
            Inputs in = In(s[0], s[1]);
            in.bookmarksBar = (flags & 1) != 0;
            in.findOpen = (flags & 2) != 0;
            in.panelOpen = (flags & 4) != 0;
            in.dockOpen = (flags & 8) != 0;
            in.split = (flags & 16) != 0;
            in.sideTabs = (flags & 32) != 0;
            in.sideTabsCollapsed = (flags & 64) != 0;
            const Frames f = Compute(in);
            CHECK(Width(f.chrome) >= 0 && Height(f.chrome) >= 0);
            CHECK(Width(f.chromeHost) >= 0 && Height(f.chromeHost) >= 0);
            CHECK(Width(f.status) >= 0 && Height(f.status) >= 0);
            CHECK(Width(f.sideTabs) >= 0 && Height(f.sideTabs) >= 0);
            CHECK(Width(f.wa) >= 0 && Height(f.wa) >= 0);
            CHECK(Width(f.waHeader) >= 0 && Height(f.waHeader) >= 0);
            CHECK(Width(f.waGrip) >= 0 && Height(f.waGrip) >= 0);
            CHECK(Width(f.waBrowser) >= 0 && Height(f.waBrowser) >= 0);
            CHECK(Width(f.content) >= 0 && Height(f.content) >= 0);
            CHECK(Width(f.panel) >= 0 && Height(f.panel) >= 0);
            CHECK(Width(f.leftPane) >= 0 && Height(f.leftPane) >= 0);
            CHECK(Width(f.divider) >= 0 && Height(f.divider) >= 0);
            CHECK(Width(f.rightPane) >= 0 && Height(f.rightPane) >= 0);
        }
    }
}

void RectanglesDoNotOverlap() {
    // Outside fullscreen the visible rows and columns touch but never cover each other.
    const int sizes[][2] = { {1280, 800}, {640, 420}, {320, 240} };
    for (const auto& s : sizes) {
        for (int flags = 0; flags < 64; flags++) {
            Inputs in = In(s[0], s[1]);
            in.zoomed = (flags & 1) != 0;
            in.bookmarksBar = (flags & 2) != 0;
            in.findOpen = (flags & 4) != 0;
            in.panelOpen = (flags & 8) != 0;
            in.sideTabs = (flags & 16) != 0;
            in.sideTabsCollapsed = (flags & 32) != 0;
            const Frames f = Compute(in);
            CHECK(!Overlap(f.chrome, f.content));
            CHECK(!Overlap(f.chrome, f.status));
            CHECK(!Overlap(f.content, f.status));
            CHECK(!Overlap(f.content, f.panel));
            CHECK(!Overlap(f.chrome, f.panel));
            CHECK(!Overlap(f.panel, f.status));
            CHECK(!Overlap(f.sideTabs, f.chrome));
            CHECK(!Overlap(f.sideTabs, f.status));
            CHECK(!Overlap(f.sideTabs, f.content));
            CHECK(!Overlap(f.sideTabs, f.panel));
            CHECK(!Overlap(f.sideTabs, f.wa));
        }
    }
}

void SmallWindowsLeaveEmptyPartsNotNegativeOnes() {
    // a window shorter than the chrome row plus the status bar: the page, the dock and the panel
    // are empty (WM_GETMINMAXINFO, 640x420, keeps this out of reach in the window)
    Inputs in = In(100, 100);
    Frames f = Compute(in);
    CHECK(Height(f.content) == 0);
    CHECK(Height(f.wa) == 0);
    CHECK(Height(f.panel) == 0);
    CHECK(Height(f.chromeHost) == 84);   // the host clamps its bottom up to the chrome row

    // a window narrower than the 200 DIP the page keeps plus the panel: the panel is empty
    in = In(200, 200);
    in.panelOpen = true;
    f = Compute(in);
    CHECK(f.content.right == 205);
    CHECK(Width(f.panel) == 0);

    // the dock keeps its 300 DIP minimum in a narrow window, so it reaches past the right edge and
    // the page (which keeps 200 DIP) starts inside it
    in = In(300, 400);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Width(f.wa) == 300);
    CHECK(f.wa.right > f.chrome.right);
    CHECK(f.content.left == 95);
    CHECK(f.content.left < f.wa.right);

    // at the smallest window the user can drag to, the dock gives way so that the page keeps its
    // 200 DIP: 630 - 200 = 430 DIP of dock, not the 500 that was asked for
    in = In(640, 420);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Width(f.wa) == 430);
    CHECK(f.wa.right == 435);
    CHECK(f.content.left == 435);
    CHECK(Width(f.content) == 200);
    // with the panel open too there is not room for all three: the dock keeps 300
    in.panelOpen = true;
    f = Compute(in);
    CHECK(Width(f.wa) == 300);
    // a wide window is as before
    in = In(1280, 800);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Width(f.wa) == 500);

    // a split of a content area narrower than the 4 DIP divider and two 1 px panes: the right
    // pane is empty
    in = In(10, 400);
    in.split = true;
    f = Compute(in);
    CHECK(Width(f.leftPane) == 1);
    CHECK(Width(f.divider) == 4);
    CHECK(Width(f.rightPane) == 0);
}

// While the panel and the dock slide open they have a share of their width, and the page takes the rest.
void SlidingOpen() {
    geometry::Inputs in = In(1280, 800);
    in.panelOpen = true;
    in.panelShown = 0.5;
    Frames f = Compute(in);
    CHECK(Width(f.panel) == 170);   // half of 340
    CHECK(f.content.right + Width(f.panel) == f.chrome.right);

    in = In(1280, 800);
    in.dockOpen = true;
    in.dockShown = 0.5;
    f = Compute(in);
    CHECK(Width(f.wa) == 250);      // half of 500
    CHECK(f.content.left == f.wa.right);

    in.dockShown = 1.0;
    CHECK(Width(Compute(in).wa) == 500);
}

void SplitRatioHelpers() {
    using geometry::ClampSplitRatio;
    using geometry::ResetSplitRatio;

    CHECK(ResetSplitRatio() == 0.5);

    // At 1270 px content width and 96 DPI (4 px gap -> 1266 avail), minPane = 320 px.
    Inputs in = In(1280, 800);
    in.split = true;
    in.splitRatio = ClampSplitRatio(0.0, 1270, 96);
    Frames f = Compute(in);
    CHECK(Width(f.leftPane) == 320);
    CHECK(Width(f.rightPane) == 946);

    in.splitRatio = ClampSplitRatio(1.0, 1270, 96);
    f = Compute(in);
    CHECK(Width(f.rightPane) == 320);
    CHECK(Width(f.leftPane) == 946);

    // Interior ratio passes through unchanged.
    CHECK(ClampSplitRatio(0.45, 1270, 96) == 0.45);

    // Narrower than two 320 DIP panes (e.g. 640 px window -> 630 px content): snaps to 50/50.
    CHECK(ClampSplitRatio(0.1, 630, 96) == 0.5);
    CHECK(ClampSplitRatio(0.9, 630, 96) == 0.5);

    // High DPI (150%, 144 DPI): 320 DIP -> 480 px, 4 DIP gap -> 6 px.
    // 1400 px content -> 1394 avail -> 480 px minimum on either side.
    in = In(1410, 900);
    in.dpi = 144;
    in.split = true;
    in.splitRatio = ClampSplitRatio(0.05, Width(Compute(in).content), 144);
    f = Compute(in);
    CHECK(Width(f.leftPane) == 480);

    // Non-finite inputs fall back to 0.5.
    CHECK(ClampSplitRatio(std::numeric_limits<double>::quiet_NaN(), 1270, 96) == 0.5);

    // Stacked split uses a 160 DIP minimum height: 682 px content -> 678 avail -> 160 px min.
    in = In(1280, 800);
    in.split = true;
    in.splitStacked = true;
    in.splitRatio = ClampSplitRatio(0.0, Height(Compute(in).content), 96, 160);
    f = Compute(in);
    CHECK(Height(f.leftPane) == 160);
    CHECK(Height(f.rightPane) == 518);
}

void SplitDropHitTest() {
    using geometry::HitTestSplitDrop;
    using geometry::SplitDropSide;
    const Rect content{ 100, 50, 1100, 650 };  // 1000x600 -> 40% X = 400 px, 25% Y = 150 px
    CHECK(HitTestSplitDrop(100, 300, content, 96) == SplitDropSide::Left);
    CHECK(HitTestSplitDrop(499, 300, content, 96) == SplitDropSide::Left);
    CHECK(HitTestSplitDrop(500, 300, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(600, 300, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(700, 300, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(701, 300, content, 96) == SplitDropSide::Right);
    CHECK(HitTestSplitDrop(1099, 300, content, 96) == SplitDropSide::Right);
    // Top and bottom 25% zones (inside the middle): 50..199 is Top, 501..649 is Bottom. The side zones win in the corners.
    CHECK(HitTestSplitDrop(600, 50, content, 96) == SplitDropSide::Top);
    CHECK(HitTestSplitDrop(600, 199, content, 96) == SplitDropSide::Top);
    CHECK(HitTestSplitDrop(600, 200, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(600, 500, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(600, 501, content, 96) == SplitDropSide::Bottom);
    CHECK(HitTestSplitDrop(600, 649, content, 96) == SplitDropSide::Bottom);
    CHECK(HitTestSplitDrop(150, 60, content, 96) == SplitDropSide::Left);
    CHECK(HitTestSplitDrop(1050, 640, content, 96) == SplitDropSide::Right);
    // Outside content bounds (above, below, left, right, or empty rect) -> None.
    CHECK(HitTestSplitDrop(110, 49, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(110, 650, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(99, 300, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(1100, 300, content, 96) == SplitDropSide::None);
    CHECK(HitTestSplitDrop(10, 10, Rect{ 0, 0, 0, 100 }, 96) == SplitDropSide::None);

    // When split is active (side-by-side, ratio 0.3 -> avail=996, left=299 -> 100..399, div 399..403, right 403..1100):
    // edge zones are ignored and hovering anywhere in a pane returns ReplaceLeft / ReplaceRight.
    CHECK(HitTestSplitDrop(105, 300, content, 96, true, false, 0.3) == SplitDropSide::ReplaceLeft);
    CHECK(HitTestSplitDrop(398, 300, content, 96, true, false, 0.3) == SplitDropSide::ReplaceLeft);
    CHECK(HitTestSplitDrop(400, 300, content, 96, true, false, 0.3) == SplitDropSide::None);  // divider
    CHECK(HitTestSplitDrop(403, 300, content, 96, true, false, 0.3) == SplitDropSide::ReplaceRight);
    CHECK(HitTestSplitDrop(1095, 300, content, 96, true, false, 0.3) == SplitDropSide::ReplaceRight);

    // When split is active (stacked, ratio 0.5 -> avail=596, top=298 -> 50..348, div 348..352, bottom 352..650):
    CHECK(HitTestSplitDrop(600, 60, content, 96, true, true, 0.5) == SplitDropSide::ReplaceLeft);
    CHECK(HitTestSplitDrop(600, 347, content, 96, true, true, 0.5) == SplitDropSide::ReplaceLeft);
    CHECK(HitTestSplitDrop(600, 350, content, 96, true, true, 0.5) == SplitDropSide::None);  // divider
    CHECK(HitTestSplitDrop(600, 352, content, 96, true, true, 0.5) == SplitDropSide::ReplaceRight);
    CHECK(HitTestSplitDrop(600, 640, content, 96, true, true, 0.5) == SplitDropSide::ReplaceRight);
}

}  // namespace

void GeometryTests() {
    DefaultLayout();
    BarsAddRows();
    SideTabs();
    MaximizedAndFullscreen();
    PanelAndDock();
    DockWidth();
    SlidingOpen();
    SplitView();
    SplitRatioHelpers();
    SplitDropHitTest();
    DpiRounding();
    TinyWindowsStayNonNegative();
    RectanglesDoNotOverlap();
    SmallWindowsLeaveEmptyPartsNotNegativeOnes();
}
