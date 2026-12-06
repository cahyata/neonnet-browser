// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the requests module (src/requests.h): who may send a message, and where it is answered.
// Run with: build.ps1 -Test

#include "requests.h"
#include "test.h"
#include <set>

using namespace requests;

namespace {

Sender From(Browser browser, bool mainFrame, const wchar_t* url) { return { browser, mainFrame, url }; }

const Sender PAGE = From(Browser::Other, true, L"https://neonnet.ui/settings.html");
const Sender TOOLBAR = From(Browser::Toolbar, true, L"https://chrome.neonnet.ui/chrome.html");
const Sender PANEL = From(Browser::Panel, true, L"https://chrome.neonnet.ui/performance.html");
const Sender WEB_TAB = From(Browser::Tab, true, L"https://example.com/login");

// Every address the pages may ask for. `reads`: it changes nothing. `incognito`: an incognito window may use it.
struct Expected { const wchar_t* path; Api api; bool reads; bool incognito; };
const Expected ALL[] = {
    { L"api/history", Api::History, true, true }, { L"api/history/delete", Api::HistoryDelete, false, true },
    { L"api/bookmarks", Api::Bookmarks, true, true }, { L"api/bookmarks/add", Api::BookmarkAdd, false, false },
    { L"api/bookmarks/folder", Api::BookmarkFolder, false, false }, { L"api/bookmarks/delete", Api::BookmarkDelete, false, true },
    { L"api/bookmarks/edit", Api::BookmarkEdit, false, true }, { L"api/bookmarks/export", Api::BookmarkExport, true, true },
    { L"api/bookmarks/import", Api::BookmarkImport, false, false },
    { L"api/cleardata/run", Api::ClearDataRun, false, true }, { L"api/cleardata/status", Api::ClearDataStatus, true, true },
    { L"api/downloads", Api::Downloads, true, true }, { L"api/downloads/remove", Api::DownloadRemove, false, true },
    { L"api/downloads/clear", Api::DownloadClear, false, true }, { L"api/downloads/cancel", Api::DownloadCancel, false, true },
    { L"api/downloads/open", Api::DownloadOpen, false, true }, { L"api/downloads/show", Api::DownloadShow, false, true },
    { L"api/downloads/retry", Api::DownloadRetry, false, true }, { L"api/downloads/folder", Api::DownloadFolder, false, true },
    { L"api/passwords", Api::Passwords, true, true }, { L"api/passwords/delete", Api::PasswordDelete, false, true },
    { L"api/passwords/never/remove", Api::PasswordNeverRemove, false, true }, { L"api/passwords/clear", Api::PasswordClear, false, true },
    { L"api/siteperms", Api::SitePerms, true, true }, { L"api/siteperms/set", Api::SitePermSet, false, true },
    { L"api/siteperms/reset", Api::SitePermReset, false, true }, { L"api/siteperms/clear", Api::SitePermClear, false, true },
    { L"api/userscripts", Api::Userscripts, true, true }, { L"api/userscripts/save", Api::UserscriptSave, false, true },
    { L"api/userscripts/toggle", Api::UserscriptToggle, false, true }, { L"api/userscripts/delete", Api::UserscriptDelete, false, true },
    { L"api/chromeext", Api::ChromeExt, true, true }, { L"api/chromeext/open", Api::ChromeExtOpen, false, false },
    { L"api/chromeext/store", Api::ChromeExtStore, false, false }, { L"api/chromeext/enable", Api::ChromeExtEnable, false, false },
    { L"api/proxy", Api::Proxy, true, true },{ L"api/proxy/toggle", Api::ProxyToggle, false, true },
    { L"api/proxy/select", Api::ProxySelect, false, true }, { L"api/proxy/test", Api::ProxyTest, true, true },
    { L"api/proxy/webrtc", Api::ProxyWebRtc, false, true }, { L"api/proxy/save", Api::ProxySave, false, false },
    { L"api/proxy/delete", Api::ProxyDelete, false, false },
    { L"api/settings", Api::Settings, true, true }, { L"api/settings/set", Api::SettingSet, false, true },
    { L"api/keybindings", Api::Keybindings, true, true }, { L"api/keybindings/capture", Api::KeybindingCapture, false, true },
    { L"api/keybindings/set", Api::KeybindingSet, false, false }, { L"api/keybindings/reset", Api::KeybindingReset, false, false },
    { L"api/newtab", Api::NewTab, true, true }, { L"api/newtab/note", Api::NewTabNote, false, true },
    { L"api/newtab/dials", Api::NewTabDials, false, true }, { L"api/newtab/reset", Api::NewTabReset, false, true },
    { L"api/engines/save", Api::EngineSave, false, true }, { L"api/engines/delete", Api::EngineDelete, false, true },
};

void Addresses() {
    std::set<Api> seen;
    for (const Expected& e : ALL) {
        const Decision d = Check(e.path, PAGE, true, false);
        CHECK(d.status == 200 && d.api == e.api);
        // a change is never answered on the network thread
        CHECK(d.thread == (e.reads ? Thread::Network : Thread::Window));
        const Decision i = Check(e.path, PAGE, true, true);
        CHECK(i.status == (e.incognito ? 200 : 403));
        if (!e.incognito) CHECK(std::string(i.error).rfind("{\"error\":\"incognito", 0) == 0);
        seen.insert(e.api);
    }
    CHECK(seen.size() == (size_t)Api::Count);
    CHECK(std::string(Check(L"api/bookmarks/add", PAGE, true, true).error) == "{\"error\":\"incognito\"}");
    CHECK(std::string(Check(L"api/proxy/save", PAGE, true, true).error) == "{\"error\":\"incognito cannot modify saved profiles\"}");
    CHECK(std::string(Check(L"api/keybindings/set", PAGE, true, true).error) == "{\"error\":\"incognito cannot modify keybindings\"}");
    for (const wchar_t* unknown : { L"api/", L"api/zzz", L"api/history/", L"api/History", L"api/history/zzz", L"history", L"" }) {
        const Decision d = Check(unknown, PAGE, true, false);
        CHECK(d.status == 404 && std::string(d.error) == "not found");
    }
}

void WhoMayAsk() {
    auto status = [](const Sender& from, bool key = true) { return Check(L"api/settings", from, key, false).status; };
    CHECK(status(PAGE) == 200);
    CHECK(status(From(Browser::Tab, true, L"https://neonnet.ui/history.html")) == 200);
    CHECK(status(TOOLBAR) == 200);
    CHECK(status(PAGE, false) == 403);                                                              // no key
    CHECK(status(From(Browser::Other, false, L"https://neonnet.ui/settings.html")) == 403);         // a frame inside a page
    CHECK(status(WEB_TAB) == 403);
    CHECK(status(From(Browser::Other, true, L"https://neonnet.ui.evil.example/")) == 403);
    CHECK(status(From(Browser::Other, true, L"https://evil.example/https://neonnet.ui/")) == 403);
    CHECK(status(From(Browser::Other, true, L"http://neonnet.ui/settings.html")) == 403);
    CHECK(status(From(Browser::Other, true, L"")) == 403);
    CHECK(status(PANEL) == 403);                                                                    // the toolbar's host is for the toolbar
    CHECK(status(From(Browser::Other, true, L"https://chrome.neonnet.ui/chrome.html")) == 403);
    CHECK(status(Sender{}) == 403);
    // a stranger gets the same answer for any address
    CHECK(Check(L"api/zzz", WEB_TAB, true, false).status == 403);
    CHECK(Check(L"api/bookmarks/add", WEB_TAB, true, true).status == 403);
}

void OwnPages() {
    const wchar_t* toolbarPage = L"https://chrome.neonnet.ui/chrome.html";
    const wchar_t* panelPage = L"https://chrome.neonnet.ui/performance.html";
    CHECK(ShowsOwnPage(Browser::Toolbar, toolbarPage));
    CHECK(ShowsOwnPage(Browser::Panel, panelPage));
    CHECK(ShowsOwnPage(Browser::Toolbar, L"https://chrome.neonnet.ui/chrome.html?theme=dark"));
    CHECK(ShowsOwnPage(Browser::Toolbar, L"https://chrome.neonnet.ui/chrome.html#top"));
    CHECK(ShowsOwnPage(Browser::Panel, L"https://chrome.neonnet.ui/performance.html?a=1#b"));
    // each browser has its own page only
    CHECK(!ShowsOwnPage(Browser::Toolbar, panelPage));
    CHECK(!ShowsOwnPage(Browser::Panel, toolbarPage));
    CHECK(!ShowsOwnPage(Browser::Tab, toolbarPage));
    CHECK(!ShowsOwnPage(Browser::Other, toolbarPage));
    CHECK(!ShowsOwnPage(Browser::Other, panelPage));
    // look-alikes
    for (const wchar_t* url : { L"", L"https://evil.example/", L"https://chrome.neonnet.ui/", L"https://chrome.neonnet.ui/chrome.htm",
                                L"https://chrome.neonnet.ui/chrome.html.evil", L"https://chrome.neonnet.ui/chrome.html/",
                                L"https://chrome.neonnet.ui/chrome.htmlx?a", L"https://chrome.neonnet.ui/other.html",
                                L"https://chrome.neonnet.ui.evil.example/chrome.html", L"https://chrome.neonnet.ui@evil.example/chrome.html",
                                L"https://evil.example/https://chrome.neonnet.ui/chrome.html", L"http://chrome.neonnet.ui/chrome.html",
                                L"https://neonnet.ui/chrome.html", L"HTTPS://chrome.neonnet.ui/chrome.html", L" https://chrome.neonnet.ui/chrome.html" })
        CHECK(!ShowsOwnPage(Browser::Toolbar, url));
    for (const wchar_t* url : { L"", L"https://chrome.neonnet.ui/performance.htmlx", L"https://chrome.neonnet.ui/performance.html.evil",
                                L"https://chrome.neonnet.ui/performance.html/x", L"http://chrome.neonnet.ui/performance.html" })
        CHECK(!ShowsOwnPage(Browser::Panel, url));
}

void Toolbar() {
    CHECK(MayCommand(TOOLBAR, L"newtab"));
    CHECK(MayCommand(TOOLBAR, L"perf"));
    CHECK(MayCommand(PANEL, L"perf.clean"));
    CHECK(MayCommand(PANEL, L"perf.hide"));
    // the panel sends its own commands only
    for (const wchar_t* other : { L"newtab", L"exec", L"quit", L"navigate", L"perf", L"perfx", L"" }) CHECK(!MayCommand(PANEL, other));
    CHECK(!MayCommand(PAGE, L"newtab"));
    CHECK(!MayCommand(WEB_TAB, L"newtab"));
    CHECK(!MayCommand(Sender{}, L"newtab"));
    // a UI browser that shows anything but its own page is a stranger
    const Sender evilToolbar = From(Browser::Toolbar, true, L"https://evil.example/");
    const Sender evilPanel = From(Browser::Panel, true, L"https://evil.example/");
    const Sender toolbarFrame = From(Browser::Toolbar, false, L"https://chrome.neonnet.ui/chrome.html");
    const Sender panelFrame = From(Browser::Panel, false, L"https://chrome.neonnet.ui/performance.html");
    for (const wchar_t* command : { L"newtab", L"perf.clean", L"exec", L"" }) {
        CHECK(!MayCommand(evilToolbar, command));
        CHECK(!MayCommand(evilPanel, command));
        CHECK(!MayCommand(toolbarFrame, command));
        CHECK(!MayCommand(panelFrame, command));
    }
    CHECK(!MayCommand(From(Browser::Toolbar, true, L"https://chrome.neonnet.ui/chrome.html.evil"), L"newtab"));
    CHECK(!MayCommand(From(Browser::Toolbar, true, L""), L"newtab"));
    CHECK(MayCommand(From(Browser::Toolbar, true, L"https://chrome.neonnet.ui/chrome.html?x=1#y"), L"newtab"));
    CHECK(!MayReadToolbarData(evilToolbar));
    CHECK(!MayReadToolbarData(toolbarFrame));
    CHECK(!MayReadToolbarData(From(Browser::Toolbar, true, L"")));
    CHECK(MayReadToolbarData(TOOLBAR));
    CHECK(!MayReadToolbarData(PANEL));
    CHECK(!MayReadToolbarData(PAGE));
    CHECK(!MayReadToolbarData(WEB_TAB));
}

void HelperScripts() {
    CHECK(MayUsePasswords(WEB_TAB, false));
    CHECK(MayUsePasswords(From(Browser::Tab, true, L"http://192.168.0.1/"), false));
    CHECK(!MayUsePasswords(WEB_TAB, true));
    CHECK(!MayUsePasswords(From(Browser::Tab, false, L"https://example.com/frame"), false));
    CHECK(!MayUsePasswords(From(Browser::Tab, true, L"file:///C:/page.html"), false));
    CHECK(!MayUsePasswords(From(Browser::Tab, true, L"data:text/html,x"), false));
    CHECK(!MayUsePasswords(From(Browser::Other, true, L"https://example.com/"), false));
    CHECK(!MayUsePasswords(TOOLBAR, false));

    const Sender inner = From(Browser::Tab, false, L"https://player.example/embed");
    for (const wchar_t* kind : { L"audio", L"dirty" }) {
        CHECK(MayReportMedia(WEB_TAB, kind, false));
        CHECK(MayReportMedia(inner, kind, true));
        CHECK(!MayReportMedia(PAGE, kind, true));
    }
    for (const wchar_t* kind : { L"openplayer", L"mediadoc", L"drm", L"media" }) {
        CHECK(MayReportMedia(WEB_TAB, kind, true));
        CHECK(MayReportMedia(inner, kind, true));
        CHECK(!MayReportMedia(WEB_TAB, kind, false));
        CHECK(!MayReportMedia(TOOLBAR, kind, true));
    }
    CHECK(!MayReportMedia(WEB_TAB, L"other", true));
    CHECK(!MayReportMedia(WEB_TAB, L"", true));
}

void ScriptAddresses() {
    CHECK(IsScriptAddress(L"javascript:alert(1)"));
    CHECK(IsScriptAddress(L"JavaScript:alert(1)"));
    CHECK(IsScriptAddress(L" javascript:alert(1)"));          // Chromium trims the front
    CHECK(IsScriptAddress(L"\x01\x1f javascript:alert(1)"));  // control characters too
    CHECK(IsScriptAddress(L"java\tscript:alert(1)"));         // and drops tabs and newlines anywhere
    CHECK(IsScriptAddress(L"jav\r\nascript:alert(1)"));
    CHECK(IsScriptAddress(L"javascript:"));
    CHECK(IsScriptAddress(L"javascript://%0aalert(1)"));     // the "//" does not make it a web address

    CHECK(!IsScriptAddress(L""));
    CHECK(!IsScriptAddress(L"javascript"));
    CHECK(!IsScriptAddress(L"https://example.com/javascript:"));
    CHECK(!IsScriptAddress(L"example.com"));
    CHECK(!IsScriptAddress(L"javascript tutorial"));          // a search, not an address
    CHECK(!IsScriptAddress(L"vbscript:x"));
}

}  // namespace

void RequestsTests() {
    Addresses();
    WhoMayAsk();
    OwnPages();
    ScriptAddresses();
    Toolbar();
    HelperScripts();
}
