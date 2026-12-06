// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the tabs module through its interface: a strip without browsers or windows.
// Run with: build.ps1 -Test
#include "tabs.h"
#include "test.h"

using tabs::Change;
using tabs::Next;
using tabs::Strip;

namespace {

using Ids = std::vector<int>;

Ids IdsOf(const std::vector<tabs::Entry*>& entries) {
    Ids ids;
    for (const tabs::Entry* e : entries) ids.push_back(e->id());
    return ids;
}
Ids Order(const Strip& s) { return IdsOf(s.All()); }
Ids In(const Strip& s, int workspace) { return IdsOf(s.In(workspace)); }

// A tab opened as the user opens one: active, right after the active one.
int Open(Strip& s, bool activate = true, int at = -1) { return s.Open(std::make_unique<tabs::Entry>(), activate, at); }
int Restore(Strip& s, int workspace, bool pinned) { return s.Restore(std::make_unique<tabs::Entry>(), workspace, pinned); }

// `n` tabs with the ids 1 to n, left to right; the last one is active.
void Fill(Strip& s, int n) { for (int i = 0; i < n; i++) s.Select(Open(s)); }

tabs::Workspace Named(const wchar_t* name) {
    tabs::Workspace w;
    w.name = name;
    return w;
}

// A second workspace (id 2) with `n` tabs of its own; MAIN is active again afterwards.
void SecondWorkspace(Strip& s, int n) {
    s.AddWorkspace(Named(L"TWO"), 0);
    for (int i = 0; i < n; i++) s.Select(Open(s));
    s.SwitchWorkspace(1);
}

bool Shows(const Change& c, int previous) { return c.done && c.next == Next::Show && c.previous == previous; }

void EmptyStrip() {
    Strip s;
    CHECK(Order(s).empty() && s.Active() == 0 && !s.SplitView() && !s.Find(1) && s.IndexOf(1) == -1);
    CHECK(s.Workspaces().size() == 1 && s.ActiveWorkspace() == 1 && s.NextWorkspaceId() == 2);
    CHECK(s.Workspaces()[0].id == 1 && s.Workspaces()[0].name == L"MAIN" && s.Workspaces()[0].color == L"#00e5ff");
    CHECK(s.Neighbour(1) == 0 && s.Numbered(1) == 0 && s.Numbered(9) == 0 && s.Others(1).empty());
    CHECK(!s.Select(1).done && !s.Close(1).tab && !s.Close(1).change.done && !s.Withdraw(1).done);
    CHECK(!s.SetPinned(1, true) && !s.Move(1, 0) && !s.FocusPane(1) && !s.Split(1, 2) && !s.SwapPanes() && !s.EndSplit());
}

void WhereANewTabGoes() {
    Strip s;
    CHECK(Open(s) == 1 && s.Active() == 1);
    CHECK(Open(s) == 2 && Open(s) == 3);
    CHECK((Order(s) == Ids{ 1, 2, 3 }));
    s.Select(1);
    const int next = Open(s);   // right after the active tab
    CHECK((Order(s) == Ids{ 1, next, 2, 3 }) && s.Active() == next);
    const int back = Open(s, false);   // in the background: the active tab stays
    CHECK((Order(s) == Ids{ 1, next, back, 2, 3 }) && s.Active() == next);
    const int first = Open(s, true, 0);
    const int end = Open(s, true, 99);   // a place past the end is the end
    CHECK((Order(s) == Ids{ first, 1, next, back, 2, 3, end }));
    CHECK(s.IndexOf(first) == 0 && s.IndexOf(end) == 6);
    CHECK(s.Find(end) && s.Find(end)->id() == end && s.Find(end)->workspace() == 1 && !s.Find(end)->pinned());
    s.Close(end);
    CHECK(Open(s) > end);   // ids are not used again
}

void PinnedTabsComeFirst() {
    Strip s;
    Fill(s, 4);
    CHECK(s.SetPinned(3, true));
    CHECK((Order(s) == Ids{ 3, 1, 2, 4 }) && s.Find(3)->pinned());
    CHECK(s.SetPinned(4, true));   // to the end of the pinned tabs
    CHECK((Order(s) == Ids{ 3, 4, 1, 2 }));
    CHECK(!s.SetPinned(4, true) && !s.SetPinned(1, false) && !s.SetPinned(99, true));
    CHECK(s.SetPinned(3, false));   // to the first place after them
    CHECK((Order(s) == Ids{ 4, 3, 1, 2 }) && !s.Find(3)->pinned());

    // a new tab opened next to a pinned one, or asked into the pinned tabs, goes after them
    s.SetPinned(3, true);
    s.Select(4);
    const int a = Open(s);
    CHECK((Order(s) == Ids{ 4, 3, a, 1, 2 }));
    const int b = Open(s, true, 0);
    CHECK((Order(s) == Ids{ 4, 3, b, a, 1, 2 }));
}

void MovingStaysInItsGroup() {
    Strip s;
    Fill(s, 5);
    s.SetPinned(1, true);
    s.SetPinned(2, true);
    CHECK(s.Move(3, 4));
    CHECK((Order(s) == Ids{ 1, 2, 4, 5, 3 }));
    CHECK(s.Move(3, 0));   // not among the pinned tabs
    CHECK((Order(s) == Ids{ 1, 2, 3, 4, 5 }));
    CHECK(s.Move(1, 99));   // a pinned tab stops at the last pinned place
    CHECK((Order(s) == Ids{ 2, 1, 3, 4, 5 }));
    CHECK(s.Move(1, -5));
    CHECK((Order(s) == Ids{ 1, 2, 3, 4, 5 }));
    CHECK(s.Move(4, 3) && (Order(s) == Ids{ 1, 2, 3, 4, 5 }));   // nothing moved, still a strip to draw
    CHECK(!s.Move(99, 0));
    CHECK(s.Active() == 5);
}

// `to` counts the tabs of the moved tab's workspace only.
void MovingAmongWorkspaces() {
    Strip s;
    Fill(s, 1);
    SecondWorkspace(s, 2);   // 2 and 3, after 1
    s.Select(1);
    const int four = Open(s, true, 99);
    CHECK((Order(s) == Ids{ 1, 2, 3, four }));
    CHECK(s.Move(four, 0));
    CHECK((In(s, 1) == Ids{ four, 1 }) && (In(s, 2) == Ids{ 2, 3 }));
    CHECK(s.Move(2, 1));
    CHECK((In(s, 2) == Ids{ 3, 2 }) && (In(s, 1) == Ids{ four, 1 }));

    // the pinned tabs of another workspace keep their places at the left end
    s.SetPinned(3, true);
    CHECK(s.Move(four, 1));
    CHECK((Order(s) == Ids{ 3, 1, four, 2 }));
}

void NewTabsJoinTheActiveWorkspace() {
    Strip s;
    Fill(s, 1);
    s.AddWorkspace(Named(L"TWO"), 0);
    // as a pop-up does: it must not land in the first workspace
    const int popup = Open(s);
    CHECK(s.Find(popup)->workspace() == 2 && (In(s, 2) == Ids{ popup }) && (In(s, 1) == Ids{ 1 }));
    // also while the active tab is still one of another workspace
    s.SwitchWorkspace(1);
    const Change c = s.AddWorkspace(Named(L"THREE"), 0);
    CHECK(c.done && c.next == Next::Open && c.previous == 1 && s.Active() == 1 && s.ActiveWorkspace() == 3);
    const int t = Open(s);
    CHECK(s.Find(t)->workspace() == 3 && s.Active() == t && s.IndexOf(t) == 1);   // right after the tab that was active
}

void SelectingATab() {
    Strip s;
    Fill(s, 2);
    SecondWorkspace(s, 2);   // 3 and 4
    CHECK(Shows(s.Select(1), 2) && s.Active() == 1);
    CHECK(Shows(s.Select(1), 1));   // the active one again is still shown
    CHECK(Shows(s.Select(3), 1) && s.ActiveWorkspace() == 2);   // its workspace comes with it
    CHECK(!s.Select(99).done && s.Active() == 3);
    s.SwitchWorkspace(1);
    CHECK(s.Active() == 1);
    s.SwitchWorkspace(2);
    CHECK(s.Active() == 3);
}

void ClosingSelectsTheTabInItsPlace() {
    Strip s;
    Fill(s, 4);
    s.Select(2);
    tabs::Closed r = s.Close(2);
    CHECK(r.tab && r.tab->id() == 2 && r.index == 1 && r.tab->workspace() == 1);
    CHECK(Shows(r.change, 2) && !r.change.paneRemoved && s.Active() == 3);
    r = s.Close(1);   // not the active one
    CHECK(r.change.done && r.change.next == Next::Keep && r.index == 0 && s.Active() == 3);
    s.Select(4);
    CHECK(Shows(s.Close(4).change, 4) && s.Active() == 3);   // the last one: the tab before it
    s.SetPinned(3, true);
    r = s.Close(3);
    CHECK(r.tab->pinned() && r.change.next == Next::Open && r.change.previous == 3);
    CHECK(s.Active() == 0 && Order(s).empty());
}

void ClosingStaysInTheWorkspace() {
    Strip s;
    Fill(s, 1);
    SecondWorkspace(s, 2);   // 2 and 3
    s.Select(1);
    const int four = Open(s, true, 99);
    // 1 2 3 4, with 1 and 4 in MAIN
    s.Select(1);
    CHECK(Shows(s.Close(1).change, 1) && s.Active() == four);
    const tabs::Closed r = s.Close(four);
    CHECK(r.change.next == Next::Open && s.Active() == 0 && s.ActiveWorkspace() == 1);
    CHECK((In(s, 2) == Ids{ 2, 3 }));

    // a tab of another workspace closed (from the performance panel): nothing is selected
    Strip o;
    Fill(o, 1);
    SecondWorkspace(o, 2);
    CHECK(o.Close(2).change.next == Next::Keep && o.Active() == 1 && o.ActiveWorkspace() == 1);
}

void TabsThatNeverGotAPage() {
    Strip s;
    Fill(s, 3);
    CHECK(s.Withdraw(2).next == Next::Keep && s.Active() == 3);
    CHECK(Shows(s.Withdraw(3), 3) && s.Active() == 1);
    // the first tab of the strip takes over, whatever its workspace
    Strip o;
    o.AddWorkspace(Named(L"TWO"), 0);
    Fill(o, 1);
    o.SwitchWorkspace(1);
    const int popup = Open(o, true, 99);
    CHECK(Shows(o.Withdraw(popup), popup) && o.Active() == 1 && o.ActiveWorkspace() == 2);
    const Change last = o.Withdraw(1);
    CHECK(last.done && last.next == Next::Keep && o.Active() == 0);
}

void GoingThroughTheTabs() {
    Strip s;
    Fill(s, 1);
    CHECK(s.Neighbour(1) == 0 && s.Neighbour(-1) == 0);
    SecondWorkspace(s, 2);   // 2 and 3
    s.Select(1);
    Open(s, true, 99);   // 4
    Open(s, true, 99);   // 5
    s.Select(1);
    CHECK(s.Neighbour(1) == 4 && s.Neighbour(-1) == 5);
    s.Select(5);
    CHECK(s.Neighbour(1) == 1 && s.Neighbour(-1) == 4);
    CHECK(s.Numbered(1) == 1 && s.Numbered(2) == 4 && s.Numbered(3) == 5 && s.Numbered(4) == 0 && s.Numbered(8) == 0);
    CHECK(s.Numbered(9) == 5 && s.Numbered(0) == 0);
    for (int i = 0; i < 9; i++) Open(s, true, 99);
    CHECK(s.Numbered(8) != s.Numbered(9) && s.Numbered(9) == s.In(1).back()->id());
}

void SplitViewPair() {
    Strip s;
    Fill(s, 3);
    CHECK(!s.Split(1, 1) && !s.Split(1, 99) && !s.Split(0, 1) && !s.SplitView());
    CHECK(s.Shown(3) && !s.Shown(1) && s.InUse(3) && !s.InUse(1));
    s.Select(1);
    CHECK(s.Split(1, 2));
    CHECK(s.SplitView().left == 1 && s.SplitView().right == 2 && s.SplitView().Has(2) && !s.SplitView().Has(3) && !s.SplitView().Has(0));
    CHECK(s.Shown(1) && s.Shown(2) && !s.Shown(3));
    CHECK(s.SwapPanes() && s.SplitView().left == 2 && s.SplitView().right == 1);

    // the focus moves the active tab between the panes only
    CHECK(s.FocusPane(2) && s.Active() == 2 && s.SplitView());
    CHECK(!s.FocusPane(2) && !s.FocusPane(3) && s.Active() == 2);

    // selecting a pane keeps it; another tab makes it wait (Held), and selecting a pane brings it back
    s.Select(1);
    CHECK(s.SplitView().left == 2);
    s.Select(3);
    CHECK(!s.SplitView() && s.Held().left == 2 && s.Held().right == 1 && !s.FocusPane(1));
    CHECK(s.Shown(3) && !s.Shown(1) && !s.Shown(2) && !s.InUse(1));
    s.Select(2);
    CHECK(s.SplitView().left == 2 && s.SplitView().right == 1 && s.Shown(1) && s.Shown(2) && !s.Shown(3));
    s.Select(3);

    s.Split(3, 1);
    CHECK(s.EndSplit() && !s.SplitView() && !s.EndSplit() && s.Active() == 3);

    // opening and activating a tab shows the new tab alone and the split view waits; a background tab changes nothing
    s.Split(3, 1);
    const int bg = Open(s, false);
    CHECK(s.SplitView() && s.Active() == 3 && !s.Shown(bg) && s.Shown(3) && s.Shown(1));
    const int t = Open(s);
    CHECK(!s.SplitView() && s.Held().Has(3) && s.Active() == t && s.Shown(t) && !s.Shown(3) && !s.Shown(1));
}

void ClosingAPane() {
    Strip s;
    Fill(s, 4);
    s.Select(1);
    s.Split(1, 4);
    tabs::Closed r = s.Close(1);   // the other pane takes over, not the neighbour
    CHECK(r.change.paneRemoved && Shows(r.change, 1) && s.Active() == 4 && !s.SplitView());
    s.Split(4, 2);
    r = s.Close(2);   // the pane that is not active
    CHECK(r.change.paneRemoved && r.change.next == Next::Keep && s.Active() == 4 && !s.SplitView());
    s.Split(4, 3);
    const int t = Open(s, false);
    r = s.Close(t);   // no pane: split view goes on
    CHECK(!r.change.paneRemoved && s.SplitView());
    CHECK(s.Withdraw(3).paneRemoved && !s.SplitView());
}

void ReplacingAPane() {
    Strip s;
    Fill(s, 4);
    SecondWorkspace(s, 1);   // tab 5 in workspace 2; back in workspace 1
    CHECK(!s.ReplacePane(true, 1) && !s.ReplacePane(false, 2) && !s.Held());

    s.Select(1);
    s.Split(1, 2);
    // unknown tab: false, state unchanged
    CHECK(!s.ReplacePane(true, 99) && !s.ReplacePane(false, 0));
    CHECK(s.SplitView().left == 1 && s.SplitView().right == 2 && s.Active() == 1);
    // other-workspace tab: false, state unchanged
    CHECK(!s.ReplacePane(true, 5) && !s.ReplacePane(false, 5));
    CHECK(s.SplitView().left == 1 && s.SplitView().right == 2 && s.Active() == 1);
    // same pane: no-op true
    CHECK(s.ReplacePane(true, 1) && s.SplitView().left == 1 && s.SplitView().right == 2 && s.Active() == 1);
    CHECK(s.ReplacePane(false, 2) && s.SplitView().left == 1 && s.SplitView().right == 2 && s.Active() == 1);
    // other pane: swap
    CHECK(s.ReplacePane(true, 2) && s.SplitView().left == 2 && s.SplitView().right == 1 && s.Active() == 1);
    CHECK(s.ReplacePane(false, 2) && s.SplitView().left == 1 && s.SplitView().right == 2 && s.Active() == 1);
    // replace non-active pane (right): active stays, replaced tab stays in strip
    CHECK(s.ReplacePane(false, 3) && s.SplitView().left == 1 && s.SplitView().right == 3 && s.Active() == 1);
    CHECK(s.Find(2) && !s.Shown(2));
    // replace active pane (left): active moves and replaced tab stays in strip
    CHECK(s.ReplacePane(true, 4) && s.SplitView().left == 4 && s.SplitView().right == 3 && s.Active() == 4);
    CHECK(s.Find(1) && !s.Shown(1));

    // waiting split (active tab is not a pane) can be replaced and still waits
    s.Select(1);
    CHECK(!s.SplitView() && s.Held().left == 4 && s.Held().right == 3 && s.Active() == 1);
    CHECK(s.ReplacePane(false, 2) && !s.SplitView() && s.Held().left == 4 && s.Held().right == 2 && s.Active() == 1);
    s.Select(2);
    CHECK(s.SplitView().left == 4 && s.SplitView().right == 2 && s.Active() == 2);

    // replace active right pane: active moves
    CHECK(s.ReplacePane(false, 1) && s.SplitView().left == 4 && s.SplitView().right == 1 && s.Active() == 1);
}

void SwitchingWorkspaces() {
    Strip s;
    Fill(s, 2);
    s.Select(1);
    s.Split(1, 2);
    Change c = s.AddWorkspace(Named(L"TWO"), 0);
    CHECK(c.done && c.next == Next::Open && c.previous == 1 && s.ActiveWorkspace() == 2 && !s.SplitView());
    CHECK(s.NextWorkspaceId() == 3 && s.Workspaces().back().id == 2 && s.FindWorkspace(2)->name == L"TWO");
    const int three = Open(s);
    s.Select(three);
    Open(s);   // 4: active, but not remembered by selecting it
    CHECK(Shows(s.SwitchWorkspace(1), 4) && s.Active() == 1);   // the one MAIN had last
    CHECK(Shows(s.SwitchWorkspace(2), 1) && s.Active() == 4);   // leaving a workspace remembers its active tab
    // switching to the workspace that is active ends split view as well
    s.Split(4, 3);
    CHECK(Shows(s.SwitchWorkspace(2), 4) && !s.SplitView() && s.Active() == 4);
    CHECK(!s.SwitchWorkspace(99).done && s.ActiveWorkspace() == 2);

    // the remembered tab is gone: the first one
    s.SwitchWorkspace(1);
    s.Close(4);
    CHECK(Shows(s.SwitchWorkspace(2), 1) && s.Active() == three);
}

void AddingAWorkspace() {
    Strip s;
    Fill(s, 2);
    // with the active tab: it is the new workspace's only tab, and MAIN falls back to its first
    Change c = s.AddWorkspace(Named(L"TWO"), 2);
    CHECK(Shows(c, 2) && s.Active() == 2 && s.ActiveWorkspace() == 2 && s.Find(2)->workspace() == 2);
    CHECK(Shows(s.SwitchWorkspace(1), 2) && s.Active() == 1);
    // with another tab
    Open(s);   // 3
    s.Select(1);
    c = s.AddWorkspace(Named(L"THREE"), 3);
    CHECK(Shows(c, 1) && s.Active() == 3 && s.ActiveWorkspace() == 3);

    while (s.CanAddWorkspace()) s.AddWorkspace(Named(L"MORE"), 0);
    CHECK(s.Workspaces().size() == tabs::MAX_WORKSPACES);
    const int next = s.NextWorkspaceId();
    CHECK(!s.AddWorkspace(Named(L"TOO MANY"), 1).done && s.NextWorkspaceId() == next && s.Find(1)->workspace() == 1);
}

void MovingTabsToAWorkspace() {
    Strip s;
    Fill(s, 3);
    SecondWorkspace(s, 1);   // 4
    s.Select(3);
    Change c = s.MoveToWorkspace(2, 2);   // a background tab
    CHECK(c.done && c.next == Next::Keep && !c.paneRemoved && s.Active() == 3 && s.Find(2)->workspace() == 2);
    CHECK((Order(s) == Ids{ 1, 2, 3, 4 }));   // its place in the strip stays
    CHECK(Shows(s.SwitchWorkspace(2), 3) && s.Active() == 2);   // the workspace remembers the moved tab
    s.SwitchWorkspace(1);
    s.Select(3);
    c = s.MoveToWorkspace(3, 2);   // the active tab: the first one left takes over
    CHECK(Shows(c, 3) && s.Active() == 1 && s.ActiveWorkspace() == 1);
    c = s.MoveToWorkspace(1, 2);   // the only tab left: a new one is needed
    CHECK(c.done && c.next == Next::Open && c.previous == 1 && s.Active() == 1 && s.ActiveWorkspace() == 1);
    CHECK(In(s, 1).empty());
    const int t = Open(s);
    CHECK(s.Find(t)->workspace() == 1 && s.IndexOf(t) == 1);
    CHECK(!s.MoveToWorkspace(t, 1).done && !s.MoveToWorkspace(t, 99).done && !s.MoveToWorkspace(99, 2).done);
}

void MovingAPane() {
    Strip s;
    Fill(s, 3);
    SecondWorkspace(s, 0);
    s.Select(1);
    s.Split(1, 2);
    Change c = s.MoveToWorkspace(2, 2);   // the pane that is not active
    CHECK(c.paneRemoved && c.next == Next::Keep && !s.SplitView() && s.Active() == 1);
    s.Split(1, 3);
    c = s.MoveToWorkspace(1, 2);   // the active one
    CHECK(c.paneRemoved && Shows(c, 1) && !s.SplitView() && s.Active() == 3);
    const int t = Open(s, false);
    s.Split(3, t);
    CHECK(!s.MoveToWorkspace(t, 1).done && s.SplitView());   // it stays where it is: so does split view
    const int other = Open(s, false);
    c = s.MoveToWorkspace(other, 2);   // no pane
    CHECK(!c.paneRemoved && s.SplitView());
}

void DeletingWorkspaces() {
    Strip s;
    Fill(s, 1);
    CHECK(!s.DeleteWorkspace(1).done);   // the last one stays
    SecondWorkspace(s, 2);   // 2 and 3
    s.AddWorkspace(Named(L"THREE"), 0);
    Open(s);   // 4
    s.SwitchWorkspace(1);
    CHECK(!s.DeleteWorkspace(99).done);
    s.Select(1);
    Change c = s.DeleteWorkspace(3);   // not the active one: its tabs join the first workspace
    CHECK(c.done && c.next == Next::Keep && s.Active() == 1 && s.ActiveWorkspace() == 1);
    CHECK(s.Workspaces().size() == 2 && !s.FindWorkspace(3) && s.Find(4)->workspace() == 1);
    s.Select(4);
    s.SwitchWorkspace(2);
    CHECK(s.Active() == 3);
    c = s.DeleteWorkspace(2);  // the active one: the first of the others takes over, with the tab it had last
    CHECK(Shows(c, 3) && s.ActiveWorkspace() == 1 && s.Active() == 4);
    CHECK((In(s, 1) == Ids{ 1, 4, 2, 3 }));

    // deleting the first: the second takes its tabs
    Strip o;
    Fill(o, 1);
    o.AddWorkspace(Named(L"TWO"), 0);
    o.SwitchWorkspace(1);
    c = o.DeleteWorkspace(1);
    CHECK(Shows(c, 1) && o.ActiveWorkspace() == 2 && o.Find(1)->workspace() == 2);
    CHECK(o.NextWorkspaceId() == 3);

    // both empty: a tab is needed
    Strip e;
    e.AddWorkspace(Named(L"TWO"), 0);
    c = e.DeleteWorkspace(2);
    CHECK(c.done && c.next == Next::Open && e.ActiveWorkspace() == 1);
}

void NewLooks() {
    Strip s;
    CHECK(s.UpdateWorkspace(1, L"HOME", L"", L"#ff2e97"));
    CHECK(s.Workspaces()[0].name == L"HOME" && s.Workspaces()[0].icon == L"◆" && s.Workspaces()[0].color == L"#ff2e97");
    CHECK(s.UpdateWorkspace(1, L"", L"⚡", L""));
    CHECK(s.Workspaces()[0].name == L"HOME" && s.Workspaces()[0].icon == L"⚡" && s.Workspaces()[0].color == L"#ff2e97");
    CHECK(!s.UpdateWorkspace(2, L"X", L"", L""));
}

void SavedWorkspaces() {
    Strip s;
    tabs::Workspace a = Named(L"A"), b = Named(L"B");
    a.id = 3;
    b.id = 7;
    s.SetWorkspaces({ a, b }, 7, 2);
    CHECK(s.Workspaces().size() == 2 && s.ActiveWorkspace() == 7 && s.NextWorkspaceId() == 8);
    s.SetWorkspaces({ a, b }, 5, 20);   // an unknown active one: the first
    CHECK(s.ActiveWorkspace() == 3 && s.NextWorkspaceId() == 20);
    s.SetWorkspaces({}, 5, 6);
    CHECK(s.Workspaces().size() == 1 && s.Workspaces()[0].id == 1 && s.Workspaces()[0].name == L"MAIN");
    CHECK(s.ActiveWorkspace() == 1 && s.NextWorkspaceId() == 6);
    s.SetWorkspaces({}, 1, 0);
    CHECK(s.NextWorkspaceId() == 2);
}

void SavedTabs() {
    Strip s;
    tabs::Workspace a = Named(L"A"), b = Named(L"B");
    b.id = 2;
    s.SetWorkspaces({ a, b }, 2, 3);
    const int one = Restore(s, 1, false);
    const int two = Restore(s, 2, true);
    const int three = Restore(s, 99, false);   // its workspace is gone: the active one
    const int four = Restore(s, 1, true);
    CHECK((Order(s) == Ids{ two, four, one, three }) && s.Active() == 0);
    CHECK(s.Find(three)->workspace() == 2 && s.Find(four)->pinned() && !s.Find(one)->pinned());
    CHECK(Shows(s.Resume(three), 0) && s.Active() == three);
    CHECK(Shows(s.Resume(one), three) && s.Active() == two);   // saved in another workspace: the first here
    CHECK(Shows(s.Resume(0), two) && s.Active() == two);
    CHECK(s.ActiveWorkspace() == 2);

    Strip none;
    CHECK(!none.Resume(0).done);
}

void OtherTabs() {
    Strip s;
    Fill(s, 4);
    SecondWorkspace(s, 1);
    s.SetPinned(2, true);
    CHECK((s.Others(1) == Ids{ 3, 4 }) && (s.Others(2) == Ids{ 1, 3, 4 }) && s.Others(5).empty());
}

}  // namespace

void TabsTests() {
    EmptyStrip();
    WhereANewTabGoes();
    PinnedTabsComeFirst();
    MovingStaysInItsGroup();
    MovingAmongWorkspaces();
    NewTabsJoinTheActiveWorkspace();
    SelectingATab();
    ClosingSelectsTheTabInItsPlace();
    ClosingStaysInTheWorkspace();
    TabsThatNeverGotAPage();
    GoingThroughTheTabs();
    SplitViewPair();
    ClosingAPane();
    ReplacingAPane();
    SwitchingWorkspaces();
    AddingAWorkspace();
    MovingTabsToAWorkspace();
    MovingAPane();
    DeletingWorkspaces();
    NewLooks();
    SavedWorkspaces();
    SavedTabs();
    OtherTabs();
}
