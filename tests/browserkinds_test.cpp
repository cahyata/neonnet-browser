// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the browser kinds (browserkinds.h): which kind a CEF browser id belongs to, the id 0 rule,
// the dock slots, and the order in which a duplicate id is answered.
// Run with: build.ps1 -Test
#include "browserkinds.h"
#include "test.h"

using browserkinds::Kind;
using browserkinds::Registry;

namespace {

// Nothing bound: every id is a web tab, and id 0 is never anything but a tab.
static void UnboundIsTab() {
    Registry r;
    CHECK(r.Of(0) == Kind::Tab);
    CHECK(r.Of(42) == Kind::Tab);
    CHECK(!r.Is(Kind::Toolbar, 0));
    CHECK(!r.Is(Kind::Dock, 0));
    CHECK(!r.IsUi(0));
    CHECK(!r.IsUi(42));
    CHECK(r.IdOf(Kind::Toolbar) == 0);
    CHECK(r.IdOf(Kind::Dock, 2) == 0);
}

// Each kind answers for its own id, and IdOf gives the id back.
static void BindAndAnswer() {
    Registry r;
    r.Bind(Kind::Toolbar, 10);
    r.Bind(Kind::Panel, 11);
    r.Bind(Kind::ExtPopup, 12);
    r.Bind(Kind::ExtCtl, 13);
    CHECK(r.Of(10) == Kind::Toolbar);
    CHECK(r.Of(11) == Kind::Panel);
    CHECK(r.Of(12) == Kind::ExtPopup);
    CHECK(r.Of(13) == Kind::ExtCtl);
    CHECK(r.Of(14) == Kind::Tab);
    CHECK(r.IdOf(Kind::Toolbar) == 10);
    CHECK(r.IdOf(Kind::Panel) == 11);
    CHECK(r.IdOf(Kind::ExtPopup) == 12);
    CHECK(r.IdOf(Kind::ExtCtl) == 13);
    CHECK(r.Is(Kind::ExtCtl, 13));
    CHECK(!r.Is(Kind::ExtCtl, 12));
    CHECK(!r.Is(Kind::Tab, 13));
    CHECK(r.Is(Kind::Tab, 14));            // 14 is bound to nothing, so it is a tab
}

// Toolbar and Panel are NeonNet's UI; the extension pages and the tabs are not.
static void UiIsToolbarAndPanelOnly() {
    Registry r;
    r.Bind(Kind::Toolbar, 1);
    r.Bind(Kind::Panel, 2);
    r.Bind(Kind::ExtPopup, 3);
    r.Bind(Kind::ExtCtl, 4);
    r.Bind(Kind::Dock, 5, 0);
    CHECK(r.IsUi(1));
    CHECK(r.IsUi(2));
    CHECK(!r.IsUi(3));
    CHECK(!r.IsUi(4));
    CHECK(!r.IsUi(5));
    CHECK(!r.IsUi(6));
}

// The three docks each keep their own id, answer with their slot, and an unbind clears only its slot.
static void DocksHaveSlots() {
    Registry r;
    r.Bind(Kind::Dock, 20, 0);
    r.Bind(Kind::Dock, 21, 1);
    r.Bind(Kind::Dock, 22, 2);
    for (int slot = 0; slot < browserkinds::DOCKS; slot++) {
        int got = -1;
        CHECK(r.Of(20 + slot, &got) == Kind::Dock);
        CHECK(got == slot);
        CHECK(r.IdOf(Kind::Dock, slot) == 20 + slot);
    }
    CHECK(!r.IsUi(20));
    r.Unbind(Kind::Dock, 1);
    CHECK(r.IdOf(Kind::Dock, 1) == 0);
    CHECK(r.Of(21) == Kind::Tab);
    CHECK(r.Of(20) == Kind::Dock && r.Of(22) == Kind::Dock);
}

// A slot out of range is ignored: no id is stored, nothing reads back, and no other slot changes.
static void BadSlotsAreIgnored() {
    Registry r;
    r.Bind(Kind::Dock, 30, browserkinds::DOCKS);
    r.Bind(Kind::Dock, 31, -1);
    CHECK(r.Of(30) == Kind::Tab);
    CHECK(r.Of(31) == Kind::Tab);
    CHECK(r.IdOf(Kind::Dock, browserkinds::DOCKS) == 0);
    CHECK(r.IdOf(Kind::Dock, -1) == 0);
    r.Bind(Kind::Dock, 32, 0);
    r.Unbind(Kind::Dock, browserkinds::DOCKS);
    CHECK(r.Of(32) == Kind::Dock);
}

// Tab is not a binding: binding it does nothing, and it has no id to read.
static void TabIsNeverBound() {
    Registry r;
    r.Bind(Kind::Tab, 40);
    CHECK(r.Of(40) == Kind::Tab);
    CHECK(r.IdOf(Kind::Tab) == 0);
    r.Unbind(Kind::Tab);
    CHECK(r.IdOf(Kind::Tab) == 0);
}

// Unbind puts the kind back to none: its id then answers as a tab, and IdOf gives 0.
static void UnbindClears() {
    Registry r;
    r.Bind(Kind::Toolbar, 50);
    r.Unbind(Kind::Toolbar);
    CHECK(r.IdOf(Kind::Toolbar) == 0);
    CHECK(r.Of(50) == Kind::Tab);
    CHECK(!r.IsUi(50));
}

// One id bound to two kinds is a caller bug; the answer is the first match in the order Toolbar,
// Panel, ExtPopup, ExtCtl, Dock.
static void DuplicateIdFirstWins() {
    Registry r;
    r.Bind(Kind::Dock, 60, 0);
    r.Bind(Kind::Panel, 60);
    CHECK(r.Of(60) == Kind::Panel);
    r.Bind(Kind::Toolbar, 60);
    CHECK(r.Of(60) == Kind::Toolbar);
    r.Unbind(Kind::Toolbar);
    CHECK(r.Of(60) == Kind::Panel);
    r.Bind(Kind::ExtCtl, 60);
    r.Unbind(Kind::Panel);
    CHECK(r.Of(60) == Kind::ExtCtl);
}

}  // namespace

void BrowserKindsTests() {
    UnboundIsTab();
    BindAndAnswer();
    UiIsToolbarAndPanelOnly();
    DocksHaveSlots();
    BadSlotsAreIgnored();
    TabIsNeverBound();
    UnbindClears();
    DuplicateIdFirstWins();
}
