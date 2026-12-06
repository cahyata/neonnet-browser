// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The owner-drawn NeonNet windows: the ≡ and right-click menus, the dialog used for page
// alerts and permission prompts, and the status toast. See winui.h for what main.cpp passes in.

#include "winui.h"

#include "menuacc.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace winui {

namespace {

// Colours of the painted sections; the live theme comes in through Env::theme.
const int MENU_CUT_DIP = 10;
ULONGLONG s_menuClosedAt = 0;

int Sc(const Env& e, int dip) { return e.scale(dip); }
bool Closing(const Env& e) { return e.closing && *e.closing; }

// ---------------------------------------------------------------------------
// The ≡ menu: a popup window painted in the NeonNet theme (a native menu cannot be
// recolored or given clipped corners). RunMenu() runs its own message loop, like
// TrackPopupMenu, and returns the chosen command or 0.

struct MenuState : MenuAccSource {
    const Env* env = nullptr;
    std::vector<MenuItem> items;
    std::vector<RECT> rows;            // unscrolled content coordinates: rows[0].top is the header height
    HFONT font = nullptr;
    int hot = -1, result = 0;
    bool done = false, tracking = false;
    std::wstring title = L"MENU";
    // On a short screen the window is capped to the work area and the rows scroll inside the item
    // area, between the fixed header and the bottom margin. Both stay 0/equal when the menu fits.
    int headerH = 0, itemBottom = 0;   // window coordinates of the item area
    int scroll = 0, maxScroll = 0;     // scroll is in pixels, 0 while the whole menu fits
    int wheelAcc = 0;                  // partial mouse-wheel delta, carried to the next notch
    int rowH = 0;                      // height of a command row, the step of one wheel notch

    // Screen readers: the window, what it tells them, and the highlight they were last told about.
    HWND hwnd = nullptr;
    std::shared_ptr<MenuAccLink> acc;
    int notifiedHot = -1;

    std::wstring AccTitle() const override { return title; }
    int AccRowCount() const override { return (int)items.size(); }
    AccRow AccGetRow(int i) const override {
        AccRow r;
        const MenuItem& it = items[i];
        r.separator = !it.cmd;
        r.name = it.text;
        r.keys = it.keys;
        r.disabled = it.disabled;
        r.checked = it.checked;
        r.hot = i == hot;
        // where the row is drawn now, and whether any of it is inside the item area
        r.rect = { rows[i].left, rows[i].top - scroll, rows[i].right, rows[i].bottom - scroll };
        r.visible = r.rect.bottom > headerH && r.rect.top < itemBottom;
        return r;
    }
    void AccSelect(int i) override;
    void AccInvoke(int i) override {
        if (i >= 0 && i < (int)items.size() && items[i].cmd && !items[i].disabled) { result = items[i].cmd; done = true; }
    }
};

bool Selectable(const MenuState& st, int i) {
    return i >= 0 && i < (int)st.items.size() && st.items[i].cmd && !st.items[i].disabled;
}

int MenuHit(const MenuState& st, POINT p) {
    if (p.y < st.headerH || p.y >= st.itemBottom) return -1;   // header or bottom margin
    const int contentY = p.y + st.scroll;
    for (size_t i = 0; i < st.rows.size(); i++) {
        const RECT& r = st.rows[i];
        if (p.x >= r.left && p.x < r.right && contentY >= r.top && contentY < r.bottom && Selectable(st, (int)i))
            return (int)i;
    }
    return -1;
}

// Scrolls the least amount that shows row i whole, clamped to the content.
void EnsureVisible(MenuState& st, int i) {
    if (st.maxScroll <= 0 || st.itemBottom <= st.headerH || i < 0 || i >= (int)st.rows.size()) return;
    if (st.rows[i].top - st.scroll < st.headerH) st.scroll = st.rows[i].top - st.headerH;
    else if (st.rows[i].bottom - st.scroll > st.itemBottom) st.scroll = st.rows[i].bottom - st.itemBottom;
    st.scroll = std::clamp(st.scroll, 0, st.maxScroll);
}

void MenuState::AccSelect(int i) {
    if (i < 0 || i >= (int)items.size() || !items[i].cmd || items[i].disabled) return;
    hot = i;
    EnsureVisible(*this, i);
    if (hwnd) {
        InvalidateRect(hwnd, nullptr, FALSE);
        if (acc && notifiedHot != hot) { notifiedHot = hot; NotifyWinEvent(EVENT_OBJECT_FOCUS, hwnd, OBJID_CLIENT, hot + 1); }
    }
}

// How many rows fit in the item area now: the step for Page Up / Page Down.
int VisibleRows(const MenuState& st) {
    int n = 0;
    for (const RECT& r : st.rows)
        if (r.top - st.scroll >= st.headerH && r.bottom - st.scroll <= st.itemBottom) n++;
    return std::max(1, n);
}

// Where the text starts: further right when any row has an icon.
int MenuTextLeft(const Env& env, const MenuState& st) {
    for (const auto& it : st.items) if (!it.icon.empty()) return Sc(env, 46);
    return Sc(env, 32);
}

// Thin dark lines over the window, like the CRT effect of the rest of the UI. Rects in skip
// keep the lines off their text (the menu's command rows).
void PaintScanlines(const Env& env, HDC mem, int w, int h, const std::vector<RECT>* skip = nullptr) {
    if (env.scanlines && env.scanlines()) {
        BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), 1, 1, 1, 32, BI_RGB };
        void* bits = nullptr;
        HBITMAP dot = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dot && bits) {
            *(DWORD*)bits = 0x2E000000;   // black, alpha 0.18 (premultiplied)
            HDC dd = CreateCompatibleDC(mem);
            HGDIOBJ od = SelectObject(dd, dot);
            BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            int step = std::max(3, Sc(env, 3));
            std::vector<RECT> cuts;
            for (int y = 2; y < h; y += step) {
                if (!skip) {
                    GdiAlphaBlend(mem, 0, y, w, 1, dd, 0, 0, 1, 1, bf);
                    continue;
                }
                cuts.clear();
                for (const RECT& r : *skip)
                    if (y >= r.top && y < r.bottom)
                        cuts.push_back({ std::max(0, (int)r.left), y, std::min(w, (int)r.right), y + 1 });
                std::sort(cuts.begin(), cuts.end(), [](const RECT& a, const RECT& b) { return a.left < b.left; });
                int x = 0;
                for (const RECT& c : cuts) {
                    if (c.right <= x) continue;
                    if (c.left > x) GdiAlphaBlend(mem, x, y, c.left - x, 1, dd, 0, 0, 1, 1, bf);
                    x = std::max(x, (int)c.right);
                }
                if (x < w) GdiAlphaBlend(mem, x, y, w - x, 1, dd, 0, 0, 1, 1, bf);
            }
            SelectObject(dd, od); DeleteDC(dd);
        }
        if (dot) DeleteObject(dot);
    }
}

