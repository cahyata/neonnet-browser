// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The toolbar overlay rules of overlay.h: the side strip and the dropdown the toolbar covers the page
// with, turned into the shapes of the toolbar window's region. The arithmetic is the one
// UpdateChromeRegion() used, in the same order, so the region is the same.
#include "overlay.h"

#include <algorithm>

namespace overlay {

bool Cover::SetSideReach(int px) {
    if (px == sideReach) return false;
    sideReach = px;
    return true;
}

void Cover::ClearSideReach() { sideReach = 0; }

bool Cover::SetDropdown(int height, int x0, int x1, int y0, int cut) {
    if (height == dropHeight && x0 == dropX0 && x1 == dropX1 && y0 == dropY0 && cut == dropCut) return false;
    dropHeight = height;
    dropX0 = x0;
    dropX1 = x1;
    dropY0 = y0;
    dropCut = cut;
    return true;
}

void Cover::ClearDropdown() {
    dropHeight = 0;
    dropX0 = 0;
    dropX1 = 0;
    dropY0 = 0;
    dropCut = 0;
}

int ToDevice(int css, int dpi) {
    // MulDiv(css, dpi, 96): the product over 96, rounded half away from zero
    const long long p = static_cast<long long>(css) * dpi;
    const long long mag = p < 0 ? -p : p;
    const long long q = (mag + 48) / 96;
    return static_cast<int>(p < 0 ? -q : q);
}

std::vector<Point> Shape::Corners() const {
    const Rect& b = box;
    if (cut <= 0) return { { b.left, b.top }, { b.right, b.top }, { b.right, b.bottom }, { b.left, b.bottom } };
    const int c = cut;
    return { { b.left, b.top }, { b.right - c, b.top }, { b.right, b.top + c },
             { b.right, b.bottom }, { b.left + c, b.bottom }, { b.left, b.bottom - c } };
}

Region Compute(const Cover& cover, const Frame& frame) {
    Region out;
    if (frame.width <= 0 || frame.height <= 0) return out;
    out.apply = true;
    const int w = frame.width, h = frame.height, navH = frame.chromeH;

    // the chrome row, and with the tabs on the side the strip down the left edge
    out.shapes.push_back(Shape{ Rect{ 0, 0, w, navH }, 0 });
    int sideW = std::max(0, frame.sideW);
    if (sideW > 0 && cover.sideReach > 0) sideW = std::min(w, std::max(sideW, ToDevice(cover.sideReach, frame.dpi)));
    const bool sideOver = sideW > 0 && cover.sideReach > 0;
    if (sideW > 0) {
        out.shapes.push_back(Shape{ Rect{ 0, navH, std::min(w, sideW),
                                          std::min(h, std::max(navH, frame.sideBottom)) }, 0 });
    }
    const int fl = std::max(0, frame.findLeft), fr = std::min(w, frame.findRight);
    const int ft = std::max(0, frame.findTop), fb = std::min(h, frame.findBottom);
    if (fr > fl && fb > ft) out.shapes.push_back(Shape{ Rect{ fl, ft, fr, fb }, 0 });
    out.raise = sideOver;

    if (cover.DropdownOpen()) {
        out.raise = true;
        const int dropH = std::min(h, std::max(navH, ToDevice(cover.dropHeight, frame.dpi)));
        if (cover.dropX1 > cover.dropX0) {
            const int y0 = cover.dropY0 > 0 ? std::max(navH, ToDevice(cover.dropY0, frame.dpi)) : navH;
            const int bx0 = std::max(0, ToDevice(cover.dropX0, frame.dpi));
            const int bx1 = std::min(w, ToDevice(cover.dropX1, frame.dpi));
            const int c = ToDevice(cover.dropCut, frame.dpi);
            Shape box{ Rect{ bx0, y0, bx1, dropH }, 0 };
            // cut corners only when the popup is big enough to keep them
            if (cover.dropCut > 0 && bx1 - bx0 > 2 * c && dropH - y0 > 2 * c) box.cut = c;
            out.shapes.push_back(box);
        } else if (dropH > navH) {
            out.shapes.push_back(Shape{ Rect{ 0, navH, w, dropH }, 0 });
        }
    }
    return out;
}

}  // namespace overlay
