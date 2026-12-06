// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Every message the toolbar page gets from the app (`window.__nn({...})`) and the JSON pieces inside
// them: the state (the tabs of the active workspace, the workspaces, the address and its back and
// forward state, the settings the toolbar draws with, the find bar, the search engine, the site
// panel, split view, the unread dock count, zoom, downloads, and the shield, proxy, theme and
// shortcut panels), the palette, and the small messages (find count, modal, workspace editor, focus
// cycle and the bare commands).
//
// main.cpp gathers the values from its window, the tab strip, the store, the settings, the engines,
// the proxy and the download list, then calls one of the functions here; the text is built here.
// Nothing here touches a window, a lock, a file, CEF or a clock, so `tests/chromestate_test.cpp`
// checks the text on its own.
//
// The small rules the toolbar would otherwise have to know live here: forward is off on an error
// page, a tab's icon is sent only while favicons are on, zoom is a percent, the bookmarks bar is
// `[]` while it is off, the window caption falls back to "New tab", a palette tab with no title is
// "New tab", a tab without a workspace has the color #00e5ff, and the split side is "L" or "R". The
// state, palette and piece JSON is byte for byte what main.cpp wrote before the move, including its
// escaping: unlike `listtext::Json()`, `<` stays as it is and U+2028 and U+2029 are escaped (the
// tests pin both). The small messages used to be JavaScript literals with single quotes; they are
// JSON now, which the page reads the same way.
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

    std::wstring siteJson = L"{}";           // SiteJson(url) below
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

// ---- the pieces of the state message -------------------------------------------------------------

// The lock icon panel for the active page. `shown` false is the panel with no data: "null".
// NeonNet's own pages (`internal`) have no permissions, dark-mode entry or exemption. `warn` is the
// user's certificate allowance for this host; it counts only for an https page that is not internal.
struct SiteView {
    bool shown = false;
    bool internal = false;
    bool https = false;
    std::wstring origin, host;
    bool warn = false;
    std::wstring perms = L"{}";     // permissions::SiteJson(origin), used when not internal
    std::wstring darkHost;          // sites::EntryFor(ForceDark, host), used when not internal
    bool darkExempt = false;        // sites::Excepted(ForceDark, host), used when not internal
};
std::wstring SiteJson(const SiteView& v);

// The shield panel: the two switches, the site's exemptions, and what the active tab blocked.
struct ShieldView {
    bool adsOn = false, trackersOn = false;
    std::wstring host;              // the site the panel is for
    bool siteAdsOff = false, siteTrackersOff = false;
    int ads = 0, trackers = 0;
    std::vector<std::wstring> trackerList;
};
std::wstring ShieldJson(const ShieldView& v);

// The theme panel: the accent preset and its colours, light mode and the interface language.
struct ThemeView {
    std::wstring preset, pink, pink2, cyan;
    bool light = false;
    std::wstring lang = L"en";
};
std::wstring ThemeJson(const ThemeView& v);

// ---- the palette: one `togglePalette` message ----------------------------------------------------

// One tab in the palette, over every workspace.
struct PaletteTab {
    int id = 0;
    std::wstring title;            // "New tab" when empty
    std::wstring url;
    int workspace = 1;             // the tab's workspace id
    bool hasWorkspace = false;     // false: the name is "" and the color #00e5ff
    std::wstring wsName, wsColor;
    bool pinned = false, muted = false, audible = false, discarded = false;
    bool inSplit = false;          // the tab is one of the two split panes
    bool splitLeft = false;        // and it is the left one ("L"; "R" otherwise)
    bool active = false;
};

// What the palette shows: its tabs and the state of the active tab and of the window.
struct PaletteView {
    std::vector<PaletteTab> tabs;
    bool activePinned = false, activeMuted = false, hasActive = false;
    bool canReopen = false, canStar = false, starred = false;
    bool forceDark = false;
    std::wstring darkHost;
    bool darkExempt = false;
    bool blockAds = false, blockTrackers = false;
    bool proxyOn = false;
    std::wstring proxyName;
    bool scanlines = false, bookmarksBar = false, perfPanel = false;
    bool waOpen = false;
    int waUnread = 0;
    bool splitActive = false;
    bool splitPartner = false;
    bool canReader = false, readerMode = false, incognito = false;
    std::wstring keysJson = L"{}";  // commands::KeysJson(): the badges show the user's own shortcuts
    std::wstring themeJson = L"{}"; // ThemeJson(...)
};
std::wstring BuildPalette(const PaletteView& p);

// ---- the small messages --------------------------------------------------------------------------

// `{"type":"findResult","count":N,"active":M}`: the find bar's match count.
std::wstring FindResult(int count, int active);
// `{"type":"modal","on":true|false}`: the app's own popup menu is up or gone.
std::wstring Modal(bool on);
// `{"type":"wsEdit","id":N}`: open the workspace editor for workspace N (0: a new one).
std::wstring WsEdit(int id);
// `{"type":"cycleFocus","shift":true|false}`: Tab or Shift+Tab leaves the toolbar.
std::wstring CycleFocus(bool shift);
// `{"type":"<type>"}` for the messages with no data: focusUrl, focusFind, toggleTabList, closeDrops.
// `type` is a plain ASCII word.
std::wstring Plain(const wchar_t* type);

}  // namespace chromestate
