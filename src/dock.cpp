// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The social dock's transitions (dock.h): each one changes the State and says, in a Plan, what
// main.cpp must do to catch the windows up, in the order the Plan lists them. The plans are the
// steps the old SetWaOpen() and SelectDockApp() took, field for field.
#include "dock.h"

#include <algorithm>
#include <cstdlib>

namespace dock {

static bool InRange(int idx) { return idx >= 0 && idx < APPS; }

Plan SetOpen(State& st, bool open) {
    Plan p;
    if (open == st.open) return p;
    st.open = open;
    if (open) {
        p.ensureHeader = true;
        p.ensureBrowser = st.active;
        p.layout = true;
        p.focusApp = st.active;
    } else {
        p.collectGarbage = true;
        p.layout = true;
        p.backgroundLimit = true;
        p.focusPage = true;
    }
    p.sendState = true;
    return p;
}

Plan Select(State& st, int idx) {
    Plan p;
    if (!InRange(idx)) return p;
    st.active = idx;
    if (st.open) {
        p.ensureBrowser = idx;
        p.layout = true;
        p.backgroundLimit = true;
        p.focusApp = idx;
    }
    p.invalidateHeader = true;
    p.sendState = true;
    return p;
}

int UnreadFromTitle(const std::wstring& title) {
    if (title.empty() || title[0] != L'(') return 0;
    const std::wstring::size_type close = title.find(L')');
    if (close == std::wstring::npos || close <= 1) return 0;
    return std::max(0, _wtoi(title.substr(1, close - 1).c_str()));
}

bool SetUnread(State& st, int idx, int n) {
    if (!InRange(idx) || st.unread[idx] == n) return false;
    st.unread[idx] = n;
    return true;
}

int TotalUnread(const State& st) {
    int total = 0;
    for (int i = 0; i < APPS; i++) total += st.unread[i];
    return total;
}

bool ToggleMuteActive(State& st) {
    st.muted[st.active] = !st.muted[st.active];
    return st.muted[st.active];
}

bool DragTo(State& st, int widthDip) {
    if (widthDip == st.widthDip) return false;
    st.widthDip = widthDip;
    return true;
}

}  // namespace dock
