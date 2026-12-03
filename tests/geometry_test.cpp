// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the window geometry rules (geometry.h): every rectangle from the client size, the DPI
// and the layout flags, each flag alone and in combination, the split view, the DIP rounding, and
// the odd shapes the window's minimum size keeps out of reach. No window is created.
// Run with: build.ps1 -Test
#include "geometry.h"
#include "test.h"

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
    // The dock is clamped to at least 300 DIP and to 120 DIP less than the chrome row.
    Inputs in = In();
    in.dockWidthDip = 10;
    CHECK(Width(Compute(in).wa) == 300);
    in.dockWidthDip = 700;
    CHECK(Width(Compute(in).wa) == 700);
    in.dockWidthDip = 2000;
    CHECK(Width(Compute(in).wa) == 1150);   // 1270 - 120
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
        for (int flags = 0; flags < 32; flags++) {
            Inputs in = In(s[0], s[1]);
            in.bookmarksBar = (flags & 1) != 0;
            in.findOpen = (flags & 2) != 0;
            in.panelOpen = (flags & 4) != 0;
            in.dockOpen = (flags & 8) != 0;
            in.split = (flags & 16) != 0;
            const Frames f = Compute(in);
            CHECK(Width(f.chrome) >= 0 && Height(f.chrome) >= 0);
            CHECK(Width(f.chromeHost) >= 0 && Height(f.chromeHost) >= 0);
            CHECK(Width(f.status) >= 0 && Height(f.status) >= 0);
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
    // Outside fullscreen the four visible rows and columns touch but never cover each other.
    const int sizes[][2] = { {1280, 800}, {640, 420}, {320, 240} };
    for (const auto& s : sizes) {
        for (int flags = 0; flags < 16; flags++) {
            Inputs in = In(s[0], s[1]);
            in.zoomed = (flags & 1) != 0;
            in.bookmarksBar = (flags & 2) != 0;
            in.findOpen = (flags & 4) != 0;
            in.panelOpen = (flags & 8) != 0;
            const Frames f = Compute(in);
            CHECK(!Overlap(f.chrome, f.content));
            CHECK(!Overlap(f.chrome, f.status));
            CHECK(!Overlap(f.content, f.status));
            CHECK(!Overlap(f.content, f.panel));
            CHECK(!Overlap(f.chrome, f.panel));
            CHECK(!Overlap(f.panel, f.status));
        }
    }
}

void OddShapesAreKept() {
    // current behaviour: a window shorter than the chrome row plus the status bar leaves the page,
    // the dock and the panel a negative height. WM_GETMINMAXINFO (640x420) keeps this unreachable.
    Inputs in = In(100, 100);
    Frames f = Compute(in);
    CHECK(Height(f.content) == -18);
    CHECK(Height(f.wa) == -18);
    CHECK(Height(f.panel) == -18);
    CHECK(Height(f.chromeHost) == 84);   // the host clamps its bottom up to the chrome row

    // current behaviour: a window narrower than the 200 DIP the page keeps plus the panel leaves
    // the panel a negative width, because its right edge stays on the chrome row.
    in = In(200, 200);
    in.panelOpen = true;
    f = Compute(in);
    CHECK(f.content.right == 205);
    CHECK(f.panel.right == 195);
    CHECK(Width(f.panel) == -10);

    // current behaviour: the dock keeps its 300 DIP minimum in a narrow window, so it reaches past
    // the right edge and the page (which keeps 200 DIP) starts inside it.
    in = In(300, 400);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(Width(f.wa) == 300);
    CHECK(f.wa.right == 305);
    CHECK(f.wa.right > f.chrome.right);       // past the right edge
    CHECK(f.content.left == 95);              // 5 + 300 - 210: the page keeps 200 DIP
    CHECK(f.content.left < f.wa.right);       // so the dock covers part of the page

    // current behaviour: the same happens at the smallest window the user can drag to: a 500 DIP
    // dock and the 200 DIP the page keeps do not fit in 630 DIP, so the page starts inside the dock.
    in = In(640, 420);
    in.dockOpen = true;
    f = Compute(in);
    CHECK(f.wa.right == 505);
    CHECK(f.content.left == 435);
    CHECK(f.content.left < f.wa.right);

    // current behaviour: a split of a content area narrower than the 4 DIP divider and two 1 px
    // panes leaves the right pane a negative width. The panel and dock keep the page 200 DIP wide,
    // so this too is out of reach in the window.
    in = In(10, 400);
    in.split = true;
    f = Compute(in);
    CHECK(Width(f.leftPane) == 1);
    CHECK(Width(f.divider) == 4);
    CHECK(Width(f.rightPane) == -5);
}

}  // namespace

void GeometryTests() {
    DefaultLayout();
    BarsAddRows();
    MaximizedAndFullscreen();
    PanelAndDock();
    DockWidth();
    SplitView();
    DpiRounding();
    TinyWindowsStayNonNegative();
    RectanglesDoNotOverlap();
    OddShapesAreKept();
}
