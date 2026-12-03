// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Which top-level window of this process is a stray Chromium browser window.
//
// NeonNet's pages live in child windows of its own window, so it never shows a top-level Chromium
// window. With extensions on Chromium still makes one on its own: after an install it opens a
// browser window ("New Tab - Chromium", with the extension button and the "... has been added to
// Chromium" bubble) because the profile has no window of that kind. It is no CefBrowser, so
// `OnAfterCreated` never sees it, and it has to be recognised as a window. main.cpp listens for
// windows of this process being shown or renamed and closes the ones this says are strays.
//
// Nothing here touches a window, so `tests/straywin_test.cpp` checks the rule on its own.
#pragma once
#include <string>

namespace straywin {

// One window, as main.cpp read it.
struct Facts {
    std::wstring className;
    std::wstring title;
    bool topLevel = false;    // its parent is the desktop
    bool hasOwner = false;    // an owned window is a bubble or a dialog of another one
    bool visible = false;
    bool captioned = false;   // a frame with a title bar: a browser window, not a bubble or a menu
};

// True for a visible, unowned, framed Chromium browser window (the class Chromium gives all its
// windows) whose title ends with " - Chromium". NeonNet's own window, a DevTools window, a bubble
// and a dialog (owned) are not.
bool IsStray(const Facts& f);

}  // namespace straywin
