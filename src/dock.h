// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The social dock's state and what a change of it asks the host to do. The dock is the side panel
// with the three apps (WhatsApp, Instagram, Discord; "wa" in the older code): whether it is open,
// which app is shown, how wide it is, how many messages each app has unread, and whether it is
// muted.
//
// main.cpp owns the windows, the header, the browsers and the ids; it fills a State, calls
// SetOpen() or Select(), and carries the returned Plan out in the one order it lists. Nothing here
// touches a window, CEF or `g`, so `tests/dock_test.cpp` checks every transition on its own.
#pragma once
#include <string>

namespace dock {

constexpr int APPS = 3;   // must equal DOCK_APPS in main.cpp and sleeppolicy::DOCK_APPS

// The dock as it is now.
struct State {
    bool open = false;                 // the panel is shown
    int active = 0;                    // which app is shown
    int widthDip = 500;                // the DockWidth setting, or what dragging made of it
    bool dragging = false;             // the grip is being dragged
    bool muted[APPS]{};                // audio of each app
    int unread[APPS]{};                // unread messages each app's title reports
};

// What the host must do after a transition, in this fixed order. Every member false/-1 = nothing.
struct Plan {
    bool ensureHeader = false;         // create the header window if missing
    int  ensureBrowser = -1;           // create the browser of this app if it does not exist
    bool collectGarbage = false;       // HeapProfiler.collectGarbage on every existing dock browser
    bool layout = false;               // Layout()
    bool backgroundLimit = false;      // ApplyBackgroundLimit()
    int  focusApp = -1;                // give this app's browser the keyboard focus (if it exists)
    bool focusPage = false;            // FocusPage()
    bool invalidateHeader = false;     // repaint the header (its tabs and mute button)
    bool sendState = false;            // SendState()
};

// Opens or closes the dock. No-op Plan when it is already in that state.
Plan SetOpen(State& st, bool open);

// Shows the app at `idx`. Out-of-range: no-op Plan. While closed only the header and the state
// change: no browser is created and nothing is laid out.
Plan Select(State& st, int idx);

// The unread count a dock app's title reports: "(3) WhatsApp" -> 3, otherwise 0.
int UnreadFromTitle(const std::wstring& title);

// Sets one app's unread count. True when the value changed.
bool SetUnread(State& st, int idx, int n);

// The unread messages of all three apps, as the toolbar badge shows them.
int TotalUnread(const State& st);

// Flips the mute of the active app. Returns the new value.
bool ToggleMuteActive(State& st);

// Records a new width in DIP while the grip is dragged. True when it changed.
bool DragTo(State& st, int widthDip);

}  // namespace dock
