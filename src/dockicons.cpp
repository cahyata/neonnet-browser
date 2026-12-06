// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "dockicons.h"
#include <algorithm>
using std::min;   // gdiplus.h uses the unqualified names and the build defines NOMINMAX
using std::max;
#include <objidl.h>
#include <gdiplus.h>

namespace dockicons {
namespace {

using namespace Gdiplus;

bool EnsureGdiplus() {
    static ULONG_PTR token = 0;
    static bool tried = false;
    if (!tried) {
        tried = true;
        GdiplusStartupInput in;
        if (GdiplusStartup(&token, &in, nullptr) != Ok) token = 0;
    }
    return token != 0;
}

// A rounded rectangle as a path, in the logo's 0..100 square.
void RoundedRect(GraphicsPath& p, float x, float y, float w, float h, float r) {
    const float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

void WhatsApp(Graphics& g) {
    SolidBrush green(Color(255, 0x25, 0xD3, 0x66));
    g.FillEllipse(&green, 0.f, 0.f, 100.f, 100.f);

    Pen white(Color(255, 255, 255, 255), 7.f);
    white.SetLineJoin(LineJoinRound);
    SolidBrush whiteFill(Color(255, 255, 255, 255));
    // the speech bubble: a ring with its tail at the lower left
    g.DrawEllipse(&white, 22.f, 20.f, 56.f, 56.f);
    const PointF tail[3] = { { 21.f, 83.f }, { 25.f, 62.f }, { 40.f, 73.f } };
    g.FillPolygon(&whiteFill, tail, 3);
    // the handset inside it
    Pen hand(Color(255, 255, 255, 255), 9.f);
    hand.SetStartCap(LineCapRound);
    hand.SetEndCap(LineCapRound);
    g.DrawBezier(&hand, PointF(39.f, 36.f), PointF(37.f, 50.f), PointF(50.f, 62.f), PointF(63.f, 61.f));
}

void Instagram(Graphics& g) {
    GraphicsPath body;
    RoundedRect(body, 0.f, 0.f, 100.f, 100.f, 28.f);
    LinearGradientBrush grad(PointF(0.f, 100.f), PointF(100.f, 0.f),
                             Color(255, 0xFE, 0xDA, 0x75), Color(255, 0x4F, 0x5B, 0xD5));
    const Color cols[5] = { Color(255, 0xFE, 0xDA, 0x75), Color(255, 0xFA, 0x7E, 0x1E), Color(255, 0xD6, 0x29, 0x76),
                            Color(255, 0x96, 0x2F, 0xBF), Color(255, 0x4F, 0x5B, 0xD5) };
    const REAL pos[5] = { 0.f, 0.22f, 0.5f, 0.78f, 1.f };
    grad.SetInterpolationColors(cols, pos, 5);
    g.FillPath(&grad, &body);

    Pen white(Color(255, 255, 255, 255), 7.f);
    GraphicsPath ring;
    RoundedRect(ring, 21.f, 21.f, 58.f, 58.f, 19.f);
    g.DrawPath(&white, &ring);
    g.DrawEllipse(&white, 36.f, 36.f, 28.f, 28.f);
    SolidBrush whiteFill(Color(255, 255, 255, 255));
    g.FillEllipse(&whiteFill, 63.f, 28.f, 9.f, 9.f);
}

void Discord(Graphics& g) {
    GraphicsPath body;
    RoundedRect(body, 0.f, 0.f, 100.f, 100.f, 28.f);
    SolidBrush blurple(Color(255, 0x58, 0x65, 0xF2));
    g.FillPath(&blurple, &body);

    // the mask: a wide visor with a short pointed ear at each lower corner
    SolidBrush whiteFill(Color(255, 255, 255, 255));
    GraphicsPath mask;
    RoundedRect(mask, 17.f, 26.f, 66.f, 44.f, 20.f);
    g.FillPath(&whiteFill, &mask);
    const PointF left[3] = { { 25.f, 62.f }, { 36.f, 62.f }, { 27.f, 77.f } };
    const PointF right[3] = { { 75.f, 62.f }, { 64.f, 62.f }, { 73.f, 77.f } };
    g.FillPolygon(&whiteFill, left, 3);
    g.FillPolygon(&whiteFill, right, 3);
    // the two eyes
    g.FillEllipse(&blurple, 33.f, 41.f, 11.f, 15.f);
    g.FillEllipse(&blurple, 56.f, 41.f, 11.f, 15.f);
}

}  // namespace

void Draw(HDC dc, int idx, const RECT& r, int pad) {
    if (idx < 0 || idx >= APPS || !EnsureGdiplus()) return;
    const int side = std::min(r.right - r.left, r.bottom - r.top) - 2 * pad;
    if (side < 4) return;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const float scale = static_cast<float>(side) / 100.f;
    const float x = (r.left + r.right) / 2.f - side / 2.f;
    const float y = (r.top + r.bottom) / 2.f - side / 2.f;
    g.TranslateTransform(x, y);
    g.ScaleTransform(scale, scale);
    if (idx == 0) WhatsApp(g);
    else if (idx == 1) Instagram(g);
    else Discord(g);
}

}  // namespace dockicons