// A small notch at the top or bottom edge of the item area says that the rows scroll: the menu
// is taller than the screen, so the header stays put and the commands move under it.
void PaintScrollHint(const Env& env, HDC mem, const MenuState& st, int w, bool up) {
    const int bw = Sc(env, 18), bh = Sc(env, 13);
    RECT box{ (w - bw) / 2, up ? st.headerH : st.itemBottom - bh, (w + bw) / 2, up ? st.headerH + bh : st.itemBottom };
    HBRUSH bg = CreateSolidBrush(env.theme.menuBg());
    FillRect(mem, &box, bg);
    DeleteObject(bg);
    SetTextColor(mem, env.theme.muted());
    DrawTextW(mem, up ? L"\x25B2" : L"\x25BC", -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void PaintMenu(const Env& env, HWND hwnd, MenuState& st, HDC hdc) {
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom, c = Sc(env, MENU_CUT_DIP);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    HBRUSH bg = CreateSolidBrush(env.theme.menuBg()); FillRect(mem, &rc, bg); DeleteObject(bg);
    SelectObject(mem, st.font);
    SetBkMode(mem, TRANSPARENT);

    // header
    RECT hr{ Sc(env, 14), Sc(env, 4), w - Sc(env, 14), Sc(env, 22) };
    SetTextColor(mem, env.theme.yellow());
    std::wstring head = L"> " + st.title;
    DrawTextW(mem, head.c_str(), -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    const int textLeft = MenuTextLeft(env, st);
    HFONT iconFont = CreateFontW(-Sc(env, 15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe Fluent Icons");
    // The rows scroll as a block under the fixed header; the clip keeps them out of the header
    // and the bottom margin. With no scroll the origin is unchanged, so a short menu paints as before.
    const int saved = SaveDC(mem);
    IntersectClipRect(mem, 0, st.headerH, w, st.itemBottom);
    SetViewportOrgEx(mem, 0, -st.scroll, nullptr);
    for (size_t i = 0; i < st.items.size(); i++) {
        const MenuItem& it = st.items[i];
        RECT r = st.rows[i];
        if (!it.cmd) {
            HPEN pen = CreatePen(PS_SOLID, 1, env.theme.separator());
            HGDIOBJ op = SelectObject(mem, pen);
            int y = (r.top + r.bottom) / 2;
            MoveToEx(mem, r.left + Sc(env, 10), y, nullptr); LineTo(mem, r.right - Sc(env, 10), y);
            SelectObject(mem, op); DeleteObject(pen);
            continue;
        }
        bool hot = (int)i == st.hot;
        if (hot) {
            // highlighted row with a clipped right edge, like the tabs
            RECT f{ r.left + Sc(env, 4), r.top, r.right - Sc(env, 4), r.bottom };
            int k = Sc(env, 7);
            POINT pts[5] = { {f.left, f.top}, {f.right - k, f.top}, {f.right, f.top + k}, {f.right, f.bottom}, {f.left, f.bottom} };
            HBRUSH hb = CreateSolidBrush(env.theme.secondary());
            HRGN rg = CreatePolygonRgn(pts, 5, WINDING);
            FillRgn(mem, rg, hb);
            DeleteObject(rg); DeleteObject(hb);
        }
        COLORREF tc = it.disabled ? env.theme.dim() : hot ? env.theme.menuBg() : it.accent ? env.theme.accent() : env.theme.text();
        COLORREF kc = it.disabled ? env.theme.dim() : hot ? env.theme.menuBg() : env.theme.muted();
        if (it.checked) {
            // with icons the marker sits in the left margin, so it does not cover the icon
            RECT cr{ r.left + Sc(env, textLeft > Sc(env, 32) ? 5 : 12), r.top, r.left + Sc(env, 30), r.bottom };
            SetTextColor(mem, hot ? env.theme.menuBg() : env.theme.accent());
            DrawTextW(mem, L"\x25A0", -1, &cr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        if (!it.icon.empty()) {
            RECT ir{ r.left + Sc(env, 16), r.top, r.left + Sc(env, 38), r.bottom };
            HGDIOBJ of = SelectObject(mem, iconFont);
            SetTextColor(mem, tc);
            DrawTextW(mem, it.icon.c_str(), -1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(mem, of);
        }
        RECT tr{ r.left + textLeft, r.top, r.right - Sc(env, 16), r.bottom };
        SetTextColor(mem, tc);
        DrawTextW(mem, it.text.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SetTextColor(mem, kc);
        DrawTextW(mem, it.keys.c_str(), -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    RestoreDC(mem, saved);
    DeleteObject(iconFont);
    if (st.maxScroll > 0) {
        if (st.scroll > 0) PaintScrollHint(env, mem, st, w, true);
        if (st.scroll < st.maxScroll) PaintScrollHint(env, mem, st, w, false);
    }
    // The scanlines stay on the header, separators and margins but not over the command text.
    // The skip rects are in window coordinates, like the rows just drawn.
    std::vector<RECT> skip;
    for (size_t i = 0; i < st.items.size(); i++) {
        if (!st.items[i].cmd) continue;
        RECT r{ st.rows[i].left, st.rows[i].top - st.scroll, st.rows[i].right, st.rows[i].bottom - st.scroll };
        r.top = std::max((LONG)st.headerH, r.top);
        r.bottom = std::min((LONG)st.itemBottom, r.bottom);
        if (r.bottom > r.top) skip.push_back(r);
    }
    PaintScanlines(env, mem, w, h, &skip);

    // frame: pink outline following the clipped corners (top-right and bottom-left)
    HPEN pink = CreatePen(PS_SOLID, 1, env.theme.accent());
    HGDIOBJ op = SelectObject(mem, pink);
    POINT pts[7] = { {0, 0}, {w - c - 1, 0}, {w - 1, c}, {w - 1, h - 1}, {c, h - 1}, {0, h - c - 1}, {0, 0} };
    Polyline(mem, pts, 7);
    SelectObject(mem, op); DeleteObject(pink);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
}

// Moves the highlight `steps` selectable rows in `dir`, wrapping like a native menu, then scrolls
// the new row into view.
void MenuMoveHot(HWND hwnd, MenuState& st, int dir, int steps = 1) {
    int n = (int)st.items.size();
    int i = st.hot;
    for (int s = 0; s < steps; s++) {
        bool found = false;
        for (int k = 0; k < n; k++) {
            i = (i < 0) ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
            if (Selectable(st, i)) { st.hot = i; found = true; break; }
        }
        if (!found) break;
    }
    EnsureVisible(st, st.hot);
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK MenuProcInner(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = (MenuState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        if (st) PaintMenu(*st->env, hwnd, *st, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!st) break;
        if (!st->tracking) {
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            st->tracking = TrackMouseEvent(&tme) != FALSE;
        }
        int hot = MenuHit(*st, { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        if (hot != st->hot) { st->hot = hot; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st) { st->tracking = false; st->hot = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_MOUSEWHEEL: {
        if (!st) break;
        st->wheelAcc += GET_WHEEL_DELTA_WPARAM(wp);
        const int notch = st->wheelAcc / WHEEL_DELTA;
        if (!notch) return 0;
        st->wheelAcc -= notch * WHEEL_DELTA;
        if (st->maxScroll <= 0) return 0;
        int scroll = std::clamp(st->scroll - notch * 3 * std::max(1, st->rowH), 0, st->maxScroll);
        if (scroll != st->scroll) {
            st->scroll = scroll;
            // the row under the pointer is a different one now
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ScreenToClient(hwnd, &p);
            // a pointer outside the rows (the keyboard is in use) leaves the highlight alone
            if (p.y >= st->headerH && p.y < st->itemBottom) st->hot = MenuHit(*st, p);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (st) {
            int i = MenuHit(*st, { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
            if (i >= 0) { st->result = st->items[i].cmd; st->done = true; }
        }
        return 0;
    case WM_KEYDOWN:
        if (!st) break;
        if (wp == VK_DOWN || wp == VK_TAB) MenuMoveHot(hwnd, *st, 1);
        else if (wp == VK_UP) MenuMoveHot(hwnd, *st, -1);
        else if (wp == VK_NEXT) MenuMoveHot(hwnd, *st, 1, VisibleRows(*st));
        else if (wp == VK_PRIOR) MenuMoveHot(hwnd, *st, -1, VisibleRows(*st));
        else if (wp == VK_HOME) { st->hot = -1; MenuMoveHot(hwnd, *st, 1); }
        else if (wp == VK_END) { st->hot = -1; MenuMoveHot(hwnd, *st, -1); }
        else if ((wp == VK_RETURN || wp == VK_SPACE) && Selectable(*st, st->hot)) { st->result = st->items[st->hot].cmd; st->done = true; }
        else if (wp == VK_ESCAPE || wp == VK_MENU || wp == VK_F10) st->done = true;
        return 0;
    case WM_CHAR: {
        if (!st) break;
        // Type-ahead: a printable key moves the highlight to the next row whose text starts
        // with that letter, so pressing the same letter again cycles. It never activates.
        if (wp < 32 || wp > 0xFFFF || (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000)) return 0;
        const wchar_t want = (wchar_t)towlower((wchar_t)wp);
        const int n = (int)st->items.size();
        const int start = st->hot < 0 ? 0 : st->hot + 1;
        for (int k = 0; k < n; k++) {
            const int i = (start + k) % n;
            if (!Selectable(*st, i) || st->items[i].text.empty()) continue;
            if ((wchar_t)towlower(st->items[i].text[0]) == want) { st->hot = i; break; }
        }
        EnsureVisible(*st, st->hot);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_SYSKEYDOWN:
        if (st && (wp == VK_MENU || wp == VK_F10 || wp == VK_F4)) st->done = true;   // Alt+F4 closes the menu, other Alt+key are ignored
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && st) st->done = true;   // clicked somewhere else
        return 0;
    case WM_MOUSEACTIVATE: return MA_ACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// The menu's window procedure: answers screen readers (WM_GETOBJECT) and tells them when the
// highlight moves, whichever of the many places moved it.
LRESULT CALLBACK MenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_GETOBJECT) {
        auto* st = (MenuState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (st && st->acc) {
            LRESULT r = AnswerMenuGetObject(st->acc, wp, lp);
            if (r) return r;
        }
    }
    const LRESULT r = MenuProcInner(hwnd, msg, wp, lp);
    auto* st = (MenuState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (st && st->acc && st->hot != st->notifiedHot) {
        st->notifiedHot = st->hot;
        if (st->hot >= 0) NotifyWinEvent(EVENT_OBJECT_FOCUS, hwnd, OBJID_CLIENT, st->hot + 1);
    }
    return r;
}

// ---------------------------------------------------------------------------
// Dialogs in the NeonNet theme: page alerts, permission prompts, sign-in.
// One window type: a title, a message, optional text boxes and buttons, drawn like the menus.

void PaintDialog(const Env& env, HWND hwnd, DlgState& st, HDC hdc) {
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom, c = Sc(env, MENU_CUT_DIP);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    HBRUSH bg = CreateSolidBrush(env.theme.menuBg()); FillRect(mem, &rc, bg); DeleteObject(bg);
    SelectObject(mem, st.font);
    SetBkMode(mem, TRANSPARENT);

    RECT hr{ Sc(env, 18), Sc(env, 8), w - Sc(env, 18), Sc(env, 30) };
    SetTextColor(mem, env.theme.yellow());
    std::wstring head = L"> " + st.title;
    DrawTextW(mem, head.c_str(), -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SetTextColor(mem, env.theme.text());
    DrawTextW(mem, st.message.c_str(), -1, &st.msgR, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

    for (auto& f : st.fields) {
        SetTextColor(mem, env.theme.muted());
        DrawTextW(mem, f.label.c_str(), -1, &f.labelR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        HBRUSH eb = CreateSolidBrush(env.theme.bg()); FillRect(mem, &f.boxR, eb); DeleteObject(eb);
        HPEN pen = CreatePen(PS_SOLID, 1, env.theme.secondary());
        HGDIOBJ op = SelectObject(mem, pen);
        HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, f.boxR.left, f.boxR.top, f.boxR.right, f.boxR.bottom);
        SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(pen);
    }

    for (size_t i = 0; i < st.buttons.size(); i++) {
        const DlgButton& b = st.buttons[i];
        bool hot = (int)i == st.hot, def = b.id == st.defId;
        int k = Sc(env, 7);
        POINT pts[5] = { {b.r.left, b.r.top}, {b.r.right - k, b.r.top}, {b.r.right, b.r.top + k}, {b.r.right, b.r.bottom}, {b.r.left, b.r.bottom} };
        HRGN rg = CreatePolygonRgn(pts, 5, WINDING);
        HBRUSH fill = CreateSolidBrush(hot ? env.theme.secondary() : def ? env.theme.accent() : env.theme.menuBg());
        FillRgn(mem, rg, fill);
        if (!hot && !def) { HBRUSH fr = CreateSolidBrush(env.theme.muted()); FrameRgn(mem, rg, fr, 1, 1); DeleteObject(fr); }
        DeleteObject(fill); DeleteObject(rg);
        SetTextColor(mem, hot || def ? env.theme.menuBg() : env.theme.text());
        RECT tr = b.r;
        DrawTextW(mem, b.text.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    PaintScanlines(env, mem, w, h);
    HPEN pink = CreatePen(PS_SOLID, 1, env.theme.accent());
    HGDIOBJ op = SelectObject(mem, pink);
    POINT pts[7] = { {0, 0}, {w - c - 1, 0}, {w - 1, c}, {w - 1, h - 1}, {c, h - 1}, {0, h - c - 1}, {0, 0} };
    Polyline(mem, pts, 7);
    SelectObject(mem, op); DeleteObject(pink);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
}

// ---------------------------------------------------------------------------
// Brief neon toast in the top-right corner of the viewport (2 seconds).

struct ToastState {
    Env env;
    HWND hwnd = nullptr;
    std::wstring text;
    ULONGLONG shownAt = 0;
    BYTE alpha = 0;
};
ToastState s_toast;

HFONT ToastFont(const Env& env) {
    return CreateFontW(-Sc(env, 12), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, env.face);
}

void PaintToast(const Env& env, HWND hwnd, HDC hdc) {
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom, c = Sc(env, MENU_CUT_DIP);
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(env.theme.menuBg());
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    // Left neon accent stripe
    RECT stripe{ 0, 0, Sc(env, 4), h };
    HBRUSH sb = CreateSolidBrush(env.theme.secondary());
    FillRect(mem, &stripe, sb);
    DeleteObject(sb);

    HFONT font = ToastFont(env);
    HGDIOBJ oldFont = SelectObject(mem, font);
    SetBkMode(mem, TRANSPARENT);

    RECT pr{ Sc(env, 12), 0, Sc(env, 28), h };
    SetTextColor(mem, env.theme.secondary());
    DrawTextW(mem, L">", -1, &pr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT tr{ Sc(env, 26), 0, w - Sc(env, 14), h };
    SetTextColor(mem, env.theme.text());
    DrawTextW(mem, s_toast.text.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SelectObject(mem, oldFont);
    DeleteObject(font);

    PaintScanlines(env, mem, w, h);

    HPEN border = CreatePen(PS_SOLID, 1, env.theme.accent());
    HGDIOBJ op = SelectObject(mem, border);
    POINT pts[7] = { {0, 0}, {w - c - 1, 0}, {w - 1, c}, {w - 1, h - 1}, {c, h - 1}, {0, h - c - 1}, {0, 0} };
    Polyline(mem, pts, 7);
    SelectObject(mem, op);
    DeleteObject(border);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
}

LRESULT CALLBACK ToastProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintToast(s_toast.env, hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {
            ULONGLONG elapsed = GetTickCount64() - s_toast.shownAt;
            if (elapsed >= 2000) {
                KillTimer(hwnd, 1);
                s_toast.alpha = 0;
                ShowWindow(hwnd, SW_HIDE);
            } else if (elapsed >= 1700 && !(s_toast.env.reducedMotion && s_toast.env.reducedMotion())) {
                BYTE next = (BYTE)std::max(0, std::min(242, (int)(242 * (2000 - elapsed) / 300)));
                if (next != s_toast.alpha) {
                    s_toast.alpha = next;
                    SetLayeredWindowAttributes(hwnd, 0, s_toast.alpha, LWA_ALPHA);
                }
            }
        }
        return 0;
    case WM_NCHITTEST: return HTTRANSPARENT;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int DlgButtonAt(const DlgState& st, POINT p) {
    for (size_t i = 0; i < st.buttons.size(); i++) if (PtInRect(&st.buttons[i].r, p)) return (int)i;
    return -1;
}

LRESULT CALLBACK DialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = (DlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        if (st) PaintDialog(*st->env, hwnd, *st, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        if (!st) break;
        HDC dc = (HDC)wp;
        SetTextColor(dc, st->env->theme.secondary()); SetBkColor(dc, st->env->theme.bg());
        return (LRESULT)st->editBrush;
    }
    case WM_MOUSEMOVE: {
        if (!st) break;
        if (!st->tracking) {
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            st->tracking = TrackMouseEvent(&tme) != FALSE;
        }
        int hot = DlgButtonAt(*st, { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        if (hot != st->hot) { st->hot = hot; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st) { st->tracking = false; st->hot = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
        if (st) {
            int i = DlgButtonAt(*st, { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
            if (i >= 0) { st->result = st->buttons[i].id; st->done = true; }
        }
        return 0;
    case WM_MOUSEACTIVATE: return MA_ACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int RunMenu(const Env& env, std::vector<MenuItem> items, POINT rightTop, const wchar_t* title, bool anchorLeft) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = MenuProc;
        wc.hInstance = env.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"NeonNetMenu";
        registered = RegisterClassExW(&wc) != 0;
    }
    // While this loop runs, the browser's own tasks are only pumped on timers: tell the toolbar
    // so it holds back anything that needs the window to answer at once (the hover tab strip).
    struct ModalGuard {
        const Env& e;
        explicit ModalGuard(const Env& env_) : e(env_) { if (e.modal) e.modal(true); }
        ~ModalGuard() { if (e.modal) e.modal(false); }
    } modalGuard(env);
    MenuState st;
    st.env = &env;
    st.items = std::move(items);
    st.title = title;
    st.font = CreateFontW(-Sc(env, 13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, env.face);

    // measure
    HDC dc = GetDC(env.owner);
    HGDIOBJ of = SelectObject(dc, st.font);
    int textW = 0, keysW = 0;
    for (auto& it : st.items) {
        SIZE s;
        if (GetTextExtentPoint32W(dc, it.text.c_str(), (int)it.text.size(), &s)) textW = std::max(textW, (int)s.cx);
        if (!it.keys.empty() && GetTextExtentPoint32W(dc, it.keys.c_str(), (int)it.keys.size(), &s)) keysW = std::max(keysW, (int)s.cx);
    }
    SelectObject(dc, of);
    ReleaseDC(env.owner, dc);
    int w = MenuTextLeft(env, st) + textW + Sc(env, 28) + keysW + Sc(env, 12);
    st.rowH = Sc(env, 24);
    int y = Sc(env, 26);
    for (auto& it : st.items) {
        int rh = it.cmd ? st.rowH : Sc(env, 7);
        st.rows.push_back({ 0, y, w, y + rh });
        y += rh;
    }
    const int headerH = Sc(env, 26), bottomPad = Sc(env, 6);
    int h = y + bottomPad;

    // keep it on the monitor; on a short screen the rows scroll instead of the last ones being cut off
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromPoint(rightTop, MONITOR_DEFAULTTONEAREST), &mi);
    const int workH = (int)(mi.rcWork.bottom - mi.rcWork.top);
    const int winH = std::min(h, std::max(headerH + bottomPad, workH - Sc(env, 8)));
    st.headerH = headerH;
    st.itemBottom = std::max(headerH, winH - bottomPad);
    st.maxScroll = std::max(0, h - winH);
    int x = anchorLeft ? std::max((int)mi.rcWork.left, (int)std::min(rightTop.x, mi.rcWork.right - w))
                       : std::max((int)mi.rcWork.left, (int)std::min(rightTop.x, mi.rcWork.right) - w);
    int top = std::max((int)mi.rcWork.top, (int)std::min(rightTop.y, mi.rcWork.bottom - winH));

    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"NeonNetMenu", L"", WS_POPUP,
                                x, top, w, winH, env.owner, nullptr, env.inst, &st);
    if (!hwnd) { DeleteObject(st.font); return 0; }
    int c = Sc(env, MENU_CUT_DIP);
    POINT rp[6] = { {0, 0}, {w - c, 0}, {w, c}, {w, winH}, {c, winH}, {0, winH - c} };
    SetWindowRgn(hwnd, CreatePolygonRgn(rp, 6, WINDING), FALSE);
    // The menu fades in while it slides down a few pixels. While it does, it is a layered window (a layered
    // window has no drop shadow, so that goes back at the end). Not with the Reduced motion setting.
    const bool anim = !(env.reducedMotion && env.reducedMotion());
    const int slide = Sc(env, 8);
    const UINT_PTR ANIM_TIMER = 77;
    const DWORD ANIM_MS = 140;
    ULONGLONG animStart = 0;
    if (anim) {
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd, 0, 0, LWA_ALPHA);
        SetWindowPos(hwnd, nullptr, x, top - slide, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    st.hwnd = hwnd;
    st.acc = MakeMenuAccLink(hwnd, &st);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    // tell screen readers a menu opened (the same events a native menu sends)
    NotifyWinEvent(EVENT_SYSTEM_MENUSTART, hwnd, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_SYSTEM_MENUPOPUPSTART, hwnd, OBJID_CLIENT, CHILDID_SELF);
    if (anim) { animStart = GetTickCount64(); SetTimer(hwnd, ANIM_TIMER, 15, nullptr); }

    MSG m;
    while (!st.done && !Closing(env)) {
        BOOL r = GetMessageW(&m, nullptr, 0, 0);
        if (r <= 0) { if (r == 0) PostQuitMessage((int)m.wParam); break; }
        if (anim && animStart && m.message == WM_TIMER && m.wParam == ANIM_TIMER && m.hwnd == hwnd) {
            const double t = std::min(1.0, (double)(GetTickCount64() - animStart) / ANIM_MS);
            const double u = 1.0 - t;
            const double e = 1.0 - u * u * u;
            if (t >= 1.0) {
                KillTimer(hwnd, ANIM_TIMER);
                animStart = 0;
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & ~(LONG_PTR)WS_EX_LAYERED);
                SetWindowPos(hwnd, nullptr, x, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME);
            } else {
                SetLayeredWindowAttributes(hwnd, 0, (BYTE)(255 * e), LWA_ALPHA);
                SetWindowPos(hwnd, nullptr, x, top - (int)std::lround(slide * (1.0 - e)), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            continue;
        }
        // keys typed while the menu is open belong to the menu
        if (m.message >= WM_KEYFIRST && m.message <= WM_KEYLAST && m.hwnd != hwnd) m.hwnd = hwnd;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    NotifyWinEvent(EVENT_SYSTEM_MENUPOPUPEND, hwnd, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_SYSTEM_MENUEND, hwnd, OBJID_CLIENT, CHILDID_SELF);
    st.acc->Detach();   // objects a screen reader still holds must not read this stack frame
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    DestroyWindow(hwnd);
    DeleteObject(st.font);
    s_menuClosedAt = GetTickCount64();
    if (!Closing(env)) SetForegroundWindow(env.owner);
    return st.result;
}

ULONGLONG MenuClosedAt() { return s_menuClosedAt; }

int RunDialog(const Env& env, DlgState& st) {
    st.env = &env;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = DialogProc;
        wc.hInstance = env.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"NeonNetDialog";
        registered = RegisterClassExW(&wc) != 0;
    }
    st.font = CreateFontW(-Sc(env, 13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, env.face);
    st.editBrush = CreateSolidBrush(env.theme.bg());

    // layout
    int W = Sc(env, 480), pad = Sc(env, 18);
    HDC dc = GetDC(env.owner);
    HGDIOBJ of = SelectObject(dc, st.font);
    RECT mr{ 0, 0, W - 2 * pad, 0 };
    if (!st.message.empty()) DrawTextW(dc, st.message.c_str(), -1, &mr, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    int mh = std::min((int)mr.bottom, Sc(env, 260));
    int y = Sc(env, 40);
    st.msgR = { pad, y, W - pad, y + mh };
    y += mh + (mh ? Sc(env, 14) : 0);
    for (auto& f : st.fields) {
        if (!f.label.empty()) { f.labelR = { pad, y, W - pad, y + Sc(env, 18) }; y += Sc(env, 20); }
        f.boxR = { pad, y, W - pad, y + Sc(env, 30) };
        y += Sc(env, 40);
    }
    y += Sc(env, 4);
    int bh = Sc(env, 32), gap = Sc(env, 10), total = 0;
    for (auto& b : st.buttons) {
        SIZE sz{}; GetTextExtentPoint32W(dc, b.text.c_str(), (int)b.text.size(), &sz);
        b.r = { 0, y, std::max(Sc(env, 96), (int)sz.cx + Sc(env, 40)), y + bh };
        total += b.r.right + gap;
    }
    SelectObject(dc, of);
    ReleaseDC(env.owner, dc);
    int x = W - pad - (total - gap);
    for (auto& b : st.buttons) { int bw = b.r.right; b.r.left = x; b.r.right = x + bw; x += bw + gap; }
    int H = y + bh + Sc(env, 20);

    // centred over the window
    RECT wr{}; GetWindowRect(env.owner, &wr);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(env.owner, MONITOR_DEFAULTTONEAREST), &mi);
    int px = std::max((int)mi.rcWork.left, std::min((int)((wr.left + wr.right - W) / 2), (int)mi.rcWork.right - W));
    int py = std::max((int)mi.rcWork.top, std::min((int)((wr.top + wr.bottom - H) / 3), (int)mi.rcWork.bottom - H));

    static bool dimReg = false;
    if (!dimReg) {
        WNDCLASSEXW dwc{ sizeof(dwc) };
        dwc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
            if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
            if (m == WM_ERASEBKGND) {
                RECT r{}; GetClientRect(h, &r);
                HBRUSH b = CreateSolidBrush(RGB(4, 6, 14));
                FillRect((HDC)w, &r, b);
                DeleteObject(b);
                return 1;
            }
            return DefWindowProcW(h, m, w, l);
        };
        dwc.hInstance = env.inst;
        dwc.lpszClassName = L"NeonNetDimmer";
        dimReg = RegisterClassExW(&dwc) != 0;
    }
    HWND dimHwnd = nullptr;
    if (IsWindowVisible(env.owner) && !IsIconic(env.owner)) {
        RECT cr = env.contentRect();
        MapWindowPoints(env.owner, nullptr, (POINT*)&cr, 2);
        if (cr.right > cr.left && cr.bottom > cr.top) {
            dimHwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"NeonNetDimmer", L"",
                                      WS_POPUP, cr.left, cr.top, cr.right - cr.left, cr.bottom - cr.top,
                                      env.owner, nullptr, env.inst, nullptr);
            if (dimHwnd) {
                SetLayeredWindowAttributes(dimHwnd, 0, 180, LWA_ALPHA);
                ShowWindow(dimHwnd, SW_SHOWNOACTIVATE);
            }
        }
    }

    EnableWindow(env.owner, FALSE);   // modal: the window behind does nothing until the dialog is answered
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"NeonNetDialog", L"", WS_POPUP, px, py, W, H, dimHwnd ? dimHwnd : env.owner, nullptr, env.inst, &st);
    if (!hwnd) { if (dimHwnd) DestroyWindow(dimHwnd); EnableWindow(env.owner, TRUE); DeleteObject(st.font); DeleteObject(st.editBrush); return st.cancelId; }
    int cut = Sc(env, MENU_CUT_DIP);
    POINT rp[6] = { {0, 0}, {W - cut, 0}, {W, cut}, {W, H}, {cut, H}, {0, H - cut} };
    SetWindowRgn(hwnd, CreatePolygonRgn(rp, 6, WINDING), FALSE);
    for (auto& f : st.fields) {
        f.edit = CreateWindowExW(0, L"EDIT", f.value.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                 f.boxR.left + Sc(env, 8), f.boxR.top + Sc(env, 6), f.boxR.right - f.boxR.left - Sc(env, 16), Sc(env, 19), hwnd, nullptr, env.inst, nullptr);
        SendMessageW(f.edit, WM_SETFONT, (WPARAM)st.font, TRUE);
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    if (!st.fields.empty()) { SetFocus(st.fields[0].edit); SendMessageW(st.fields[0].edit, EM_SETSEL, 0, -1); }
    else SetFocus(hwnd);

    MSG m;
    while (!st.done && !Closing(env)) {
        BOOL r = GetMessageW(&m, nullptr, 0, 0);
        if (r <= 0) { if (r == 0) PostQuitMessage((int)m.wParam); break; }
        if (m.message == WM_KEYDOWN) {
            if (m.wParam == VK_RETURN) { st.result = st.defId; st.done = true; continue; }
            if (m.wParam == VK_ESCAPE) { st.result = st.cancelId; st.done = true; continue; }
            if (m.wParam == VK_TAB && st.fields.size() > 1) {
                size_t cur = 0;
                for (size_t i = 0; i < st.fields.size(); i++) if (GetFocus() == st.fields[i].edit) cur = i;
                size_t nx = (cur + (GetKeyState(VK_SHIFT) < 0 ? st.fields.size() - 1 : 1)) % st.fields.size();
                SetFocus(st.fields[nx].edit); SendMessageW(st.fields[nx].edit, EM_SETSEL, 0, -1);
                continue;
            }
        }
        // keys typed while the dialog is open belong to the dialog
        if (m.message >= WM_KEYFIRST && m.message <= WM_KEYLAST && GetAncestor(m.hwnd, GA_ROOT) != hwnd)
            m.hwnd = st.fields.empty() ? hwnd : st.fields[0].edit;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (!st.done) st.result = st.cancelId;
    for (auto& f : st.fields) {
        int n = GetWindowTextLengthW(f.edit);
        f.value.assign((size_t)n + 1, L'\0');
        GetWindowTextW(f.edit, &f.value[0], n + 1);
        f.value.resize((size_t)n);
    }
    if (dimHwnd) DestroyWindow(dimHwnd);
    EnableWindow(env.owner, TRUE);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    DestroyWindow(hwnd);
    DeleteObject(st.font); DeleteObject(st.editBrush);
    if (!Closing(env)) SetForegroundWindow(env.owner);
    return st.result;
}

bool ToastShown() { return s_toast.hwnd && IsWindowVisible(s_toast.hwnd); }

void PositionToast(const Env& env) {
    s_toast.env = env;
    if (!s_toast.hwnd || !env.owner) return;
    if (Closing(env) || IsIconic(env.owner) || !IsWindowVisible(env.owner) || s_toast.text.empty()) {
        ShowWindow(s_toast.hwnd, SW_HIDE);
        return;
    }
    RECT cr = env.contentRect();
    int cw = cr.right - cr.left, ch = cr.bottom - cr.top;
    if (cw < Sc(env, 120) || ch < Sc(env, 60)) {
        ShowWindow(s_toast.hwnd, SW_HIDE);
        return;
    }

    HDC dc = GetDC(env.owner);
    HFONT font = ToastFont(env);
    HGDIOBJ of = SelectObject(dc, font);
    RECT mr{ 0, 0, 0, 0 };
    DrawTextW(dc, s_toast.text.c_str(), -1, &mr, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
    DeleteObject(font);
    ReleaseDC(env.owner, dc);

    int maxW = std::max(Sc(env, 160), cw - Sc(env, 32));
    int w = std::min(maxW, std::max(Sc(env, 140), (int)(mr.right - mr.left) + Sc(env, 44)));
    int h = Sc(env, 34);
    int c = Sc(env, MENU_CUT_DIP);

    POINT tr{ cr.right, cr.top };
    ClientToScreen(env.owner, &tr);
    int x = tr.x - w - Sc(env, 16);
    int y = tr.y + Sc(env, 14);

    POINT rp[6] = { {0, 0}, {w - c, 0}, {w, c}, {w, h}, {c, h}, {0, h - c} };
    SetWindowRgn(s_toast.hwnd, CreatePolygonRgn(rp, 6, WINDING), FALSE);
    SetWindowPos(s_toast.hwnd, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void ShowToast(const Env& env, const std::wstring& text) {
    if (!env.owner || Closing(env) || text.empty()) return;
    s_toast.env = env;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = ToastProc;
        wc.hInstance = env.inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"NeonNetToast";
        registered = RegisterClassExW(&wc) != 0;
    }
    if (!s_toast.hwnd) {
        s_toast.hwnd = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
            L"NeonNetToast", L"", WS_POPUP, 0, 0, 10, 10, env.owner, nullptr, env.inst, nullptr);
        if (!s_toast.hwnd) return;
    }
    s_toast.text = text;
    s_toast.alpha = 242;
    s_toast.shownAt = GetTickCount64();
    SetLayeredWindowAttributes(s_toast.hwnd, 0, s_toast.alpha, LWA_ALPHA);
    PositionToast(env);
    InvalidateRect(s_toast.hwnd, nullptr, FALSE);
    SetTimer(s_toast.hwnd, 1, 40, nullptr);
}

void RepaintToast() {
    if (ToastShown()) InvalidateRect(s_toast.hwnd, nullptr, FALSE);
}

} // namespace winui
