// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the toolbar overlay (overlay.h): the CSS-to-device scale, the Cover setters, the shapes
// Compute() returns for the cases that matter, and a sweep that checks them against the arithmetic
// UpdateChromeRegion() used before the move. Run with: build.ps1 -Test
#include "overlay.h"
#include "test.h"

#include <algorithm>
#include <vector>

namespace {

using overlay::Cover;
using overlay::Frame;
using overlay::Point;
using overlay::Rect;
using overlay::Region;
using overlay::Shape;

// The old UpdateChromeRegion() arithmetic, transcribed from main.cpp before the move: the same
// clamps, the same order, with the loose ints read from `g`. It is the reference for the sweep.
Region Legacy(const Cover& g, int w, int h, int navH, int sideW0, int sideBottom, int dpi) {
    Region out;
    if (w <= 0 || h <= 0) return out;
    out.apply = true;
    auto S = [&](int dip) { return overlay::ToDevice(dip, dpi); };
    int sideW = std::max(0, sideW0);
    if (sideW > 0 && g.sideReach > 0) sideW = std::min(w, std::max(sideW, S(g.sideReach)));
    const bool sideOver = sideW > 0 && g.sideReach > 0;
    // rows(): the chrome row, and the strip when it is shown
    out.shapes.push_back(Shape{ Rect{ 0, 0, w, navH }, 0 });
    if (sideW > 0) out.shapes.push_back(Shape{ Rect{ 0, navH, std::min(w, sideW), std::min(h, std::max(navH, sideBottom)) }, 0 });
    out.raise = sideOver;
    if (g.dropHeight > 0) {
        out.raise = true;
        const int dropH = std::min(h, std::max(navH, S(g.dropHeight)));
        if (g.dropX1 > g.dropX0) {
            const int y0 = (g.dropY0 > 0) ? std::max(navH, S(g.dropY0)) : navH;
            const int bx0 = std::max(0, S(g.dropX0)), bx1 = std::min(w, S(g.dropX1));
            Shape b{ Rect{ bx0, y0, bx1, dropH }, 0 };
            if (g.dropCut > 0 && bx1 - bx0 > 2 * S(g.dropCut) && dropH - y0 > 2 * S(g.dropCut)) b.cut = S(g.dropCut);
            out.shapes.push_back(b);
        } else if (dropH > navH) {
            out.shapes.push_back(Shape{ Rect{ 0, navH, w, dropH }, 0 });
        }
    }
    return out;
}

bool SameShapes(const Region& a, const Region& b) {
    if (a.apply != b.apply || a.raise != b.raise || a.shapes.size() != b.shapes.size()) return false;
    for (size_t i = 0; i < a.shapes.size(); i++) {
        const Shape& p = a.shapes[i];
        const Shape& q = b.shapes[i];
        if (p.box.left != q.box.left || p.box.top != q.box.top || p.box.right != q.box.right || p.box.bottom != q.box.bottom) return false;
        if (p.cut != q.cut) return false;
        const auto pc = p.Corners(), qc = q.Corners();
        if (pc.size() != qc.size()) return false;
        for (size_t k = 0; k < pc.size(); k++) if (pc[k].x != qc[k].x || pc[k].y != qc[k].y) return false;
    }
    return true;
}

Frame Win(int w, int h, int navH, int sideW = 0, int sideBottom = 0, int dpi = 96) {
    Frame f;
    f.width = w;
    f.height = h;
    f.chromeH = navH;
    f.sideW = sideW;
    f.sideBottom = sideBottom;
    f.dpi = dpi;
    return f;
}

bool IsRect(const Shape& s, int l, int t, int r, int b) {
    return s.cut == 0 && s.box.left == l && s.box.top == t && s.box.right == r && s.box.bottom == b;
}

// The scale: MulDiv(css, dpi, 96), halves away from zero.
static void ScaleRule() {
    CHECK(overlay::ToDevice(0, 96) == 0);
    CHECK(overlay::ToDevice(100, 96) == 100);
    CHECK(overlay::ToDevice(3, 120) == 4);      // 3.75
    CHECK(overlay::ToDevice(-3, 120) == -4);
    CHECK(overlay::ToDevice(1, 144) == 2);      // 1.5 rounds away from zero
    CHECK(overlay::ToDevice(200, 144) == 300);
    CHECK(overlay::ToDevice(400, 192) == 800);
}

// The setters report a change once, and a clear leaves nothing behind.
static void CoverSetters() {
    Cover c;
    CHECK(!c.DropdownOpen());
    CHECK(c.SetDropdown(200, 100, 500, 0, 10));
    CHECK(c.DropdownOpen());
    CHECK(!c.SetDropdown(200, 100, 500, 0, 10));   // the same values again: no change
    CHECK(c.SetDropdown(200, 100, 500, 0, 11));    // the cut differs: a change
    CHECK(c.dropCut == 11);
    c.ClearDropdown();
    CHECK(!c.DropdownOpen());
    CHECK(c.dropX0 == 0 && c.dropX1 == 0 && c.dropY0 == 0 && c.dropCut == 0 && c.dropHeight == 0);
    CHECK(c.SetSideReach(400));
    CHECK(!c.SetSideReach(400));
    CHECK(c.SetSideReach(0));
    CHECK(c.sideReach == 0);
    c.SetSideReach(160);
    c.ClearSideReach();
    CHECK(c.sideReach == 0);
}

// Hand-worked cases: a 800 x 600 window, chrome row 84, at 96 DPI unless said otherwise.
static void GoldenRegions() {
    Cover c;
    // closed, no strip: the chrome row alone, not raised
    Region r = overlay::Compute(c, Win(800, 600, 84));
    CHECK(r.apply && !r.raise && r.shapes.size() == 1);
    CHECK(IsRect(r.shapes[0], 0, 0, 800, 84));

    // the strip shown, not reaching over the page: a plain strip under the row
    r = overlay::Compute(c, Win(800, 600, 84, 240, 560));
    CHECK(r.shapes.size() == 2 && !r.raise);
    CHECK(IsRect(r.shapes[1], 0, 84, 240, 560));

    // the strip reaching 400 px over the page: wider, and raised
    c.SetSideReach(400);
    r = overlay::Compute(c, Win(800, 600, 84, 240, 560));
    CHECK(r.raise && r.shapes.size() == 2);
    CHECK(IsRect(r.shapes[1], 0, 84, 400, 560));

    // the same reach in a 300 px window: the strip is no wider than the window
    r = overlay::Compute(c, Win(300, 600, 84, 240, 560));
    CHECK(IsRect(r.shapes[1], 0, 84, 300, 560));

    // a reach narrower than the strip never shrinks it
    Cover narrow;
    narrow.SetSideReach(100);
    r = overlay::Compute(narrow, Win(800, 600, 84, 240, 560));
    CHECK(IsRect(r.shapes[1], 0, 84, 240, 560));

    // a dropdown 200 px tall, no x-extents: a band across the window under the row
    Cover d;
    d.SetDropdown(200, 0, 0, 0, 0);
    r = overlay::Compute(d, Win(800, 600, 84));
    CHECK(r.raise && r.shapes.size() == 2);
    CHECK(IsRect(r.shapes[1], 0, 84, 800, 200));

    // a dropdown shorter than the row: the row alone, still raised
    Cover small;
    small.SetDropdown(40, 0, 0, 0, 0);
    r = overlay::Compute(small, Win(800, 600, 84));
    CHECK(r.raise && r.shapes.size() == 1);

    // a dropdown taller than the window: stops at the window's bottom
    Cover tall;
    tall.SetDropdown(900, 0, 0, 0, 0);
    r = overlay::Compute(tall, Win(800, 150, 84));
    CHECK(IsRect(r.shapes[1], 0, 84, 800, 150));

    // a box from x 100 to 500, under the row, square
    Cover box;
    box.SetDropdown(200, 100, 500, 0, 0);
    r = overlay::Compute(box, Win(800, 600, 84));
    CHECK(r.shapes.size() == 2 && IsRect(r.shapes[1], 100, 84, 500, 200));

    // the same box with cut corners of 10 px, starting at y 120: the outline has six corners
    Cover cut;
    cut.SetDropdown(200, 100, 500, 120, 10);
    r = overlay::Compute(cut, Win(800, 600, 84));
    const Shape& s = r.shapes[1];
    CHECK(s.cut == 10 && s.box.left == 100 && s.box.top == 120 && s.box.right == 500 && s.box.bottom == 200);
    const std::vector<Point> pts = s.Corners();
    CHECK(pts.size() == 6);
    const int want[6][2] = { { 100, 120 }, { 490, 120 }, { 500, 130 }, { 500, 200 }, { 110, 200 }, { 100, 190 } };
    for (size_t i = 0; i < 6 && i < pts.size(); i++) CHECK(pts[i].x == want[i][0] && pts[i].y == want[i][1]);

    // a cut that the box cannot keep (only 30 px tall under y 170, corner 50): square
    Cover tight;
    tight.SetDropdown(200, 100, 500, 170, 50);
    r = overlay::Compute(tight, Win(800, 600, 84));
    CHECK(r.shapes[1].cut == 0 && IsRect(r.shapes[1], 100, 170, 500, 200));

    // x-extents past the window are clamped to it, and a negative start to 0
    Cover wide;
    wide.SetDropdown(200, -20, 900, 0, 0);
    r = overlay::Compute(wide, Win(800, 600, 84));
    CHECK(IsRect(r.shapes[1], 0, 84, 800, 200));

    // at 144 DPI (150%) the CSS heights scale: 200 px is 300 device px
    Cover hi;
    hi.SetDropdown(200, 0, 0, 0, 0);
    r = overlay::Compute(hi, Win(800, 600, 84, 0, 0, 144));
    CHECK(IsRect(r.shapes[1], 0, 84, 800, 300));

    // a window with no size: nothing to set
    r = overlay::Compute(c, Win(0, 600, 84));
    CHECK(!r.apply && r.shapes.empty());
    r = overlay::Compute(c, Win(800, 0, 84));
    CHECK(!r.apply && r.shapes.empty());
}

// Every combination of a small set of values gives the rectangles the old arithmetic gave.
static void SameAsBefore() {
    const int widths[] = { 0, 300, 800 }, heights[] = { 0, 120, 600 }, rows[] = { 0, 84, 700 };
    const int sides[] = { 0, 240 }, sideBottoms[] = { 50, 560 }, dpis[] = { 96, 144 };
    const int reaches[] = { 0, 400 }, drops[] = { 0, 40, 200, 900 }, cuts[] = { 0, 10, 50 };
    const int xs[][2] = { { 0, 0 }, { 100, 500 }, { 500, 100 }, { -20, 900 } }, y0s[] = { 0, 150 };
    int cases = 0;
    for (int w : widths) for (int h : heights) for (int navH : rows)
    for (int side : sides) for (int sb : sideBottoms) for (int dpi : dpis)
    for (int reach : reaches) for (int drop : drops) for (const auto& x : xs)
    for (int y0 : y0s) for (int cut : cuts) {
        Cover c;
        c.SetSideReach(reach);
        c.SetDropdown(drop, x[0], x[1], y0, cut);
        const Region got = overlay::Compute(c, Win(w, h, navH, side, sb, dpi));
        const Region want = Legacy(c, w, h, navH, side, sb, dpi);
        CHECK(SameShapes(got, want));
        cases++;
    }
    CHECK(cases == 41472);
}

}  // namespace

void OverlayTests() {
    ScaleRule();
    CoverSetters();
    GoldenRegions();
    SameAsBefore();
}
