// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The JSON of the state message the toolbar page gets (`window.__nn({...})`): the tabs of the
// active workspace, the workspaces, the address and its back and forward state, the settings the
// toolbar draws with, the find bar, the search engine, the site panel, split view, the unread dock
// count, zoom, downloads, and the shield, proxy, theme and shortcut panels.
//
// main.cpp gathers a View from its window, the tab strip, the store, the settings, the engines, the
// proxy and the download list; Build() writes the text. Nothing here touches a window, a lock, a
// file, CEF or a clock, so `tests/chromestate_test.cpp` checks the text on its own.
//
// The small rules the toolbar would otherwise have to know live here: forward is off on an error
// page, a tab's icon is sent only while favicons are on, zoom is a percent, the bookmarks bar is
// `[]` while it is off, and the window caption falls back to "New tab". The JSON is byte for byte
// what main.cpp wrote before the move, including its escaping: unlike `listtext::Json()`, `<` stays
// as it is and U+2028 and U+2029 are escaped (the tests pin both).
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace chromestate {

// One tab of the active workspace, as the toolbar draws it.
struct Tab {
    int id = 0;
    std::wstring title;
    std::wstring url;      // the address the toolbar shows: the failed one on an error page
    bool loading = false;
    bool discarded = false;
    bool audible = false;
    bool muted = false;
    bool pinned = false;
    std::wstring icon;     // sent only while `View::favicons` is on
};

// One workspace of the tab strip.
struct Workspace {
    int id = 1;
    std::wstring name, icon, color;
    size_t count = 0;      // its tabs
};

// Everything SendState() reads, as plain values.
struct View {
    std::wstring title;    // the active tab's title: the window caption, not the JSON (Build ignores it)
    std::vector<Tab> tabs;
    int active = 0;        // the active tab's id
    int activeWorkspace = 1;
    std::vector<Workspace> workspaces;

    std::wstring url;      // the active tab's address
    bool canBack = false, canFwd = false;
    bool errorPage = false;   // the active tab shows an error page: no forward
    bool loading = false;

    bool scanlines = false, favicons = false, incognito = false;
    bool perfPanel = false, maximized = false;
    std::wstring tabLayout = L"top";   // "top" | "side": where the tab strip stands
    bool sideCollapsed = false;        // the side strip at its 48 DIP, icons only
    int sideWidth = 240;               // the strip's full width in DIP (CSS px)
    bool sideHover = false;            // the strip stays at 48 DIP and opens over the page while the pointer is on it
    std::wstring addrWidth = L"full";  // "full" | "short": the address bar's width in the side row
    bool recordable = false;   // store::Recordable(url)
    bool starred = false;      // store::FindBookmark(url) != 0

    bool bookmarksBar = false;
    std::wstring bookmarksBarJson = L"[]";   // store::BookmarksBarJson(); ignored while off

    bool findOpen = false, findCase = false;
    std::wstring findText;

    std::wstring searchUrl, searchId, searchName;
    std::wstring enginesJson = L"[]";        // engines::Json(false)

    std::wstring siteJson = L"{}";           // SiteJson(url)
    int splitLeft = 0, splitRight = 0;       // split view: its two panes, 0 when off
    bool canReader = false, readerMode = false, forceDark = false, waOpen = false;
    int waUnread = 0;                        // unread messages of the three dock apps
    double zoomLevel = 0;                    // CefBrowserHost::GetZoomLevel(); 0 is 100%
    bool dlActive = false;
    int dlPct = 0, dlSeq = 0;

    std::wstring shieldJson = L"{}", proxyJson = L"{}", themeJson = L"{}", keysJson = L"{}";
};

// The state message as the toolbar page gets it.
std::string Build(const View& v);

// The window caption: the title, "New tab" when it is empty, and the kind of window.
std::wstring WindowTitle(const std::wstring& title, bool incognito);

}  // namespace chromestate
