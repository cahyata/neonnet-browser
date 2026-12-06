// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The tab strip (see GLOSSARY.md): the order of the tabs, the workspace each one belongs to, the
// active tab, split view, and which tab takes over when one goes. A strip only decides: browsers,
// windows and files are up to the caller, which hears what to do from the Change it gets back.
//
// A strip belongs to one thread (NeonNet's is used on the window thread).
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tabs {

constexpr size_t MAX_WORKSPACES = 12;

struct Workspace {
    int id = 1;
    std::wstring name = L"MAIN";
    std::wstring icon = L"◆";
    std::wstring color = L"#00e5ff";
};

// What the strip knows about a tab. The caller derives its own tab from this and hands it to the
// strip, which owns it from then on and alone sets these three.
class Entry {
public:
    virtual ~Entry() = default;
    int id() const { return id_; }                 // never 0, never used twice
    int workspace() const { return workspace_; }
    bool pinned() const { return pinned_; }
private:
    friend class Strip;
    int id_ = 0, workspace_ = 0;
    bool pinned_ = false;
};

// The two tabs split view shows side by side; both 0 while it is off.
struct Panes {
    int left = 0, right = 0;
    explicit operator bool() const { return left != 0; }
    bool Has(int id) const { return id != 0 && (id == left || id == right); }
};

// What the caller has to do after an operation that can change which tab is active.
enum class Next {
    Keep,   // the same tab stays active
    Show,   // the strip selected the active tab: show it (it may be the one that was active before)
    Open,   // the active workspace has no tab: open an active one now
};

struct Change {
    bool done = false;          // false: there was nothing to do
    Next next = Next::Keep;
    int previous = 0;           // the active tab before the operation, which may be gone now
    bool paneRemoved = false;   // a pane of split view was closed or moved away, so split view ended
};

struct Closed {
    std::unique_ptr<Entry> tab;   // the tab taken out of the strip; null when there was none
    int index = 0;                // the place it had
    Change change;
};

// Tabs are named by their id; an unknown id does nothing. A place (`index`, `at`, `to`) counts
// from 0, left to right. Pinned tabs always form the left end of the strip, whatever is asked.
class Strip {
public:
    // ---- the tabs
    std::vector<Entry*> All() const;                // in the order of the strip
    std::vector<Entry*> In(int workspace) const;    // those of one workspace, in the same order
    Entry* Find(int id) const;
    int IndexOf(int id) const;                      // its place among all tabs, or -1
    int Active() const { return active_; }          // 0: none

    // A new tab in the active workspace, at `at` or (-1) right after the active tab. With
    // `activate` it becomes the active tab; a split view waits for the next tab it comes back to. Returns its id.
    int Open(std::unique_ptr<Entry> tab, bool activate, int at = -1);
    // A saved tab brought back, at the end of its group. A workspace that is gone means the active
    // one. Returns its id.
    int Restore(std::unique_ptr<Entry> tab, int workspace, bool pinned);
    // After Restore(): selects `saved` if it is in the active workspace, else the first tab there.
    Change Resume(int saved);

    // ---- the active tab
    // Also switches to its workspace, which remembers it. A split view waits while the tab is not a
    // pane (see Held()), unless the tab is in another workspace: that ends it.
    Change Select(int id);
    // A pane of split view got the focus. True when that made it the active tab. A split view that waits has no focus to give.
    bool FocusPane(int id);
    // The tab `step` places along the active workspace from the active one, going round at the
    // ends. 0 when there is no other tab to go to.
    int Neighbour(int step) const;
    // Tab `number` (from 1) of the active workspace; 9 is the last one. 0 when there is none.
    int Numbered(int number) const;

    // ---- closing and order
    // Takes the tab out. When it was active, the other pane of split view takes over, or else the
    // tab now at its place in the workspace (the last one when it was at the end).
    Closed Close(int id);
    // Takes out a tab that never got a page. When it was active, the first tab of the strip takes over.
    Change Withdraw(int id);
    // To the end of the pinned tabs, or to the first place after them. False: nothing changed.
    bool SetPinned(int id, bool pinned);
    // To place `to` among the tabs of its workspace, kept within its group (pinned or not). False
    // when there is no such tab.
    bool Move(int id, int to);
    // The other unpinned tabs of its workspace, as "close other tabs" closes them.
    std::vector<int> Others(int id) const;

    // ---- split view
    // The pair on screen: both 0 while split view is off or waits because the active tab is not a pane.
    Panes SplitView() const { return split_.Has(active_) ? split_ : Panes{}; }
    // The pair split view keeps, also while it waits behind another tab. It comes back with a pane.
    Panes Held() const { return split_; }
    bool Shown(int id) const { const Panes on = SplitView(); return on ? on.Has(id) : id == active_; }   // on screen
    bool InUse(int id) const { return id == active_ || SplitView().Has(id); }                           // active or a pane on screen
    bool Split(int left, int right);   // two different tabs of the strip
    bool SwapPanes();                  // false: split view is off
    // Replaces the left or right pane of the held split with `tabId` (swaps if it is the other pane).
    // False when split view is off, `tabId` is unknown, or it belongs to another workspace.
    bool ReplacePane(bool left, int tabId);
    bool EndSplit();                   // false: it was off already

    // ---- workspaces: there is always at least one, and one of them is active
    const std::vector<Workspace>& Workspaces() const { return workspaces_; }
    const Workspace* FindWorkspace(int id) const;
    int ActiveWorkspace() const { return activeWorkspace_; }
    int NextWorkspaceId() const { return nextWorkspace_; }
    bool CanAddWorkspace() const { return workspaces_.size() < MAX_WORKSPACES; }
    // The saved workspaces, before the first tab. An empty list means the one there is at first, an
    // unknown `active` the first of the list, and `next` is raised above every id in it.
    void SetWorkspaces(std::vector<Workspace> list, int active, int next);
    // Adds one (its id is given here), moves `moveTab` there (0: none) and switches to it.
    Change AddWorkspace(Workspace workspace, int moveTab);
    // New looks; an empty text keeps the old one. False when there is no such workspace.
    bool UpdateWorkspace(int id, std::wstring name, std::wstring icon, std::wstring color);
    // Selects the tab the workspace had last, or else its first. Ends split view.
    Change SwitchWorkspace(int id);
    // The workspace will remember the moved tab. When it was active, the first tab left where it
    // came from takes over. A pane that moves ends split view.
    Change MoveToWorkspace(int tab, int workspace);
    // Its tabs go to the first of the others, and when it was active that one is switched to. The
    // last workspace stays.
    Change DeleteWorkspace(int id);

private:
    int PinnedCount() const;
    std::unique_ptr<Entry> Take(int index);
    int PickIn(int workspace, int preferred) const;

    std::vector<std::unique_ptr<Entry>> tabs_;
    std::vector<Workspace> workspaces_{ Workspace{} };
    std::map<int, int> lastActive_;   // workspace id -> the tab it had last
    int activeWorkspace_ = 1, nextWorkspace_ = 2;
    int active_ = 0, nextTab_ = 1;
    Panes split_;                     // two tabs of the strip, or off
};

}  // namespace tabs
