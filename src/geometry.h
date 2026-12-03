// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The window geometry rules: where every part of the main window goes, from the client size, the
// DPI and the few flags the layout reads. `Compute()` is the one decision; `main.cpp` gathers the
// inputs from `g` and the settings, and places the windows with `SetWindowPos` from the result.
//
// The rules, in the order they are applied:
//  - the frame is 5 DIP on every side, and 0 while the window is maximized or fullscreen;
//  - the chrome row is 84 DIP tall, plus 28 for the bookmarks bar and 34 for the find bar (scaled
//    as one sum, not one row at a time);
//  - the chrome host starts as the chrome row and, when not fullscreen, is stretched down to the
//    top of the status bar: the toolbar browser covers the whole interior and its region clips it
//    back to the rows it may paint (this keeps a dropdown from flashing the page through it);
//  - the status bar is the bottom 24 DIP, inside the frame;
//  - the dock (the WhatsApp/Instagram/Discord panel) takes the left edge from the chrome row down
//    to the status bar, at least 300 DIP wide and at most 120 DIP narrower than the chrome row and
//    narrow enough to leave the page 200 DIP beside the panel;
//    its header is the top 30 DIP, its grip the right 4 DIP below the header;
//  - the content area is between the chrome row and the status bar; the performance panel takes
//    the right 340 DIP and the dock the left, each leaving the page at least 200 DIP;
//  - fullscreen ignores all of that and the content is the whole client;
//  - split view divides the content with a 4 DIP divider: the left pane gets the split ratio,
//    kept between a minimum of 240 DIP and the same minimum for the right pane (or half the
//    content when it is narrower than two panes).
//
// Nothing here touches a window, CEF, a file or a lock: the sizes go in, the rectangles come out,
// and `tests/geometry_test.cpp` pins every rule. A window too small for its parts leaves a part
// empty, never with a negative size; only the 300 DIP dock minimum can still reach past the edge.
#pragma once

namespace geometry {

// A rectangle in client pixels. The header stays free of RECT and HWND on purpose.
struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;
};

inline int Width(const Rect& r) { return r.right - r.left; }
inline int Height(const Rect& r) { return r.bottom - r.top; }

// What the rules read. The DPI is the monitor's, as `GetDpiForWindow()` reports it (96 = 100%).
struct Inputs {
    int clientWidth = 0, clientHeight = 0;
    unsigned dpi = 96;
    bool zoomed = false;        // maximized: no frame
    bool fullscreen = false;    // the content takes the whole client
    bool bookmarksBar = false;  // a 28 DIP row under the address bar
    bool findOpen = false;      // a 34 DIP row under the address bar
    bool panelOpen = false;     // the performance panel, on the right
    bool dockOpen = false;      // the dock, on the left
    int dockWidthDip = 500;     // the dock's width in DIP, as the setting or a drag left it
    bool split = false;         // two panes side by side
    double splitRatio = 0.5;    // the left pane's share of the content width
};

// Every rectangle the window places, in client pixels. A closed panel or an unsplit content area
// still has its fields filled: the panel is empty at the content's right edge, and both panes are
// the content with an empty divider.
struct Frames {
    int frame = 0;
    Rect chrome;      // the rows the toolbar paints: tab strip, address bar, bookmarks, find
    Rect chromeHost;  // the toolbar browser's window (full interior height, clipped by its region)
    Rect status;      // the GDI status bar
    Rect wa;          // the dock's whole column
    Rect waHeader;    // the dock's title bar
    Rect waGrip;      // the dock's drag handle at its right edge
    Rect waBrowser;   // the dock app's page
    Rect content;     // the page area
    Rect panel;       // the performance panel, right of the content
    Rect leftPane;    // split view: the left tab
    Rect rightPane;   // split view: the right tab
    Rect divider;     // split view: the gap between them
};

Frames Compute(const Inputs& in);

}  // namespace geometry
