// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The owner-drawn NeonNet windows: the ≡ and right-click menus, the dialog used for page
// alerts and permission prompts, and the status toast. main.cpp passes what they need from
// the app (window, DPI, font face, theme colours) in winui::Env; nothing here reaches into
// main.cpp's g.

#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace winui {

// One row of a NeonNet-themed menu (the ≡ menu and the right-click menu).
struct MenuItem {
    int cmd = 0;              // 0 = separator
    std::wstring text, keys;
    std::wstring icon;        // one Segoe Fluent Icons glyph, drawn left of the text; empty = none
    bool disabled = false, checked = false;
    bool accent = false;      // draw the text in the accent colour (the update row)
};

// What the owner-drawn windows take from the app. Scale, colours and the rest are read
// through function pointers, so a theme change while a window is open still applies.
struct Env {
    HWND owner = nullptr;              // the main window
    HINSTANCE inst = nullptr;          // NeonNet.dll (window classes, EDIT controls)
    const bool* closing = nullptr;     // g.closing, read live while a loop runs
    int (*scale)(int) = nullptr;       // S(dip)
    RECT (*contentRect)() = nullptr;   // ContentRect(): where the toast sits
    bool (*scanlines)() = nullptr;     // pageeffects::ScanlinesOn(PageEffectsNow())
    bool (*reducedMotion)() = nullptr; // the ReducedMotion setting
    void (*modal)(bool open) = nullptr; // a popup menu's own message loop starts (true) or ends (false)
    const wchar_t* face = L"Consolas"; // font face of the painted text
    struct Theme {
        COLORREF (*bg)() = nullptr;
        COLORREF (*menuBg)() = nullptr;
        COLORREF (*text)() = nullptr;
        COLORREF (*muted)() = nullptr;
        COLORREF (*dim)() = nullptr;
        COLORREF (*yellow)() = nullptr;
        COLORREF (*separator)() = nullptr;
        COLORREF (*accent)() = nullptr;
        COLORREF (*secondary)() = nullptr;
    } theme;
};

// Shows the popup menu and runs its own message loop until an item is chosen, Esc is pressed
// or it loses activation. rightTop: screen point of the top-right corner (top-left when
// anchorLeft). Returns the chosen command or 0.
int RunMenu(const Env& env, std::vector<MenuItem> items, POINT rightTop,
            const wchar_t* title = L"MENU", bool anchorLeft = false);

// GetTickCount64() when the last menu closed (main.cpp ignores the click that closed it).
ULONGLONG MenuClosedAt();

struct DlgField { std::wstring label, value; HWND edit = nullptr; RECT labelR{}, boxR{}; };
struct DlgButton { std::wstring text; int id = 0; RECT r{}; };
struct DlgState {
    const Env* env = nullptr;
    std::wstring title, message;
    std::vector<DlgField> fields;
    std::vector<DlgButton> buttons;   // left to right
    int defId = 0, cancelId = 0;      // answers for Enter and Esc
    HFONT font = nullptr;
    HBRUSH editBrush = nullptr;
    RECT msgR{};
    int hot = -1, result = 0;
    bool done = false, tracking = false;
};

// Shows the dialog and runs its own message loop until it is answered. Returns the id of the
// button pressed (or cancelId for Esc, or when NeonNet is closing); the text boxes are read
// back into st.
int RunDialog(const Env& env, DlgState& st);

// Brief neon toast in the top-right corner of the viewport (2 seconds).
void ShowToast(const Env& env, const std::wstring& text);
bool ToastShown();
void PositionToast(const Env& env);
void RepaintToast();

} // namespace winui
