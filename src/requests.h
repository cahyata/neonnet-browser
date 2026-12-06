// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Who may send NeonNet a message, and on which thread it is answered. Messages come from NeonNet's own
// pages (https://neonnet.ui/api/...), from the toolbar and the performance panel, and from the helper
// scripts in web pages (process messages). The sender is described with what the browser process knows
// itself, never with what a page says.
//
// Only rules: what a message does is up to the caller. Everything is safe on any thread.
#pragma once
#include <string>
#include <string_view>

namespace requests {

// The two hosts NeonNet serves its own pages from.
inline constexpr wchar_t PAGES_ADDRESS[] = L"https://neonnet.ui/";
inline constexpr wchar_t TOOLBAR_ADDRESS[] = L"https://chrome.neonnet.ui/";
// The one page each of the two UI browsers shows. Neither may show anything else.
inline constexpr wchar_t TOOLBAR_PAGE[] = L"https://chrome.neonnet.ui/chrome.html";
inline constexpr wchar_t PANEL_PAGE[] = L"https://chrome.neonnet.ui/performance.html";

// Which browser sent the message. A caller that cannot tell a tab from other browsers says Other.
enum class Browser { Other, Toolbar, Panel, Tab };

struct Sender {
    Browser browser = Browser::Other;
    bool mainFrame = false;
    std::wstring url;   // the frame's address
};

// ---- NeonNet's pages: /api/...

enum class Api {
    History, HistoryDelete,
    Bookmarks, BookmarkAdd, BookmarkFolder, BookmarkDelete, BookmarkEdit, BookmarkExport, BookmarkImport,
    ClearDataRun, ClearDataStatus,
    Downloads, DownloadRemove, DownloadClear, DownloadCancel, DownloadOpen, DownloadShow, DownloadRetry, DownloadFolder,
    Passwords, PasswordDelete, PasswordNeverRemove, PasswordClear,
    SitePerms, SitePermSet, SitePermReset, SitePermClear,
    Userscripts, UserscriptSave, UserscriptToggle, UserscriptDelete,
    ChromeExt, ChromeExtOpen, ChromeExtStore, ChromeExtEnable,
    Proxy, ProxyToggle, ProxySelect, ProxyTest, ProxyWebRtc, ProxySave, ProxyDelete,
    Settings, SettingSet,
    Keybindings, KeybindingCapture, KeybindingSet, KeybindingReset,
    NewTab, NewTabNote, NewTabDials, NewTabReset,
    EngineSave, EngineDelete,
    Count
};

// Network: the request only reads, and is answered on the thread it arrives on. Window: it changes
// something, so it is answered on the window thread, which does all changes.
enum class Thread { Network, Window };

// What to do with a request.
struct Decision {
    int status = 200;          // anything else: answer with this status and `error`, and do nothing
    const char* error = "";    // the body of that answer: JSON, plain text or empty
    Api api = Api::Count;      // what is asked for
    Thread thread = Thread::Network;
};

// `path` as it is in the address, without the query ("api/history"). `keyMatches`: the request carries
// the key of this run, which only NeonNet's own pages are given.
Decision Check(std::wstring_view path, const Sender& from, bool keyMatches, bool incognito);

// ---- the toolbar and the performance panel: /cmd, /suggest, /bookmarks

// Does this browser show its own page at `url`? The toolbar shows TOOLBAR_PAGE, the panel PANEL_PAGE; a
// "?query" or "#fragment" after the path is fine, any other address (or any other browser) is not. A
// web page that got into one of these browsers fails this, so it is neither trusted nor told anything.
bool ShowsOwnPage(Browser browser, std::wstring_view url);

// The toolbar may send every command, the panel only its own ("perf.…"), and both only from their main
// frame while it shows their own page. `command` is the name alone ("newtab"), without its arguments.
bool MayCommand(const Sender& from, std::wstring_view command);
// Address suggestions and the bookmarks bar: the toolbar's main frame, showing the toolbar's page.
bool MayReadToolbarData(const Sender& from);
// The "navigate" command loads what the toolbar sends, but never a script address. True for a
// "javascript:" address however it is written: in any case, and with the spaces, tabs, newlines and
// other control characters that Chromium drops from an address before it reads its scheme.
bool IsScriptAddress(std::wstring_view url);

// ---- the helper scripts in web pages

// Saved passwords: the main frame of a web page in a tab, and never in an incognito window.
bool MayUsePasswords(const Sender& from, bool incognito);
// What the media reporter says ("audio", "openplayer" ...). Sound and typed text are heard from every
// tab, the rest only from the tab that is shown.
bool MayReportMedia(const Sender& from, std::wstring_view kind, bool shownTab);

}  // namespace requests
