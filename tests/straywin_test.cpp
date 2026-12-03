// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the straywin module (src/straywin.h). Run with: build.ps1 -Test

#include "straywin.h"
#include "test.h"

namespace {

straywin::Facts Stray() {
    straywin::Facts f;
    f.className = L"Chrome_WidgetWin_1";
    f.title = L"New Tab - Chromium";
    f.topLevel = true;
    f.visible = true;
    f.captioned = true;
    return f;
}

void TheWindowChromiumOpensAfterAnInstallIsAStray() {
    CHECK(straywin::IsStray(Stray()));
    straywin::Facts f = Stray();
    f.title = L"uBlock Origin Lite - Chrome Web Store - Chromium";
    CHECK(straywin::IsStray(f));
}

void NeonNetsOwnWindowsAreNot() {
    straywin::Facts f = Stray();
    f.className = L"NeonNetWindow"; f.title = L"New Tab - NeonNet";
    CHECK(!straywin::IsStray(f));
    f = Stray(); f.title = L"DevTools - example.com/";                 // a DevTools window
    CHECK(!straywin::IsStray(f));
    f = Stray(); f.title = L"NeonNet DevTools";
    CHECK(!straywin::IsStray(f));
}

void BubblesDialogsAndHiddenWindowsAreNot() {
    straywin::Facts f = Stray();
    f.hasOwner = true; f.title = L"uBlock Origin Lite has been added to Chromium";   // the bubble: it goes with its owner
    CHECK(!straywin::IsStray(f));
    f = Stray(); f.captioned = false;
    CHECK(!straywin::IsStray(f));
    f = Stray(); f.topLevel = false;
    CHECK(!straywin::IsStray(f));
    f = Stray(); f.visible = false;
    CHECK(!straywin::IsStray(f));
}

void TheTitleHasToEndTheWayChromiumsDoes() {
    straywin::Facts f = Stray();
    for (const wchar_t* t : { L"", L" - Chromium", L"Chromium", L"New Tab - Chromium ", L"New Tab - chromium", L"Chromium - New Tab", L"- Chromium" }) {
        f.title = t;
        CHECK(!straywin::IsStray(f));
    }
    f = Stray(); f.className = L"Chrome_WidgetWin_0";
    CHECK(!straywin::IsStray(f));
    f.className = L"chrome_widgetwin_1";
    CHECK(!straywin::IsStray(f));
}

}  // namespace

void StrayWinTests() {
    TheWindowChromiumOpensAfterAnInstallIsAStray();
    NeonNetsOwnWindowsAreNot();
    BubblesDialogsAndHiddenWindowsAreNot();
    TheTitleHasToEndTheWayChromiumsDoes();
}
