// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "requests.h"

namespace requests {
namespace {

constexpr const char* NO_INCOGNITO_BOOKMARKS = "{\"error\":\"incognito\"}";
constexpr const char* NO_INCOGNITO_PROFILES = "{\"error\":\"incognito cannot modify saved profiles\"}";
constexpr const char* NO_INCOGNITO_EXTENSIONS = "{\"error\":\"incognito has no extensions\"}";
constexpr const char* NO_INCOGNITO_SHORTCUTS = "{\"error\":\"incognito cannot modify keybindings\"}";

struct Route {
    const wchar_t* path;                  // after "api/"
    Api api;
    Thread thread;
    const char* incognito = nullptr;      // the answer an incognito window gets instead, null when allowed
};

constexpr Thread NET = Thread::Network, WIN = Thread::Window;

constexpr Route ROUTES[] = {
    { L"history",               Api::History,             NET },
    { L"history/delete",        Api::HistoryDelete,       WIN },
    { L"bookmarks",             Api::Bookmarks,           NET },
    { L"bookmarks/add",         Api::BookmarkAdd,         WIN, NO_INCOGNITO_BOOKMARKS },
    { L"bookmarks/folder",      Api::BookmarkFolder,      WIN, NO_INCOGNITO_BOOKMARKS },
    { L"bookmarks/delete",      Api::BookmarkDelete,      WIN },
    { L"bookmarks/edit",        Api::BookmarkEdit,        WIN },
    { L"bookmarks/export",      Api::BookmarkExport,      NET },
    { L"bookmarks/import",      Api::BookmarkImport,      WIN, NO_INCOGNITO_BOOKMARKS },
    { L"cleardata/run",         Api::ClearDataRun,        WIN },
    { L"cleardata/status",      Api::ClearDataStatus,     NET },
    { L"downloads",             Api::Downloads,           NET },
    { L"downloads/remove",      Api::DownloadRemove,      WIN },
    { L"downloads/clear",       Api::DownloadClear,       WIN },
    { L"downloads/cancel",      Api::DownloadCancel,      WIN },
    { L"downloads/open",        Api::DownloadOpen,        WIN },
    { L"downloads/show",        Api::DownloadShow,        WIN },
    { L"downloads/retry",       Api::DownloadRetry,       WIN },
    { L"downloads/folder",      Api::DownloadFolder,      WIN },
    { L"passwords",             Api::Passwords,           NET },
    { L"passwords/delete",      Api::PasswordDelete,      WIN },
    { L"passwords/never/remove", Api::PasswordNeverRemove, WIN },
    { L"passwords/clear",       Api::PasswordClear,       WIN },
    { L"siteperms",             Api::SitePerms,           NET },
    { L"siteperms/set",         Api::SitePermSet,         WIN },
    { L"siteperms/reset",       Api::SitePermReset,       WIN },
    { L"siteperms/clear",       Api::SitePermClear,       WIN },
    { L"userscripts",           Api::Userscripts,         NET },
    { L"userscripts/save",      Api::UserscriptSave,      WIN },
    { L"userscripts/toggle",    Api::UserscriptToggle,    WIN },
    { L"userscripts/delete",    Api::UserscriptDelete,    WIN },
    { L"chromeext",             Api::ChromeExt,          NET },
    { L"chromeext/open",        Api::ChromeExtOpen,      WIN, NO_INCOGNITO_EXTENSIONS },
    { L"chromeext/store",       Api::ChromeExtStore,     WIN, NO_INCOGNITO_EXTENSIONS },
    { L"chromeext/enable",      Api::ChromeExtEnable,    WIN, NO_INCOGNITO_EXTENSIONS },
    { L"proxy",                 Api::Proxy,               NET },
    { L"proxy/toggle",          Api::ProxyToggle,         WIN },
    { L"proxy/select",          Api::ProxySelect,         WIN },
    { L"proxy/test",            Api::ProxyTest,           NET },   // reads only; the caller waits for the network elsewhere
    { L"proxy/webrtc",          Api::ProxyWebRtc,         WIN },
    { L"proxy/save",            Api::ProxySave,           WIN, NO_INCOGNITO_PROFILES },
    { L"proxy/delete",          Api::ProxyDelete,         WIN, NO_INCOGNITO_PROFILES },
    { L"settings",              Api::Settings,            NET },
    { L"settings/set",          Api::SettingSet,          WIN },
    { L"keybindings",           Api::Keybindings,         NET },
    { L"keybindings/capture",   Api::KeybindingCapture,   WIN },
    { L"keybindings/set",       Api::KeybindingSet,       WIN, NO_INCOGNITO_SHORTCUTS },
    { L"keybindings/reset",     Api::KeybindingReset,     WIN, NO_INCOGNITO_SHORTCUTS },
    { L"newtab",                Api::NewTab,              NET },
    { L"newtab/note",           Api::NewTabNote,          WIN },
    { L"newtab/dials",          Api::NewTabDials,         WIN },
    { L"newtab/reset",          Api::NewTabReset,         WIN },
    { L"engines/save",          Api::EngineSave,          WIN },
    { L"engines/delete",        Api::EngineDelete,        WIN },
};
static_assert(sizeof(ROUTES) / sizeof(ROUTES[0]) == (size_t)Api::Count, "one address for every Api");

bool StartsWith(std::wstring_view text, std::wstring_view start) { return text.substr(0, start.size()) == start; }

// A main frame that shows one of NeonNet's pages: a page in any browser, or the toolbar showing itself.
bool IsNeonNetPage(const Sender& from) {
    if (!from.mainFrame) return false;
    if (StartsWith(from.url, PAGES_ADDRESS)) return true;
    return from.browser == Browser::Toolbar && StartsWith(from.url, TOOLBAR_ADDRESS);
}

}  // namespace

Decision Check(std::wstring_view path, const Sender& from, bool keyMatches, bool incognito) {
    // who asks comes first: a stranger does not learn which addresses exist
    if (!keyMatches || !IsNeonNetPage(from)) return { 403, "" };
    constexpr std::wstring_view PREFIX = L"api/";
    if (StartsWith(path, PREFIX)) {
        const std::wstring_view name = path.substr(PREFIX.size());
        for (const Route& r : ROUTES) {
            if (name != r.path) continue;
            if (incognito && r.incognito) return { 403, r.incognito };
            return { 200, "", r.api, r.thread };
        }
    }
    return { 404, "not found" };
}

bool ShowsOwnPage(Browser browser, std::wstring_view url) {
    std::wstring_view page;
    if (browser == Browser::Toolbar) page = TOOLBAR_PAGE;
    else if (browser == Browser::Panel) page = PANEL_PAGE;
    else return false;
    if (!StartsWith(url, page)) return false;
    url.remove_prefix(page.size());
    return url.empty() || url[0] == L'?' || url[0] == L'#';
}

bool MayCommand(const Sender& from, std::wstring_view command) {
    if (!from.mainFrame || !ShowsOwnPage(from.browser, from.url)) return false;
    return from.browser == Browser::Toolbar || StartsWith(command, L"perf.");
}

bool MayReadToolbarData(const Sender& from) {
    return from.browser == Browser::Toolbar && from.mainFrame && ShowsOwnPage(from.browser, from.url);
}

bool IsScriptAddress(std::wstring_view url) {
    // Chromium trims spaces and control characters from both ends and drops tabs and newlines
    // anywhere. Dropping every one of them is stricter, and no other scheme reads as this one.
    constexpr std::wstring_view SCHEME = L"javascript:";
    size_t matched = 0;
    for (wchar_t c : url) {
        if (c <= L' ') continue;
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
        if (c != SCHEME[matched]) return false;
        if (++matched == SCHEME.size()) return true;
    }
    return false;
}

bool MayUsePasswords(const Sender& from, bool incognito) {
    return !incognito && from.browser == Browser::Tab && from.mainFrame &&
           (StartsWith(from.url, L"http://") || StartsWith(from.url, L"https://"));
}

bool MayReportMedia(const Sender& from, std::wstring_view kind, bool shownTab) {
    if (from.browser != Browser::Tab) return false;
    if (kind == L"audio" || kind == L"dirty") return true;
    return shownTab && (kind == L"openplayer" || kind == L"mediadoc" || kind == L"drm" || kind == L"media");
}

}  // namespace requests
