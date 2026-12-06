// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "tabs.h"
#include <algorithm>
#include <utility>

namespace tabs {

std::vector<Entry*> Strip::All() const {
    std::vector<Entry*> all;
    for (const auto& t : tabs_) all.push_back(t.get());
    return all;
}

std::vector<Entry*> Strip::In(int workspace) const {
    std::vector<Entry*> in;
    for (const auto& t : tabs_) if (t->workspace_ == workspace) in.push_back(t.get());
    return in;
}

Entry* Strip::Find(int id) const {
    for (const auto& t : tabs_) if (t->id_ == id) return t.get();
    return nullptr;
}

int Strip::IndexOf(int id) const {
    for (size_t i = 0; i < tabs_.size(); i++) if (tabs_[i]->id_ == id) return (int)i;
    return -1;
}

// Pinned tabs always form the left end of the strip, so this is also where the others begin.
int Strip::PinnedCount() const {
    int n = 0;
    for (const auto& t : tabs_) if (t->pinned_) n++;
    return n;
}

int Strip::Open(std::unique_ptr<Entry> tab, bool activate, int at) {
    const int id = tab->id_ = nextTab_++;
    tab->workspace_ = activeWorkspace_;
    tab->pinned_ = false;
    const int size = (int)tabs_.size(), cur = IndexOf(active_);
    int pos = at >= 0 ? std::min(at, size) : (cur < 0 ? size : cur + 1);
    pos = std::max(pos, PinnedCount());   // a new tab opened next to a pinned one must not end up among the pinned tabs
    tabs_.insert(tabs_.begin() + pos, std::move(tab));
    if (activate) active_ = id;   // a split view waits behind it
    return id;
}

int Strip::Restore(std::unique_ptr<Entry> tab, int workspace, bool pinned) {
    const int id = tab->id_ = nextTab_++;
    tab->workspace_ = FindWorkspace(workspace) ? workspace : activeWorkspace_;
    tab->pinned_ = pinned;
    tabs_.insert(pinned ? tabs_.begin() + PinnedCount() : tabs_.end(), std::move(tab));
    return id;
}

// `preferred` when it is a tab of the workspace, else the first tab there; 0 when it has none.
int Strip::PickIn(int workspace, int preferred) const {
    if (const Entry* t = Find(preferred)) if (t->workspace_ == workspace) return preferred;
    const std::vector<Entry*> in = In(workspace);
    return in.empty() ? 0 : in.front()->id_;
}

Change Strip::Resume(int saved) { return Select(PickIn(activeWorkspace_, saved)); }

Change Strip::Select(int id) {
    Change c;
    const Entry* tab = Find(id);
    if (!tab) return c;
    c.done = true;
    c.next = Next::Show;
    c.previous = active_;
    // A split view waits behind a tab that is not a pane, but not behind one of another workspace.
    if (split_) if (const Entry* pane = Find(split_.left)) if (pane->workspace_ != tab->workspace_) split_ = {};
    active_ = id;
    if (FindWorkspace(tab->workspace_)) {
        activeWorkspace_ = tab->workspace_;
        lastActive_[activeWorkspace_] = id;
    }
    return c;
}

bool Strip::FocusPane(int id) {
    if (!SplitView().Has(id) || id == active_) return false;
    active_ = id;
    return true;
}

int Strip::Neighbour(int step) const {
    const std::vector<Entry*> in = In(activeWorkspace_);
    const int n = (int)in.size();
    for (int i = 0; i < n; i++)
        if (in[i]->id_ == active_) return n > 1 ? in[((i + step) % n + n) % n]->id_ : 0;
    return 0;
}

int Strip::Numbered(int number) const {
    const std::vector<Entry*> in = In(activeWorkspace_);
    if (in.empty()) return 0;
    const size_t i = (number == 9) ? in.size() - 1 : (size_t)(number - 1);
    return i < in.size() ? in[i]->id_ : 0;
}

// Takes the tab at `index` out. Split view cannot go on without one of its panes.
std::unique_ptr<Entry> Strip::Take(int index) {
    std::unique_ptr<Entry> tab = std::move(tabs_[index]);
    tabs_.erase(tabs_.begin() + index);
    if (split_.Has(tab->id_)) split_ = {};
    return tab;
}

Closed Strip::Close(int id) {
    Closed r;
    const int i = IndexOf(id);
    if (i < 0) return r;
    const int workspace = tabs_[i]->workspace_;
    int place = 0;   // among the tabs of its workspace
    for (int k = 0; k < i; k++) if (tabs_[k]->workspace_ == workspace) place++;
    const Panes was = split_;
    r.tab = Take(i);
    r.index = i;
    Change& c = r.change;
    c.done = true;
    c.previous = active_;
    c.paneRemoved = was.Has(id);
    const std::vector<Entry*> in = In(activeWorkspace_);
    if (in.empty()) {
        if (active_ == id) active_ = 0;
        c.next = Next::Open;
    } else if (active_ == id) {
        const int other = !c.paneRemoved ? 0 : (id == was.left ? was.right : was.left);
        Select(other ? other : in[std::min(place, (int)in.size() - 1)]->id_);
        c.next = Next::Show;
    }
    return r;
}

Change Strip::Withdraw(int id) {
    Change c;
    const int i = IndexOf(id);
    if (i < 0) return c;
    c.done = true;
    c.previous = active_;
    c.paneRemoved = split_.Has(id);
    Take(i);
    if (active_ != id) return c;
    if (tabs_.empty()) active_ = 0;
    else {
        Select(tabs_.front()->id_);
        c.next = Next::Show;
    }
    return c;
}

bool Strip::SetPinned(int id, bool pinned) {
    const int from = IndexOf(id);
    if (from < 0 || tabs_[from]->pinned_ == pinned) return false;
    std::unique_ptr<Entry> tab = std::move(tabs_[from]);
    tabs_.erase(tabs_.begin() + from);
    tab->pinned_ = pinned;
    tabs_.insert(tabs_.begin() + PinnedCount(), std::move(tab));
    return true;
}

bool Strip::Move(int id, int to) {
    const int from = IndexOf(id);
    if (from < 0) return false;
    const int workspace = tabs_[from]->workspace_;
    std::vector<int> in;   // where the tabs of its workspace are
    int pins = 0;
    for (int k = 0; k < (int)tabs_.size(); k++) {
        if (tabs_[k]->workspace_ != workspace) continue;
        if (tabs_[k]->pinned_) pins++;
        in.push_back(k);
    }
    const bool p = tabs_[from]->pinned_;
    to = std::max(p ? 0 : pins, std::min(to, p ? pins - 1 : (int)in.size() - 1));
    const int target = in[to];
    if (target != from) {
        std::unique_ptr<Entry> tab = std::move(tabs_[from]);
        tabs_.erase(tabs_.begin() + from);
        tabs_.insert(tabs_.begin() + target, std::move(tab));
    }
    return true;
}

std::vector<int> Strip::Others(int id) const {
    std::vector<int> others;
    const Entry* tab = Find(id);
    if (!tab) return others;
    for (const auto& t : tabs_)
        if (t->id_ != id && t->workspace_ == tab->workspace_ && !t->pinned_) others.push_back(t->id_);
    return others;
}

bool Strip::Split(int left, int right) {
    if (left == right || !Find(left) || !Find(right)) return false;
    split_ = { left, right };
    return true;
}

bool Strip::SwapPanes() {
    if (!split_) return false;
    std::swap(split_.left, split_.right);
    return true;
}

bool Strip::ReplacePane(bool left, int tabId) {
    if (!split_) return false;
    const Entry* tab = Find(tabId);
    if (!tab) return false;
    int& target = left ? split_.left : split_.right;
    const int other = left ? split_.right : split_.left;
    if (tabId == target) return true;
    if (tabId == other) return SwapPanes();
    const Entry* otherTab = Find(other);
    if (!otherTab || otherTab->workspace_ != tab->workspace_) return false;
    const int old = target;
    target = tabId;
    if (active_ == old) {
        active_ = tabId;
        if (FindWorkspace(tab->workspace_)) {
            activeWorkspace_ = tab->workspace_;
            lastActive_[activeWorkspace_] = tabId;
        }
    }
    return true;
}

bool Strip::EndSplit() {
    if (!split_) return false;
    split_ = {};
    return true;
}

const Workspace* Strip::FindWorkspace(int id) const {
    for (const Workspace& w : workspaces_) if (w.id == id) return &w;
    return nullptr;
}

void Strip::SetWorkspaces(std::vector<Workspace> list, int active, int next) {
    if (list.empty()) {
        list.push_back(Workspace{});
        active = list.front().id;
    }
    workspaces_ = std::move(list);
    lastActive_.clear();
    nextWorkspace_ = std::max(next, 2);
    for (const Workspace& w : workspaces_) nextWorkspace_ = std::max(nextWorkspace_, w.id + 1);
    activeWorkspace_ = FindWorkspace(active) ? active : workspaces_.front().id;
}

Change Strip::AddWorkspace(Workspace workspace, int moveTab) {
    if (!CanAddWorkspace()) return {};
    const int id = workspace.id = nextWorkspace_++;
    workspaces_.push_back(std::move(workspace));
    if (Entry* t = Find(moveTab)) t->workspace_ = id;
    return SwitchWorkspace(id);
}

bool Strip::UpdateWorkspace(int id, std::wstring name, std::wstring icon, std::wstring color) {
    for (Workspace& w : workspaces_) {
        if (w.id != id) continue;
        if (!name.empty()) w.name = std::move(name);
        if (!icon.empty()) w.icon = std::move(icon);
        if (!color.empty()) w.color = std::move(color);
        return true;
    }
    return false;
}

Change Strip::SwitchWorkspace(int id) {
    Change c;
    if (!FindWorkspace(id)) return c;
    c.done = true;
    c.previous = active_;
    if (FindWorkspace(activeWorkspace_)) lastActive_[activeWorkspace_] = active_;   // not when it was just deleted
    split_ = {};
    activeWorkspace_ = id;
    const auto last = lastActive_.find(id);
    if (const int pick = PickIn(id, last == lastActive_.end() ? 0 : last->second)) {
        Select(pick);
        c.next = Next::Show;
    } else {
        c.next = Next::Open;   // the active tab stays until then: the new one opens right after it
    }
    return c;
}

Change Strip::MoveToWorkspace(int tab, int workspace) {
    Change c;
    Entry* t = Find(tab);
    if (!t || !FindWorkspace(workspace) || t->workspace_ == workspace) return c;
    c.done = true;
    c.previous = active_;
    const int from = t->workspace_;
    t->workspace_ = workspace;
    c.paneRemoved = split_.Has(tab);
    if (c.paneRemoved) split_ = {};   // a pane cannot stay on screen from another workspace
    lastActive_[workspace] = tab;
    if (tab != active_) return c;
    const std::vector<Entry*> left = In(from);
    if (left.empty()) c.next = Next::Open;
    else {
        Select(left.front()->id_);
        c.next = Next::Show;
    }
    return c;
}

Change Strip::DeleteWorkspace(int id) {
    Change c;
    if (workspaces_.size() <= 1) return c;
    size_t i = 0;
    while (i < workspaces_.size() && workspaces_[i].id != id) i++;
    if (i == workspaces_.size()) return c;
    const int fallback = workspaces_[i == 0 ? 1 : 0].id;
    for (const auto& t : tabs_) if (t->workspace_ == id) t->workspace_ = fallback;
    workspaces_.erase(workspaces_.begin() + i);
    lastActive_.erase(id);
    if (activeWorkspace_ == id) return SwitchWorkspace(fallback);
    c.done = true;
    c.previous = active_;
    return c;
}

}  // namespace tabs
