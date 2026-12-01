// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The tabs NeonNet keeps between two runs (see docs/ARCHITECTURE.md, "Saved files" and "Tab order,
// pinned tabs and session restore"): the formats of session.txt (the open tabs) and workspaces.txt
// (the workspaces), and the plan for the first tabs of a window. Text goes in and values come out,
// with the limits and rules of the formats. Nothing here reads or writes a file or creates a tab:
// main.cpp does that through files::Saved and carries the plan out, and the tabs module keeps the
// strip.
//
// A reader keeps what it can understand. `understood` is false when some of the text was left out,
// and then the caller keeps a copy of the file before the file is replaced.
#pragma once
#include "tabs.h"
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace session {

// A file this big or bigger is not read: files::Saved counts it as unreadable.
constexpr size_t WORKSPACES_FILE_LIMIT = 256 * 1024;
constexpr size_t SESSION_FILE_LIMIT = 4 * 1024 * 1024;

// ---- workspaces.txt

// The workspaces and the two numbers the file keeps with them.
struct WorkspaceList {
    std::vector<tabs::Workspace> list;   // in the order of the tab strip
    int active = 1;                      // the active workspace
    int next = 2;                        // the id the next new workspace gets (at least this)
};

// The look of a workspace as the file keeps it.
struct Look {
    std::wstring name, icon, color;
};

// Control characters and tabs become spaces, spaces at both ends go, and each text is cut to its
// length in UTF-16 units: the name to 24, the icon to 4, the colour to 16. A colour that does not start
// with '#' is emptied. An empty text is left empty: what it means is up to the caller.
Look CleanLook(std::wstring name, std::wstring icon, std::wstring color);

// The whole of workspaces.txt for `ws`, as the workspaces are given.
std::string WorkspacesText(const WorkspaceList& ws);

struct WorkspacesRead {
    WorkspaceList ws;          // what was understood, and the defaults where the text gave nothing
    bool header = false;       // the first line is this format's header, so the text is NeonNet's own
    bool understood = true;    // false: some of the text was left out or changed
};

// Reads workspaces.txt. At most tabs::MAX_WORKSPACES workspaces are read.
WorkspacesRead ReadWorkspaces(const std::string& text);

// ---- session.txt

// One tab as the file keeps it.
struct SavedTab {
    std::wstring url;          // the address shown (for a tab on an error page, the one that failed)
    std::wstring title;
    bool pinned = false;
    bool active = false;       // the tab that was selected
    int workspace = 1;         // its workspace; 1 is the first one and needs no mark in the file
};

// The whole of session.txt for `tabs`, which are given in strip order. A tab whose address is not
// http, https or file, that has a control character, or is over 8000 characters long is left out,
// and so is every tab after the 200th kept one.
std::string SessionText(const std::vector<SavedTab>& tabs);

struct SessionRead {
    std::vector<SavedTab> tabs;   // in the order of the file, at most 200
    bool header = false;          // the first line is this format's header, so the text is NeonNet's own
    bool understood = true;       // false: some of the text was left out or changed
};

// Reads session.txt.
SessionRead ReadSession(const std::string& text);

// ---- the first tabs of a window

struct StartPlan {
    std::vector<SavedTab> restore;   // the saved tabs that come back, in the order of the file
    int active = -1;                 // index in `restore` of the saved tab to select; -1 for none, or when openNew
    bool openNew = true;             // a new tab is opened, after the restored ones, and selected
};

// What comes back at start-up. `saved` are the tabs ReadSession gave (none in an incognito window).
// `restoreAll` is the setting that brings back every saved tab; without it only the pinned ones come
// back. `startGiven` says NeonNet was started with an address, which a new tab is opened for. A lone
// saved new tab page that is not pinned is not worth bringing back, and `newTabAddress` is what
// identifies one.
StartPlan PlanStart(const WorkspaceList& ws, const std::vector<SavedTab>& saved, bool restoreAll,
                    bool startGiven, std::wstring_view newTabAddress);

}  // namespace session
