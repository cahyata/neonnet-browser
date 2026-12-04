// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the social dock's state and transitions (dock.h) through its interface: the plan that
// opening, closing and selecting an app calls for, the unread count a title reports, the mute
// toggle and the dragged width. No windows, browsers or CEF are involved.
// Run with: build.ps1 -Test
#include "dock.h"
#include "test.h"
#include <string>

namespace {

using dock::Plan;
using dock::State;

bool Same(const Plan& a, const Plan& b) {
    return a.ensureHeader == b.ensureHeader && a.ensureBrowser == b.ensureBrowser &&
           a.collectGarbage == b.collectGarbage && a.layout == b.layout &&
           a.backgroundLimit == b.backgroundLimit && a.focusApp == b.focusApp &&
           a.focusPage == b.focusPage && a.invalidateHeader == b.invalidateHeader &&
           a.sendState == b.sendState;
}

bool Empty(const Plan& p) { return Same(p, Plan{}); }

// --- opening and closing ------------------------------------------------------------------------

void OpeningCreatesTheHeaderAndTheActiveApp() {
    State st;
    Plan want;
    want.ensureHeader = true;
    want.ensureBrowser = 0;
    want.layout = true;
    want.focusApp = 0;
    want.sendState = true;
    CHECK(Same(dock::SetOpen(st, true), want));
    CHECK(st.open);
    CHECK(Empty(dock::SetOpen(st, true)));   // already open: nothing to do
    CHECK(st.open);
}

void OpeningUsesWhicheverAppIsActive() {
    State st;
    st.active = 2;
    Plan want;
    want.ensureHeader = true;
    want.ensureBrowser = 2;
    want.layout = true;
    want.focusApp = 2;
    want.sendState = true;
    CHECK(Same(dock::SetOpen(st, true), want));
}

void ClosingCollectsGarbageAndGivesThePageTheFocusBack() {
    State st;
    st.open = true;
    Plan want;
    want.collectGarbage = true;
    want.layout = true;
    want.backgroundLimit = true;
    want.focusPage = true;
    want.sendState = true;
    CHECK(Same(dock::SetOpen(st, false), want));
    CHECK(!st.open);
    CHECK(Empty(dock::SetOpen(st, false)));   // already closed: nothing to do
    CHECK(!st.open);
}

// --- selecting an app ---------------------------------------------------------------------------

void SelectingWhileClosedOnlyRepaintsTheHeader() {
    State st;
    Plan want;
    want.invalidateHeader = true;
    want.sendState = true;
    CHECK(Same(dock::Select(st, 2), want));
    CHECK(st.active == 2);   // no ensureBrowser, no layout: the dock is not shown
}

void SelectingWhileOpenCreatesLaysOutAndFocuses() {
    State st;
    st.open = true;
    Plan want;
    want.ensureBrowser = 1;
    want.layout = true;
    want.backgroundLimit = true;
    want.focusApp = 1;
    want.invalidateHeader = true;
    want.sendState = true;
    CHECK(Same(dock::Select(st, 1), want));
    CHECK(st.active == 1);
}

void SelectingOutOfRangeDoesNothing() {
    State st;
    st.open = true;
    st.active = 1;
    CHECK(Empty(dock::Select(st, -1)));
    CHECK(Empty(dock::Select(st, dock::APPS)));
    CHECK(Empty(dock::Select(st, 99)));
    CHECK(st.active == 1);
}

// --- the unread count a title reports -----------------------------------------------------------

void TheTitleTellsTheUnreadCount() {
    CHECK(dock::UnreadFromTitle(L"(3) WhatsApp") == 3);
    CHECK(dock::UnreadFromTitle(L"(0) WhatsApp") == 0);
    CHECK(dock::UnreadFromTitle(L"(12)") == 12);
    CHECK(dock::UnreadFromTitle(L"(99) x") == 99);
    CHECK(dock::UnreadFromTitle(L"(x") == 0);       // no closing bracket
    CHECK(dock::UnreadFromTitle(L"()") == 0);       // nothing between the brackets
    CHECK(dock::UnreadFromTitle(L"") == 0);
    CHECK(dock::UnreadFromTitle(L"WhatsApp") == 0);
    CHECK(dock::UnreadFromTitle(L"(x) y") == 0);    // not a number
    CHECK(dock::UnreadFromTitle(L"(-3) x") == 0);   // never below zero
    CHECK(dock::UnreadFromTitle(L" (3) x") == 0);   // the bracket must open the title
}

void SettingAnUnreadCountReportsAChange() {
    State st;
    CHECK(dock::SetUnread(st, 0, 3));
    CHECK(st.unread[0] == 3);
    CHECK(!dock::SetUnread(st, 0, 3));   // the same value again
    CHECK(dock::SetUnread(st, 0, 0));
    CHECK(st.unread[0] == 0);
    CHECK(!dock::SetUnread(st, 1, 0));   // already zero
    CHECK(dock::SetUnread(st, dock::APPS - 1, 5));
    CHECK(st.unread[dock::APPS - 1] == 5);
    CHECK(!dock::SetUnread(st, -1, 1));
    CHECK(!dock::SetUnread(st, dock::APPS, 1));
}

void TheTotalIsEveryApp() {
    CHECK(dock::TotalUnread(State{}) == 0);
    State st;
    st.unread[0] = 1;
    st.unread[1] = 2;
    st.unread[2] = 3;
    CHECK(dock::TotalUnread(st) == 6);
}

// --- mute and width -----------------------------------------------------------------------------

void TheMuteToggleFlipsTheActiveApp() {
    State st;
    st.active = 1;
    CHECK(dock::ToggleMuteActive(st));
    CHECK(st.muted[1]);
    CHECK(!st.muted[0] && !st.muted[2]);
    CHECK(!dock::ToggleMuteActive(st));
    CHECK(!st.muted[1]);
}

void TheDraggedWidthOnlyCountsWhenItChanges() {
    State st;
    CHECK(st.widthDip == 500);
    CHECK(dock::DragTo(st, 640));
    CHECK(st.widthDip == 640);
    CHECK(!dock::DragTo(st, 640));
    CHECK(st.widthDip == 640);
    CHECK(dock::DragTo(st, 300));
    CHECK(st.widthDip == 300);
}

void TheModuleAgreesOnThreeApps() {
    CHECK(dock::APPS == 3);
    State st;
    CHECK(sizeof(st.muted) / sizeof(st.muted[0]) == 3);
    CHECK(sizeof(st.unread) / sizeof(st.unread[0]) == 3);
}

}  // namespace

void DockTests() {
    OpeningCreatesTheHeaderAndTheActiveApp();
    OpeningUsesWhicheverAppIsActive();
    ClosingCollectsGarbageAndGivesThePageTheFocusBack();
    SelectingWhileClosedOnlyRepaintsTheHeader();
    SelectingWhileOpenCreatesLaysOutAndFocuses();
    SelectingOutOfRangeDoesNothing();
    TheTitleTellsTheUnreadCount();
    SettingAnUnreadCountReportsAChange();
    TheTotalIsEveryApp();
    TheMuteToggleFlipsTheActiveApp();
    TheDraggedWidthOnlyCountsWhenItChanges();
    TheModuleAgreesOnThreeApps();
}
