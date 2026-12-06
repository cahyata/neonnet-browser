// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The part of the toolbar window that covers the page: the strip the side tabs open over the page
// (`sideReach`), and the dropdown or palette the address bar and the command palette open under the
// chrome row. The toolbar page reports both in CSS pixels, and they are kept as one `Cover` value.
// `Compute()` turns a `Cover` and the window's size into the rectangles, and the cut-corner outlines,
// whose union is the toolbar window's region. `main.cpp` builds that region with GDI and sets it.
//
// The rules, in the order they are applied:
//  - the chrome row (the top `chromeH` rows) is always in the region, and is the first shape;
//  - with the side tabs shown, the strip below the row is too, from the row down to the strip's
//    bottom, `sideW` wide and at most the window's width; when the toolbar asked to reach over the
//    page (`sideReach` > 0) the strip is that wide instead (never narrower than `sideW`), and the
//    toolbar window is raised;
//  - the find row beside the side strip (`findRight` > `findLeft` and `findBottom` > `findTop`), clamped
//    to the window, is one more box;
//  - a dropdown (`dropHeight` > 0) is `dropHeight` tall, never less than the chrome row nor more than
//    the window; with x-extents (`dropX1` > `dropX0`) it is one box between them, clamped to the
//    window, starting at `dropY0` when that is > 0 and at the chrome row otherwise, with its top-right
//    and bottom-left corners cut by `dropCut` when the box is big enough for that; without x-extents
//    it is a band across the whole width below the chrome row, when it is taller than that row;
//    either way the toolbar window is raised;
//  - the CSS sizes (the cover's values) are scaled to device pixels with `ToDevice()`, which rounds
//    half away from zero, as `MulDiv(value, dpi, 96)` does.
//
// A window with no size is not shaped at all (`Region::apply` is false). Nothing here touches a
// window, CEF, GDI or a lock: `tests/overlay_test.cpp` pins the rules and the old `UpdateChromeRegion`.
#pragma once

#include <vector>

namespace overlay {

// Where the toolbar covers the page, as the toolbar page reported it. All zero = nothing covered.
struct Cover {
    int sideReach = 0;          // CSS px: how far the side strip reaches over the page (0 = it does not)
    int dropHeight = 0;         // CSS px: the toolbar height the dropdown needs (0 = closed)
    int dropX0 = 0, dropX1 = 0; // CSS px: the dropdown's x-extent (none unless dropX1 > dropX0)
    int dropY0 = 0;             // CSS px: where the dropdown starts (0 = under the chrome row)
    int dropCut = 0;            // CSS px: the size of its cut corners (0 = square)

    // Each setter returns true when the value changed, so the caller updates the region once.
    bool SetSideReach(int px);
    void ClearSideReach();
    bool SetDropdown(int height, int x0, int x1, int y0, int cut);
    void ClearDropdown();
    bool DropdownOpen() const { return dropHeight > 0; }
};

// The toolbar window, in device pixels, except `dpi`.
struct Frame {
    int width = 0, height = 0;  // the window's size
    int chromeH = 0;            // the chrome row's height
    int sideW = 0;              // the side strip's width (0 when the strip is not shown)
    int sideBottom = 0;         // the side strip's bottom edge, from the top of the window
    int findLeft = 0, findTop = 0, findRight = 0, findBottom = 0;  // the find row beside the side strip (empty = none)
    int dpi = 96;
};

struct Point { int x = 0, y = 0; };

// A rectangle (left, top, right, bottom), with the right and bottom edges outside it, as GDI has them.
struct Rect { int left = 0, top = 0, right = 0, bottom = 0; };

// One part of the region: a rectangle, or with `cut` > 0 a rectangle whose top-right and bottom-left
// corners are cut off by `cut` device pixels.
struct Shape {
    Rect box;
    int cut = 0;

    // The corners in order: 4 for a rectangle, 6 for a cut-corner shape.
    std::vector<Point> Corners() const;
};

// The outcome: the shapes to union, and whether the toolbar window is raised first.
struct Region {
    bool apply = false;         // false: the window has no size, so nothing is set
    bool raise = false;         // the toolbar window goes to the top of the z-order
    std::vector<Shape> shapes;  // the chrome row first, then the others; their union is the region
};

// A CSS-pixel size in device pixels at `dpi`, rounded half away from zero (MulDiv(css, dpi, 96)).
int ToDevice(int css, int dpi);

Region Compute(const Cover& cover, const Frame& frame);

}  // namespace overlay
