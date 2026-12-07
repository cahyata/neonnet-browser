// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// NeonNet - synthwave / cyber-HUD themed browser for Windows.
//
// Built as NeonNet.dll and started by CEF's sandbox bootstrap (bootstrap.exe
// renamed to NeonNet.exe), which calls RunWinMain below for the browser process
// and every sub-process (renderer, GPU, ...). Chromium ships inside the app
// folder, so nothing depends on Edge or the WebView2 runtime.
//
// Layout: the window frame and status bar are painted with GDI; the chrome UI
// (tabs, address bar) is a CEF browser showing ui/chrome.html; each tab is a
// CEF browser created as a child window below it.

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#include <windows.h>
#include <winioctl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <unordered_set>
#include <mutex>
#include <thread>
#include <wincrypt.h>
#include <bcrypt.h>
#pragma comment(lib, "crypt32.lib")
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_command_line.h"
#include "include/cef_devtools_message_observer.h"
#include "include/cef_parser.h"
#include "include/cef_preference.h"
#include "include/cef_registration.h"
#include "include/cef_sandbox_win.h"
#include "include/cef_scheme.h"
#include "include/cef_urlrequest.h"
#include "include/cef_v8.h"
#include "resource.h"
#include "renderer.h"
#include "actions.h"
#include "asks.h"
#include "browserkinds.h"
#include "api.h"
#include "json.h"
#include "files.h"
#include "listtext.h"
#include "geometry.h"
#include "overlay.h"
#include "engines.h"
#include "newtab.h"
#include "permissions.h"
#include "passwords.h"
#include "pwcapture.h"
#include "proxies.h"
#include "proxyconn.h"
#include "secrets.h"
#include "presets.h"
#include "settings.h"
#include "tokens.h"
#include "sites.h"
#include "webrules.h"
#include "commands.h"
#include "chromestate.h"
#include "profileprefs.h"
#include "straywin.h"
#include "settingspage.h"
#include "dock.h"
#include "dockicons.h"
#include "tabs.h"
#include "toolbarcmd.h"
#include "uipages.h"
#include "sleep.h"
#include "clearing.h"
#include "ctxmenu.h"
#include "reactions.h"
#include "pageeffects.h"
#include "popups.h"
#include "session.h"
#include "sessionfiles.h"
#include "requests.h"
#include "downloads.h"
#include "dljobs.h"
#include "extdl.h"
#include "extlist.h"
#include "extscan.h"
#include "extctl.h"
#include "extpopup.h"
#include "fastdl.h"
#include "updater.h"
#include "updfetch.h"
#include "updstate.h"
#include "updwin.h"
#include "uninstall.h"
#include "store.h"
#include "perf.h"
#include "perfpanel.h"
#include "crash.h"
#include "crashreport.h"
#include "userscripts.h"
#include "winui.h"
#include "browserreg.h"
#include "launchargs.h"
#include <windowsx.h>   // after CEF headers: its macros (GetFirstChild...) clash with cef_dom.h

// ---------------------------------------------------------------------------
// Constants

static const int BORDER_DIP = 5;
static const int CUT_DIP = 16;

// Colours come from design/tokens.json (generated into tokens.h), the same source as ui/tokens.css.
static const COLORREF C_PINK = tok::kPalette[tok::Dark].accent_primary;
static const COLORREF C_CYAN = tok::kPalette[tok::Dark].accent_secondary;
// COLORREF is 0x00BBGGRR, Chromium's colour is 0xAARRGGBB.
static cef_color_t ToCef(COLORREF c) { return 0xFF000000u | (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c); }

static const wchar_t* UI_HOST = requests::PAGES_ADDRESS;
static const wchar_t* NEWTAB = L"https://neonnet.ui/newtab.html";
// The toolbar lives on its own host: Chromium keeps zoom per host, so on neonnet.ui it would
// shrink or grow whenever the user zooms the new tab, history or downloads page.
static const wchar_t* CHROME_UI_HOST = requests::TOOLBAR_ADDRESS;
static const wchar_t* CHROME_UI = requests::TOOLBAR_PAGE;
// The performance panel: a second UI browser docked to the right of the page. Like the toolbar it
// lives on the chrome.neonnet.ui host (own zoom, and allowed to send commands).
static const wchar_t* PANEL_UI = requests::PANEL_PAGE;
struct DockAppDef { const wchar_t* label; const wchar_t* url; };
static const DockAppDef DOCK_APPS[3] = {
    { L"WA", L"https://web.whatsapp.com/" },
    { L"IG", L"https://www.instagram.com/" },
    { L"DC", L"https://discord.com/app" },
};
static const wchar_t* HISTORY_PAGE = L"https://neonnet.ui/history.html";
static const wchar_t* BOOKMARKS_PAGE = L"https://neonnet.ui/bookmarks.html";
static const wchar_t* DOWNLOADS_PAGE = L"https://neonnet.ui/downloads.html";
static const wchar_t* PASSWORDS_PAGE = L"https://neonnet.ui/passwords.html";
static const wchar_t* SETTINGS_PAGE =L"https://neonnet.ui/settings.html";
static const wchar_t* EXTENSIONS_PAGE = L"https://neonnet.ui/extensions.html";

static const UINT WM_APP_CMD = WM_APP + 1;      // lParam = new std::wstring (chrome UI command)
static const UINT WM_APP_OPEN = WM_APP + 2;     // lParam = new std::wstring (url from a 2nd instance)
static const UINT WM_APP_UPDATE = WM_APP + 3;   // lParam = new updwin::Msg (from the updater thread)
static const UINT WM_APP_API = WM_APP + 4;      // lParam = new std::function<void()>: an /api request to answer on this thread (WindowResource)
static const UINT WM_APP_FINISH = WM_APP + 5;   // all browsers closed: destroy the window (posted, not called from OnBeforeClose)
static const UINT WM_APP_DOWNLOAD = WM_APP + 6; // wParam = DlAction, lParam = download id (from the downloads page)
static const UINT WM_APP_MEDIA = WM_APP + 8;    // lParam = new MediaAsk (a video NeonNet cannot play was opened)
static const UINT WM_APP_CTXMENU = WM_APP + 9;  // lParam = new CtxMenu (a right-click menu to show in the NeonNet theme)
static const UINT WM_APP_DIALOG = WM_APP + 12;      // lParam = new DlgReq (a page dialog, permission prompt or sign-in to show in the NeonNet theme)
static const UINT WM_APP_DEVOPEN = WM_APP + 13;     // wParam = tab id: open its developer tools again (after a change of their position)
static const UINT WM_APP_CLEARSITES = WM_APP + 11;  // lParam = new CookieVisit (cookies are done, site data is next)
static const UINT WM_APP_PROXY = WM_APP + 14;       // apply proxy & WebRTC prefs after /api/proxy/* changes
static const UINT WM_APP_ANIM = WM_APP + 17;      // a screen refresh passed while the dock or the panel slides open
static const UINT WM_APP_FASTDL = WM_APP + 16;      // fast multi-connection download progress, completion or save prompt
static const UINT WM_APP_CRASHREPORT = WM_APP + 18; // check crash.pending after startup and offer to report
static const UINT WM_APP_PERF = WM_APP + 19;        // lParam = new std::function<void()>: a performance sample is ready (from its thread)

static const UINT_PTR TIMER_CLOCK = 1, TIMER_ZOOM = 2, TIMER_UPDATE = 3, TIMER_NOTICE = 4, TIMER_SAVE = 5,
                      TIMER_ALERT = 6, TIMER_TEMP = 7, TIMER_PERF = 8, TIMER_TRIM = 9, TIMER_AUDIO = 10,
                      TIMER_SESSION = 11, TIMER_NET = 12, TIMER_EXTCTL = 13;

enum DlAction { DLA_CANCEL = 1, DLA_OPEN, DLA_SHOW, DLA_RETRY, DLA_ROOT_FOLDER };

enum { MENU_OPEN_LINK_TAB = MENU_ID_USER_FIRST, MENU_OPEN_LINK_OTHER_PANE, MENU_INSPECT, MENU_OPEN_PLAYER,
       MENU_VIEW_SOURCE, MENU_OPEN_IMAGE_TAB, MENU_OPEN_LINK_INCOGNITO, MENU_SEARCH_SELECTION, MENU_COPY_CLEAN_LINK };

// A tab's page and everything about it. Its id, its workspace and whether it is pinned are the
// strip's to say (tabs::Entry, see tabs.h).
struct Tab : tabs::Entry {
    CefRefPtr<CefBrowser> browser;
    CefRefPtr<CefBrowser> dev;   // its developer tools (null = closed)
    int devDock = 0;             // where they are: 0 bottom, 1 right, 2 left, 3 own window
    bool devReopen = false;      // being closed only to open again at another kind of place (window <-> docked)
    RECT devHole{};              // docked tools: where they leave room for the page, in pixels from the page area's corner
    bool devHoleSet = false;     // ... once they have said so
    bool webOpened = false;      // a window that a web page opened
    std::wstring title = L"NEW TAB";
    std::wstring url;
    std::wstring errorUrl;
    bool loading = true;
    bool canBack = false, canFwd = false;
    bool errorPending = false;
    long long histId = 0;   // history entry of the page shown
    // performance panel
    DWORD pid = 0;                 // renderer process of the page (reported by the renderer itself)
    bool discarded = false;        // unloaded to free memory: no browser until the tab is selected again
    bool discarding = false;       // CloseBrowser() called by UnloadTab(): the tab itself stays
    unsigned long long memBytes = 0;
    double cpu = 0;
    ULONGLONG lastActive = 0;      // GetTickCount64() when it was last the selected tab
    bool muted = false;            // audio muted by the user (kept when the tab sleeps and wakes)
    ULONGLONG audioUntil = 0;      // the page said it is playing sound: audible until this tick (see MEDIA_HOOK_JS in renderer.cpp)
    bool audible = false;          // as last shown to the UI
    bool dirty = false;            // a text field on the page holds text the user typed: do not unload it
    bool netEnabled = false;       // DevTools Network.enable sent to this browser
    int netLimitKB = -1;           // download cap currently applied in KB/s (-1 = unlimited)
    pwcapture::Pending pw;   // a login just sent, until the page says whether it worked
    webrules::HttpsUpgrade upgrade;   // HTTPS-only mode: the https address being tried instead of an http one
    std::wstring icon;             // address of the page's favicon (http/https), shown in the tab strip
    bool readerMode = false;       // reader mode overlay active on this tab
};

struct ClosedTab { std::wstring url; int index; bool pinned = false; int wsId = 1; };

// Something Chromium would ask the user in a window of its own: a page's alert, confirm or prompt,
// the "leave this site?" question, or a permission prompt (camera, location ...). The
// browser callback hands over one of these; it is shown in the NeonNet theme later, from the
// window procedure (never inside the callback), and the callback is answered afterwards.
// The address of the page in a tab: the top frame, whichever frame asks.
static std::wstring TopUrlOf(CefRefPtr<CefBrowser> b) {
    CefRefPtr<CefFrame> f = b ? b->GetMainFrame() : nullptr;
    return f ? f->GetURL().ToWString() : std::wstring();
}

struct DlgReq {
    asks::Kind kind = asks::Kind::Alert;   // which dialog, and the rules for its answer (asks.h)
    int tabId = 0;
    std::wstring origin, message, defText, secret;   // secret: the password to save (PWSAVE), wiped after use
    std::wstring topUrl;   // Perm/Media: the address of the page that holds the frame asking (its origin may differ from `origin`)
    bool isReload = false;
    uint32_t perms = 0;
    CefRefPtr<CefJSDialogCallback> js;
    CefRefPtr<CefPermissionPromptCallback> perm;
    CefRefPtr<CefMediaAccessCallback> media;
};

struct App {
    // What the user can choose is not here: the settings module owns it (settings.h).
    HMODULE hmod = nullptr;   // NeonNet.dll (resources live here)
    HWND hwnd = nullptr;
    UINT dpi = 96;
    HFONT font = nullptr;
    CefRefPtr<CefBrowser> chrome;
    // performance panel
    CefRefPtr<CefBrowser> panel;
    bool panelOpen = false, creatingPanel = false, panelReady = false;
    // the panel and the dock slide open: the share of their width they have, and when that started (0 = not sliding)
    double panelShown = 1.0, dockShown = 1.0;
    ULONGLONG panelAnimAt = 0, dockAnimAt = 0;
    // the popup of one extension, shown under the toolbar (see extpopup.h)
    CefRefPtr<CefBrowser> extPopup;
    bool creatingExtPopup = false;
    bool openingExtPopup = false;   // the panel is being set up: focus moving to the page is part of that, not a click outside
    extpopup::Session extSession;
    // the hidden chrome://extensions browser that turns extensions on and off (see extctl.h)
    CefRefPtr<CefBrowser> extCtl;
    bool creatingExtCtl = false;
    CefRefPtr<CefRegistration> extCtlReg;
    extctl::Switcher extSwitch;   // the switches waiting for the page, and those waiting for an answer
    CefRefPtr<CefBrowser> dockBrowsers[3];
    browserkinds::Registry kinds;   // which browser is the toolbar, the panel, an extension page or a dock app; any other is a tab
    DWORD dockPids[3]{};
    DWORD chromePid = 0, panelPid = 0;
    dock::State dockState;
    int dockCreating = -1;
    HWND waHeader = nullptr, waGrip = nullptr;
    HWND scrim = nullptr;           // the dark layer under the toolbar window while the command palette is open
    bool scrimOn = false;
    BYTE scrimAlpha = 0, scrimFrom = 0, scrimTarget = 0;
    ULONGLONG scrimStart = 0;
    UINT scrimDur = 0;
    perf::Snapshot perfSnap;
    unsigned long long perfTotal = 0, perfBrowser = 0;   // bytes: all processes, the browser process alone
    double perfCpu = 0;
    int sleepBlocked = 0;          // background tabs the RAM limiter would have slept but must not (audio, typing, kept awake)
    int autoUnloaded = 0;          // tabs unloaded by the RAM limiter since NeonNet started
    ULONGLONG lastLimitAct = 0;
    int lastTrimCount = 0;
    tabs::Strip strip;   // the tabs, workspaces and split view; every tab in it is a Tab
    std::deque<int> pendingPopups;  // tab ids waiting for their popup browser
    int creatingTab = 0;            // tab id while CreateBrowserSync runs
    bool creatingChrome = false;
    double splitRatio = 0.5;        // split view: the left (or top) pane's share of the content size
    bool splitStacked = false;      // split view: true = top/bottom, false = side by side
    int prevTabId = 0;              // the tab that was active before the active one
    bool splitDragging = false;
    bool splitHover = false;
    int splitHoverBtn = -1;
    HWND splitDim = nullptr, splitActiveBar = nullptr, splitDiv = nullptr, splitDropPreview = nullptr, splitPill = nullptr, splitTip = nullptr;
    HWND dragGhost = nullptr;          // the card that follows a tab dragged out of the strip
    bool dragGhostShown = false;
    HDC dragGhostMem = nullptr;        // its pixels: painted once per look, moved on every splitdrag
    HBITMAP dragGhostBmp = nullptr;
    HGDIOBJ dragGhostOld = nullptr;
    std::wstring dragGhostKey;         // what the pixels show (title, size, colours)
    geometry::SplitDropSide splitDropSide = geometry::SplitDropSide::None;
    overlay::Cover chromeOverlay;   // what the toolbar covers over the page: the side strip's reach and the dropdown (overlay.h)
    bool fsUser = false, fsElement = false, fullscreen = false;
    WINDOWPLACEMENT fsPrev{ sizeof(WINDOWPLACEMENT) };
    std::wstring hoverText;
    std::wstring alert;   // urgent status bar message (unsupported video / DRM), shown above everything else
    std::wstring startUrl;
    double netDown = 0, netUp = 0;    // bytes per second, last second
    ULONGLONG netTick = 0;
    std::map<DWORD, std::pair<DWORD, DWORD>> netPrev;   // per adapter: last in and out byte counters
    std::atomic<int> blockedCount{ 0 };    // requests blocked since NeonNet started
    std::atomic<int> strippedCount{ 0 };   // tracking URL parameters stripped since NeonNet started
    std::set<std::wstring> certAllow;  // host:port the user chose to open despite a certificate error, until NeonNet closes
    std::set<std::wstring> httpAllow;  // hosts the user chose to open over plain http (HTTPS-only mode), until NeonNet closes
    std::set<std::wstring> warned;     // what NeonNet itself showed a warning for ("cert|host:port", "http|host"): only these can be proceeded
    asks::Serial<std::unique_ptr<DlgReq>> dlgQueue;   // dialogs in order, one on screen at a time (asks.h)
    bool sessionPending = false;      // a write of the open tabs to session.txt is scheduled
    std::string lastStateJson;
    std::wstring cachedBmBarJson;
    bool bmBarDirty = true, lastZoomed = false;
    int rgnW = -1, rgnH = -1; bool rgnSimple = false;
    bool closing = false;
    // Incognito window (own process, started with --neonnet-incognito): in-memory browser
    // profile, no history, no saved window placement, no updates. Set once before CEF starts.
    bool incognito = false;
    CefRefPtr<CefRequestContext> reqCtx;   // incognito: the in-memory context every tab uses (null = normal profile)
    int devtools = 0;
    std::wstring notice;   // the status bar notice
    // auto update (its state is in upd, see updstate.h)
    updstate::Machine upd{ APP_VERSION };
    bool updRelaunch = false;
    std::string updSha;   // the SHA-256 the downloaded installer was verified against
    std::atomic<bool> updCancel{ false };
    HANDLE updThread = nullptr;
    // find in page
    bool findOpen = false, findCase = false;
    std::wstring findText;
    // recently closed tabs, newest last
    std::vector<ClosedTab> closed;
};
static App g;
using Setting = settings::Id;
using Cmd = commands::Id;
using sites::HostPortKey;
using sites::OriginOf;
using sites::SiteOf;
using sites::SplitUrl;
using winui::MenuItem;
using winui::DlgState;
using winui::DlgField;

// One of NeonNet's own pages, however the address is written. Web pages may not open them.
static bool IsOwnPageAddress(const std::wstring& url) {
    const std::wstring host = sites::HostOf(url);
    return host == L"neonnet.ui" || host == L"chrome.neonnet.ui";
}
static bool On(Setting id) { return settings::Flag(id); }
static bool Indonesian() { return settings::Text(Setting::Lang) == L"id"; }
static std::mutex g_updMu;
static updstate::Snapshot g_updSnap;   // g.upd as the IO thread may read it, copied by ApplyUpdate()
static std::atomic<DWORD> g_accentCol{ C_PINK };
static std::atomic<DWORD> g_cyanCol{ C_CYAN };
static bool g_kbCapturing = false;   // the settings page is recording a shortcut
// WCAG relative luminance of an 8-bit sRGB colour.
static double RelLuminance(double r, double g2, double b) {
    auto lin = [](double v) { v /= 255.0; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(r) + 0.7152 * lin(g2) + 0.0722 * lin(b);
}
// An accent used as text in light mode must reach 4.5:1 on every light surface it can sit on. The
// darkest of them is the active tab / sidebar link (#e4def4), so measuring against it covers the
// page (#f4f2fa), the cards (#ffffff) and the hover rows (#eae5f7) too. The colour is scaled
// towards black until it passes, which keeps its hue.
static COLORREF DarkenForLight(COLORREF c) {
    const double surf = RelLuminance(0xe4, 0xde, 0xf4);
    double r = GetRValue(c), gr = GetGValue(c), b = GetBValue(c);
    for (int step = 0; step <= 90; step++) {
        double k = 1.0 - step * 0.01;
        BYTE rr = (BYTE)(r * k), gg = (BYTE)(gr * k), bb = (BYTE)(b * k);
        if ((surf + 0.05) / (RelLuminance(rr, gg, bb) + 0.05) >= 4.5) return RGB(rr, gg, bb);
    }
    return RGB((BYTE)(r * 0.1), (BYTE)(gr * 0.1), (BYTE)(b * 0.1));
}
static std::wstring HexOfCol(COLORREF c) {
    wchar_t buf[16];
    swprintf_s(buf, L"#%02x%02x%02x", GetRValue(c), GetGValue(c), GetBValue(c));
    return buf;
}
// The palette of the theme in use: dark or light, each with a high-contrast variant.
static const tok::Palette& Pal() {
    bool light = On(Setting::LightMode);
    if (On(Setting::HighContrast)) return tok::kPalette[light ? tok::ContrastLight : tok::ContrastDark];
    return tok::kPalette[light ? tok::Light : tok::Dark];
}
static COLORREF BgCol() { return Pal().surface; }
static cef_color_t CefBgCol() { return ToCef(Pal().surface); }
static COLORREF MenuBgCol() { return Pal().surface_inset; }
static COLORREF TextCol() { return Pal().text; }
static COLORREF MutedCol() { return Pal().text_muted; }
static COLORREF DimCol() { return Pal().text_disabled; }
static COLORREF YellowCol() { return Pal().highlight; }
static COLORREF GreenCol() { return Pal().success; }
static COLORREF SepCol() { return Pal().divider; }
// The user can pick the two accents; they are darkened in the light theme so text stays readable.
static COLORREF Accent() {
    if (g.incognito) return GreenCol();
    if (On(Setting::HighContrast)) return Pal().accent_primary;
    COLORREF c = (COLORREF)g_accentCol.load();
    return On(Setting::LightMode) ? DarkenForLight(c) : c;
}
static COLORREF SecondaryAccent() {
    if (On(Setting::HighContrast)) return Pal().accent_secondary;
    COLORREF c = (COLORREF)g_cyanCol.load();
    return On(Setting::LightMode) ? DarkenForLight(c) : c;
}

static std::wstring ResolveDohTemplate(const std::wstring& provider, const std::wstring& custom) {
    if (provider == L"custom") return custom;
    for (int i = 0; i < DOH_PROVIDER_COUNT; i++) {
        if (provider == DOH_PROVIDERS[i].id) return DOH_PROVIDERS[i].tmpl;
    }
    return DOH_PROVIDERS[0].tmpl;
}

static void ApplyDohPrefs() {
    CefRefPtr<CefPreferenceManager> pm = CefPreferenceManager::GetGlobalPreferenceManager();
    if (!pm) return;
    std::wstring mode = settings::Text(Setting::DohMode);
    if (mode != L"off" && mode != L"automatic" && mode != L"secure") mode = L"automatic";
    std::wstring tmpl = (mode == L"secure") ? ResolveDohTemplate(settings::Text(Setting::DohProvider), settings::Text(Setting::DohCustom)) : L"";
    if (mode == L"secure" && tmpl.empty()) mode = L"automatic";
    CefRefPtr<CefValue> mv = CefValue::Create();
    mv->SetString(mode);
    CefRefPtr<CefValue> tv = CefValue::Create();
    tv->SetString(tmpl);
    CefString err;
    pm->SetPreference("dns_over_https.mode", mv, err);
    pm->SetPreference("dns_over_https.templates", tv, err);
}

// ---------------------------------------------------------------------------
// Helpers

static int S(int dip) { return MulDiv(dip, (int)g.dpi, 96); }

static std::wstring JsonStr(const std::wstring& s) {
    std::wstring o = L"\"";
    for (wchar_t c : s) {
        switch (c) {
        case L'"': o += L"\\\""; break;
        case L'\\': o += L"\\\\"; break;
        case L'\n': o += L"\\n"; break;
        case L'\r': o += L"\\r"; break;
        case L'\t': o += L"\\t"; break;
        case 0x2028: o += L"\\u2028"; break;
        case 0x2029: o += L"\\u2029"; break;
        default:
            if (c < 0x20) { wchar_t b[8]; swprintf_s(b, L"\\u%04x", c); o += b; }
            else o += c;
        }
    }
    return o + L"\"";
}


static std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

static std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p;
    CoTaskMemFree(p);
    return r;
}

static DWORD RegGetDword(const wchar_t* name, DWORD def) {
    DWORD v = def, sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, name, RRF_RT_REG_DWORD, nullptr, &v, &sz) != ERROR_SUCCESS) return def;
    return v;
}

static void RegSetBin(const wchar_t* name, DWORD type, const void* data, DWORD size) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, type, (const BYTE*)data, size);
        RegCloseKey(k);
    }
}

static std::wstring DownloadBaseDir(bool create = false);
static std::wstring DownloadCategoryDir(const std::wstring& name, const std::wstring& mime, bool create = true);
static std::wstring DownloadTarget(std::wstring name, const std::wstring& mime = L"");   // below, next to ApplySetting
static void ShowAlert(const std::wstring& text);
static void LaunchIncognito(const std::wstring& url);
static void ApplyBackgroundLimit();   // performance panel, below
static void ApplyNetworkLimit();
static void PushPerf();
static std::wstring KeptName(Tab* t);
static clearing::Run& ClearRun();   // "clear browsing data", below

// A video NeonNet cannot play. `callback` is set when Chromium already started a download for it;
// otherwise the video was opened as a page and `browser` starts the download after the answer.
struct MediaAsk {
    std::unique_ptr<dljobs::BeforeCallback> callback;
    unsigned id = 0;
    std::wstring url, name, mime;
    CefRefPtr<CefBrowser> browser;
    std::wstring from;       // the host of a file that is not from the page's own site, named in the question
    bool forPlayer = false;  // a failed video the page asked to play: Yes makes the temporary copy, No saves it
};

static dljobs::Jobs& DlJobs();

// History and bookmarks are written to disk shortly after they change.
static void ScheduleSave() { if (g.hwnd) SetTimer(g.hwnd, TIMER_SAVE, 2000, nullptr); }

// The open tabs are written to session.txt a few seconds after they change (not on every change,
// and not again while the timer is already running), so a crash loses at most a few seconds.
static void ScheduleSession() {
    if (!g.hwnd || g.closing || g.incognito || g.sessionPending) return;
    g.sessionPending = true;
    SetTimer(g.hwnd, TIMER_SESSION, 3000, nullptr);
}

static Tab* FindTab(int id) { return static_cast<Tab*>(g.strip.Find(id)); }
// The strip's tabs as NeonNet's own: all of them, or those of one workspace.
static std::vector<Tab*> AsTabs(const std::vector<tabs::Entry*>& entries) {
    std::vector<Tab*> v;
    for (tabs::Entry* e : entries) v.push_back(static_cast<Tab*>(e));
    return v;
}
static std::vector<Tab*> AllTabs() { return AsTabs(g.strip.All()); }
static Tab* TabOf(CefRefPtr<CefBrowser> b) {
    if (!b) return nullptr;
    int bid = b->GetIdentifier();
    for (Tab* t : AllTabs()) if (t->browser && t->browser->GetIdentifier() == bid) return t;
    return nullptr;
}
static std::mutex g_extEnabledMu;
static std::map<std::wstring, bool> g_extEnabled;   // extension id -> enabled, guarded by g_extEnabledMu
static bool IsExtCtl(CefRefPtr<CefBrowser> b) { return b && g.kinds.Is(browserkinds::Kind::ExtCtl, b->GetIdentifier()); }
static void SetExtensionEnabled(const std::wstring& id, bool on);
static bool IsChrome(CefRefPtr<CefBrowser> b) { return b && g.kinds.Is(browserkinds::Kind::Toolbar, b->GetIdentifier()); }
static bool IsPanel(CefRefPtr<CefBrowser> b) { return b && g.kinds.Is(browserkinds::Kind::Panel, b->GetIdentifier()); }
static bool IsExtPopup(CefRefPtr<CefBrowser> b) { return b && g.kinds.Is(browserkinds::Kind::ExtPopup, b->GetIdentifier()); }
static void ExtPopupEvent(extpopup::Event e);
static extpopup::Rect ExtBounds();
static void RunExtPopupPlan(const extpopup::Plan& p, const std::wstring& url);
// The sender of a message as the browser process knows it (see requests.h). Safe on any thread. A tab is
// reported as Other, because only the window thread knows the tabs: see PageSender().
static requests::Sender SenderOf(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame) {
    requests::Sender from;
    if (!browser) return from;
    if (IsChrome(browser)) from.browser = requests::Browser::Toolbar;
    else if (IsPanel(browser)) from.browser = requests::Browser::Panel;
    if (frame) { from.mainFrame = frame->IsMain(); from.url = frame->GetURL().ToWString(); }
    return from;
}
// The same for a message from a page, on the window thread.
static requests::Sender PageSender(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame) {
    requests::Sender from = SenderOf(browser, frame);
    if (TabOf(browser)) from.browser = requests::Browser::Tab;
    return from;
}
static int DockIndexOf(CefRefPtr<CefBrowser> b) {
    if (!b) return -1;
    int slot = -1;
    return g.kinds.Of(b->GetIdentifier(), &slot) == browserkinds::Kind::Dock ? slot : -1;
}
static bool IsWaPanel(CefRefPtr<CefBrowser> b) { return DockIndexOf(b) >= 0; }
static bool IsUiBrowser(CefRefPtr<CefBrowser> b) { return IsChrome(b) || IsPanel(b); }   // NeonNet's own UI, never a page
static Tab* Active() { return FindTab(g.strip.Active()); }
static bool CanReaderUrl(const std::wstring& u) {
    if (u.empty()) return false;
    if (u.rfind(UI_HOST, 0) == 0 || u.rfind(CHROME_UI_HOST, 0) == 0) return false;
    return u.rfind(L"http://", 0) == 0 || u.rfind(L"https://", 0) == 0 || u.rfind(L"file://", 0) == 0;
}

static bool LoadUi(int id, std::string& out) {
    HRSRC r = FindResourceW(g.hmod, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL h = r ? LoadResource(g.hmod, r) : nullptr;
    const char* p = h ? (const char*)LockResource(h) : nullptr;
    if (!p) return false;
    out.assign(p, SizeofResource(g.hmod, r));
    return true;
}

// ---------------------------------------------------------------------------
// Geometry

// The rules are in geometry.cpp; here they only read `g` and the settings, and turn the answer
// into the RECTs the Win32 calls take.
static geometry::Inputs GeometryInputs() {
    RECT rc; GetClientRect(g.hwnd, &rc);
    geometry::Inputs in;
    in.clientWidth = rc.right;
    in.clientHeight = rc.bottom;
    in.dpi = g.dpi;
    in.zoomed = IsZoomed(g.hwnd) != FALSE;
    in.fullscreen = g.fullscreen;
    in.bookmarksBar = On(Setting::BookmarksBar);
    in.findOpen = g.findOpen;
    in.sideTabs = settings::Text(Setting::TabLayout) == L"side";
    in.sideTabsCollapsed = On(Setting::SideTabsCollapsed) || On(Setting::SideTabsHover);
    in.sideTabsWidthDip = settings::Number(Setting::SideTabsWidth);
    in.panelOpen = g.panelOpen;
    in.dockOpen = g.dockState.open;
    in.dockWidthDip = g.dockState.widthDip;
    in.panelShown = g.panelShown;
    in.dockShown = g.dockShown;
    in.split = g.strip.SplitView() ? true : false;
    in.splitStacked = g.splitStacked;
    in.splitRatio = g.splitRatio;
    return in;
}
static geometry::Frames Frames() { return geometry::Compute(GeometryInputs()); }
static RECT AsRect(const geometry::Rect& r) { return {r.left, r.top, r.right, r.bottom}; }

static int Frame() { return Frames().frame; }
static RECT ChromeRect() { return AsRect(Frames().chrome); }
static RECT ChromeHostRect() { return AsRect(Frames().chromeHost); }
static RECT StatusRect() { return AsRect(Frames().status); }
static RECT SideTabsRect() { return AsRect(Frames().sideTabs); }
static RECT WaRect() { return AsRect(Frames().wa); }
static RECT WaHeaderRect() { return AsRect(Frames().waHeader); }
static RECT WaGripRect() { return AsRect(Frames().waGrip); }
static RECT WaBrowserRect() { return AsRect(Frames().waBrowser); }
static RECT ContentRect() { return AsRect(Frames().content); }
static RECT PanelRect() { return AsRect(Frames().panel); }
static void SplitRects(const RECT& content, RECT& leftOut, RECT& rightOut, RECT& divOut) {
    // Every caller passes ContentRect(), which is the rect Compute() splits as well.
    (void)content;
    const geometry::Frames f = Frames();
    leftOut = AsRect(f.leftPane);
    rightOut = AsRect(f.rightPane);
    divOut = AsRect(f.divider);
}

static void UpdateRegion() {
    bool simple = IsZoomed(g.hwnd) || g.fullscreen || IsIconic(g.hwnd);
    if (simple) {
        if (!g.rgnSimple) { SetWindowRgn(g.hwnd, nullptr, TRUE); g.rgnSimple = true; g.rgnW = g.rgnH = -1; }
        return;
    }
    RECT wr; GetWindowRect(g.hwnd, &wr);
    int w = wr.right - wr.left, h = wr.bottom - wr.top, c = S(CUT_DIP);
    if (!g.rgnSimple && w == g.rgnW && h == g.rgnH) return;
    g.rgnSimple = false; g.rgnW = w; g.rgnH = h;
    POINT pts[6] = { {0, 0}, {w - c, 0}, {w, c}, {w, h}, {c, h}, {0, h - c} };
    SetWindowRgn(g.hwnd, CreatePolygonRgn(pts, 6, WINDING), TRUE);
}

static HBRUSH BgBrush() {
    static HBRUSH br = nullptr;
    static COLORREF lastCol = 0;
    COLORREF cur = BgCol();
    if (!br || cur != lastCol) {
        if (br) DeleteObject(br);
        br = CreateSolidBrush(cur);
        lastCol = cur;
    }
    return br;
}

static LRESULT CALLBACK DarkChildProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC orig = (WNDPROC)GetPropW(hwnd, L"NN_OrigProc");
    if (msg == WM_ERASEBKGND) {
        HDC hdc = (HDC)wp;
        RECT rc;
        if (hdc && GetClipBox(hdc, &rc) != ERROR) FillRect(hdc, &rc, BgBrush());
        else if (hdc) { GetClientRect(hwnd, &rc); FillRect(hdc, &rc, BgBrush()); }
        return 1;
    }
    if (msg == WM_NCDESTROY) {
        RemovePropW(hwnd, L"NN_OrigProc");
        return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : 0;
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

static void DarkenHwnd(HWND h) {
    if (!h) return;
    DWORD pid = 0;
    DWORD tid = GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return;
    if ((HBRUSH)GetClassLongPtrW(h, GCLP_HBRBACKGROUND) != BgBrush()) {
        SetClassLongPtrW(h, GCLP_HBRBACKGROUND, (LONG_PTR)BgBrush());
    }
    if (tid == GetCurrentThreadId() && !GetPropW(h, L"NN_OrigProc")) {
        WNDPROC cur = (WNDPROC)GetWindowLongPtrW(h, GWLP_WNDPROC);
        if (cur && cur != DarkChildProc) {
            SetPropW(h, L"NN_OrigProc", (HANDLE)cur);
            SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)DarkChildProc);
        }
    }
}

static BOOL CALLBACK DarkenEnumProc(HWND h, LPARAM) {
    DarkenHwnd(h);
    return TRUE;
}

static void DarkenBrowserWindow(HWND root) {
    if (!root) return;
    DarkenHwnd(root);
    EnumChildWindows(root, DarkenEnumProc, 0);
}

static void ScrimSync();   // the dimming behind the command palette, below with RunInChrome

static void UpdateChromeRegion() {
    if (!g.chrome || g.fullscreen) return;
    HWND cw = g.chrome->GetHost()->GetWindowHandle();
    if (!cw) return;
    DarkenBrowserWindow(cw);
    // The region is the union of the shapes the overlay computes (overlay.h): the chrome row, the
    // side strip when shown, and the dropdown with its cut corners left out, so the toolbar's own
    // background does not show there as a square.
    RECT r = ChromeHostRect(), nav = ChromeRect();
    const RECT side = SideTabsRect();
    overlay::Frame f;
    f.width = r.right - r.left;
    f.height = r.bottom - r.top;
    f.chromeH = nav.bottom - nav.top;
    f.sideW = std::max(0, (int)(side.right - side.left));
    f.sideBottom = (int)(side.bottom - r.top);
    const geometry::Rect fnd = Frames().find;
    f.findLeft = fnd.left - r.left; f.findRight = fnd.right - r.left;
    f.findTop = fnd.top - r.top; f.findBottom = fnd.bottom - r.top;
    f.dpi = (int)g.dpi;
    const overlay::Region reg = overlay::Compute(g.chromeOverlay, f);
    if (!reg.apply) return;
    if (reg.raise) SetWindowPos(cw, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    HRGN rgn = nullptr;
    for (const overlay::Shape& s : reg.shapes) {
        HRGN part;
        if (s.cut > 0) {
            const std::vector<overlay::Point> corners = s.Corners();
            POINT pts[6];
            for (size_t i = 0; i < corners.size() && i < 6; i++) pts[i] = POINT{ corners[i].x, corners[i].y };
            part = CreatePolygonRgn(pts, 6, WINDING);
        } else {
            part = CreateRectRgn(s.box.left, s.box.top, s.box.right, s.box.bottom);
        }
        if (rgn) {
            CombineRgn(rgn, rgn, part, RGN_OR);
            DeleteObject(part);
        } else {
            rgn = part;
        }
    }
    SetWindowRgn(cw, rgn, TRUE);
}

static void Place(CefRefPtr<CefBrowser> b, const RECT& r, bool visible, bool raise = false, bool bottom = false) {
    if (!b) return;
    HWND w = b->GetHost()->GetWindowHandle();
    if (!w) return;
    bool wasVisible = IsWindowVisible(w) != FALSE;
    if (!visible && !wasVisible) return;   // hidden background tab already hidden: skip SetWindowPos
    if (visible) {
        DarkenBrowserWindow(w);
        UINT flags = ((raise || bottom) ? 0 : SWP_NOZORDER) | SWP_NOACTIVATE | SWP_NOCOPYBITS | (wasVisible ? 0 : SWP_SHOWWINDOW);
        SetWindowPos(w, bottom ? HWND_BOTTOM : raise ? HWND_TOP : nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, flags);
        if (!wasVisible) b->GetHost()->WasHidden(false);
    } else {
        ShowWindow(w, SW_HIDE);
        b->GetHost()->WasHidden(true);
    }
}

static winui::Env UiEnv();
static void SyncSplitOverlays();

static void Layout() {
    if (!g.hwnd) return;
    if (g.extPopup) ExtPopupEvent(extpopup::Event::WindowResized);
    if (g.panel) {
        Place(g.panel, PanelRect(), g.panelOpen && !g.fullscreen);
        if (HWND pw = g.panel->GetHost()->GetWindowHandle()) {
            SetWindowRgn(pw, (g.panelOpen && !g.fullscreen && !g.panelReady) ? CreateRectRgn(0, 0, 0, 0) : nullptr, FALSE);
        }
    }
    RECT content = ContentRect();
    const tabs::Panes split = g.strip.SplitView();
    RECT leftR = content, rightR = content, divR{};
    if (split) SplitRects(content, leftR, rightR, divR);
    for (Tab* t : AllTabs()) {
        bool vis = g.strip.Shown(t->id());
        RECT base = (split && t->id() == split.right) ? rightR : leftR;
        RECT pr = base;
        if (t->dev && t->devDock != 3 && !g.fullscreen) {
            // Developer tools docked in the window: they fill the whole area, underneath the page, and draw a hole where
            // the page belongs (a bottom, right or left dock, or the device toolbar's frame, only change that hole).
            Place(t->dev, base, vis, false, true);
            if (t->devHoleSet) {
                pr.left = std::min(std::max(base.left + t->devHole.left, base.left), base.right - 1);
                pr.top = std::min(std::max(base.top + t->devHole.top, base.top), base.bottom - 1);
                pr.right = std::max(std::min(base.left + t->devHole.right, base.right), pr.left + 1);
                pr.bottom = std::max(std::min(base.top + t->devHole.bottom, base.bottom), pr.top + 1);
            }
        }
        Place(t->browser, pr, vis);
    }
    if (g.waHeader) {
        RECT wh = WaHeaderRect();
        bool vis = g.dockState.open && !g.fullscreen;
        if (vis) {
            SetWindowPos(g.waHeader, HWND_TOP, wh.left, wh.top, wh.right - wh.left, wh.bottom - wh.top,
                         SWP_NOACTIVATE | (IsWindowVisible(g.waHeader) ? 0 : SWP_SHOWWINDOW));
            InvalidateRect(g.waHeader, nullptr, FALSE);
        } else {
            ShowWindow(g.waHeader, SW_HIDE);
        }
    }
    if (g.waGrip) {
        RECT wg = WaGripRect();
        bool vis = g.dockState.open && !g.fullscreen;
        if (vis) {
            SetWindowPos(g.waGrip, HWND_TOP, wg.left, wg.top, wg.right - wg.left, wg.bottom - wg.top,
                         SWP_NOACTIVATE | (IsWindowVisible(g.waGrip) ? 0 : SWP_SHOWWINDOW));
            InvalidateRect(g.waGrip, nullptr, FALSE);
        } else {
            ShowWindow(g.waGrip, SW_HIDE);
        }
    }
    for (int i = 0; i < 3; i++) {
        if (g.dockBrowsers[i]) {
            bool vis = g.dockState.open && !g.fullscreen && i == g.dockState.active;
            Place(g.dockBrowsers[i], WaBrowserRect(), vis, vis);
        }
    }
    SyncSplitOverlays();
    if (g.chrome) {
        Place(g.chrome, ChromeHostRect(), !g.fullscreen, true);
        UpdateChromeRegion();
    }
    ScrimSync();
    UpdateRegion();
    InvalidateRect(g.hwnd, nullptr, FALSE);
    if (winui::ToastShown()) winui::PositionToast(UiEnv());
}

static void InvalidateStatus() { RECT s = StatusRect(); InvalidateRect(g.hwnd, &s, FALSE); }

// ---------------------------------------------------------------------------
// Chrome UI sync

static std::wstring DisplayUrl(Tab* t) { return t->errorUrl.empty() ? t->url : t->errorUrl; }

static void RunInChrome(const std::wstring& js) {
    if (!g.chrome) return;
    CefRefPtr<CefFrame> frame = g.chrome->GetMainFrame();
    // the toolbar's state is for the toolbar's page only, never for whatever else it may show
    if (frame && requests::ShowsOwnPage(requests::Browser::Toolbar, frame->GetURL().ToWString())) frame->ExecuteJavaScript(js, CHROME_UI, 0);
}

// The dimming behind the command palette: a translucent black child window over the page browsers
// and just under the toolbar window (the toolbar page dims its own rows the same amount, see #palDim
// in ui/chrome.html). A click on it closes the palette.
static const BYTE SCRIM_ALPHA = 140;   // keep equal to the alpha of #palDim (.55)
static const UINT_PTR TIMER_SCRIM = 1;
static bool SystemReducedMotion();

static LRESULT CALLBACK ScrimProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        RunInChrome(L"if(typeof closePal==='function')closePal(true)");
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SCRIM) {
            ULONGLONG dt = GetTickCount64() - g.scrimStart;
            if (dt >= g.scrimDur) {
                g.scrimAlpha = g.scrimTarget;
                KillTimer(hwnd, TIMER_SCRIM);
                SetLayeredWindowAttributes(hwnd, 0, g.scrimAlpha, LWA_ALPHA);
                if (g.scrimAlpha == 0) ScrimSync();
            } else {
                int a = (int)g.scrimFrom + (int)((long long)(g.scrimTarget - g.scrimFrom) * (long long)dt / (long long)g.scrimDur);
                g.scrimAlpha = (BYTE)std::clamp(a, 0, (int)SCRIM_ALPHA);
                SetLayeredWindowAttributes(hwnd, 0, g.scrimAlpha, LWA_ALPHA);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ScrimSync() {
    if (!g.hwnd) return;
    const bool want = g.scrimOn && g.chrome && !g.fullscreen;
    const bool reduced = SystemReducedMotion();
    if (!want) {
        if (!g.scrim) return;
        if (reduced || g.scrimAlpha == 0) {
            KillTimer(g.scrim, TIMER_SCRIM);
            g.scrimAlpha = g.scrimTarget = 0;
            SetLayeredWindowAttributes(g.scrim, 0, 0, LWA_ALPHA);
            ShowWindow(g.scrim, SW_HIDE);
            return;
        }
        if (g.scrimTarget != 0) {
            g.scrimFrom = g.scrimAlpha;
            g.scrimTarget = 0;
            g.scrimStart = GetTickCount64();
            g.scrimDur = (UINT)((100ULL * g.scrimAlpha) / SCRIM_ALPHA);
            if (g.scrimDur < 1) g.scrimDur = 1;
            SetTimer(g.scrim, TIMER_SCRIM, 16, nullptr);
        }
        return;
    }
    HWND cw = g.chrome->GetHost()->GetWindowHandle();
    if (!cw) return;
    if (!g.scrim) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = ScrimProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
            wc.lpszClassName = L"NeonNetScrim";
            RegisterClassW(&wc);
            reg = true;
        }
        g.scrim = CreateWindowExW(WS_EX_LAYERED, L"NeonNetScrim", L"", WS_CHILD, 0, 0, 0, 0, g.hwnd, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
        if (!g.scrim) return;
        g.scrimAlpha = g.scrimTarget = 0;
        SetLayeredWindowAttributes(g.scrim, 0, 0, LWA_ALPHA);
    }
    if (reduced) {
        KillTimer(g.scrim, TIMER_SCRIM);
        g.scrimAlpha = g.scrimTarget = SCRIM_ALPHA;
        SetLayeredWindowAttributes(g.scrim, 0, SCRIM_ALPHA, LWA_ALPHA);
    } else if (g.scrimTarget != SCRIM_ALPHA) {
        g.scrimFrom = g.scrimAlpha;
        g.scrimTarget = SCRIM_ALPHA;
        if (g.scrimAlpha == SCRIM_ALPHA) {
            KillTimer(g.scrim, TIMER_SCRIM);
        } else {
            g.scrimStart = GetTickCount64();
            g.scrimDur = (UINT)((120ULL * (SCRIM_ALPHA - g.scrimAlpha)) / SCRIM_ALPHA);
            if (g.scrimDur < 1) g.scrimDur = 1;
            SetTimer(g.scrim, TIMER_SCRIM, 16, nullptr);
        }
    }
    RECT rc; GetClientRect(g.hwnd, &rc);
    // the toolbar window goes to the top, the dark layer right under it
    SetWindowPos(cw, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(g.scrim, cw, 0, 0, rc.right, rc.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static std::wstring SiteJson(const std::wstring& url);   // the site panel's data, below with the site permissions
static std::wstring ShieldJsonForTab(Tab* a);

// %LOCALAPPDATA%\NeonNet, where the saved files are.
static std::wstring DataFolder() { return KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME; }

// The files of the tabs of this window (workspaces.txt and session.txt, see sessionfiles.h). Made in
// RunMain() once it is known whether the window is incognito, before anything reads or writes them.
static std::unique_ptr<sessionfiles::Files> g_sessionFiles;
static sessionfiles::Files& SessionFiles() { return *g_sessionFiles; }

// The workspaces the strip has now.
static session::WorkspaceList StripWorkspaces() {
    return { g.strip.Workspaces(), g.strip.ActiveWorkspace(), g.strip.NextWorkspaceId() };
}

static void SaveWorkspaces() { SessionFiles().SaveWorkspaces(StripWorkspaces()); }

// Reads workspaces.txt (unless incognito) and gives the strip its workspaces. Returns them.
static session::WorkspaceList LoadWorkspaces() {
    const session::WorkspaceList ws = SessionFiles().LoadWorkspaces();
    g.strip.SetWorkspaces(ws.list, ws.active, ws.next);
    return ws;
}

static std::wstring ProxyStateJson();

static std::wstring ThemeStateJson();
static std::wstring SearchUrlFor(const std::wstring& query);
static void SendState() {
    Tab* a = Active();
    chromestate::View v;
    v.title = a ? a->title : L"";
    v.incognito = g.incognito;
    if (a) SetWindowTextW(g.hwnd, chromestate::WindowTitle(v.title, v.incognito).c_str());
    if (!g.chrome) return;
    for (Tab* t : AsTabs(g.strip.In(g.strip.ActiveWorkspace()))) {
        chromestate::Tab tab;
        tab.id = t->id();
        tab.title = t->title;
        tab.url = DisplayUrl(t);
        tab.loading = t->loading;
        tab.discarded = t->discarded;
        tab.audible = t->audible;
        tab.muted = t->muted;
        tab.pinned = t->pinned();
        tab.icon = t->icon;
        v.tabs.push_back(std::move(tab));
    }
    v.active = g.strip.Active();
    v.activeWorkspace = g.strip.ActiveWorkspace();
    for (const tabs::Workspace& w : g.strip.Workspaces())
        v.workspaces.push_back({ w.id, w.name, w.icon, w.color, g.strip.In(w.id).size() });
    ScheduleSession();   // every change of the tab strip (and of titles and addresses) ends up here
    v.url = a ? DisplayUrl(a) : L"";
    v.canBack = a && a->canBack;
    v.canFwd = a && a->canFwd;
    v.errorPage = a && !a->errorUrl.empty();
    v.loading = a && a->loading;
    v.scanlines = On(Setting::Scanlines);
    v.favicons = On(Setting::Favicons);
    v.perfPanel = g.panelOpen;
    v.maximized = IsZoomed(g.hwnd) != FALSE;
    v.tabLayout = settings::Text(Setting::TabLayout);
    v.sideCollapsed = On(Setting::SideTabsCollapsed) || On(Setting::SideTabsHover);
    v.sideHover = On(Setting::SideTabsHover);
    v.sideWidth = settings::Number(Setting::SideTabsWidth);
    v.addrWidth = settings::Text(Setting::AddressBarWidth);
    v.recordable = !g.incognito && store::Recordable(v.url);
    v.starred = store::FindBookmark(v.url) != 0;
    v.bookmarksBar = On(Setting::BookmarksBar);
    if (v.bookmarksBar && (g.bmBarDirty || g.cachedBmBarJson.empty())) {
        g.cachedBmBarJson = Wide(store::BookmarksBarJson(L""));
        g.bmBarDirty = false;
    }
    v.bookmarksBarJson = g.cachedBmBarJson;
    v.findOpen = g.findOpen;
    v.findCase = g.findCase;
    v.findText = g.findText;
    {
        const engines::Engine chosen = engines::Current();
        v.searchUrl = chosen.url;
        v.searchId = chosen.id;
        v.searchName = chosen.name;
        v.enginesJson = Wide(engines::Json(false));
    }
    v.siteJson = SiteJson(v.url);
    const tabs::Panes split = g.strip.Held();   // the pill stays while the split waits behind another tab
    v.splitLeft = split.left;
    v.splitRight = split.right;
    v.canReader = a && CanReaderUrl(v.url);
    v.readerMode = a && a->readerMode;
    v.forceDark = On(Setting::ForceDark);
    v.waOpen = g.dockState.open;
    v.waUnread = dock::TotalUnread(g.dockState);
    v.zoomLevel = (a && a->browser) ? a->browser->GetHost()->GetZoomLevel() : 0.0;
    const dljobs::Status dlSt = DlJobs().CurrentStatus();
    v.dlActive = dlSt.active;
    v.dlPct = dlSt.pct;
    v.dlSeq = dlSt.seq;
    v.shieldJson = ShieldJsonForTab(a);
    v.proxyJson = ProxyStateJson();
    v.themeJson = ThemeStateJson();
    v.keysJson = commands::KeysJson();
    const std::string j = chromestate::Build(v);
    if (j == g.lastStateJson) return;
    g.lastStateJson = j;
    RunInChrome(L"window.__nn&&window.__nn(" + Wide(j) + L")");
}

// The page effects are decided in pageeffects.h. The functions below carry them out, with the CEF and DevTools calls.
static void ApplyAccessibility(CefRefPtr<CefBrowser> b, bool on) {
    if (!b || !b->GetHost()) return;
    b->GetHost()->SetAccessibilityState(on ? STATE_ENABLED : STATE_DEFAULT);
}

static bool SystemReducedMotion() {
    BOOL anim = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim, 0) && !anim;
}

static void ApplyReducedMotion(CefRefPtr<CefBrowser> b, bool on) {
    if (!b || !b->GetHost()) return;
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    CefRefPtr<CefListValue> feats = CefListValue::Create();
    CefRefPtr<CefDictionaryValue> f = CefDictionaryValue::Create();
    f->SetString("name", "prefers-reduced-motion");
    f->SetString("value", on ? "reduce" : "");
    feats->SetDictionary(0, f);
    p->SetList("features", feats);
    b->GetHost()->ExecuteDevToolsMethod(0, "Emulation.setEmulatedMedia", p);
}

static void FocusPage() {
    if (Tab* a = Active()) if (a->browser) {
        if (HWND pw = a->browser->GetHost()->GetWindowHandle()) ::SetFocus(pw);
        a->browser->GetHost()->SetFocus(true);
    }
}
static BOOL CALLBACK FocusRwhProc(HWND h, LPARAM lp) {
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"Chrome_RenderWidgetHostHWND") == 0) {
        *(HWND*)lp = h;
        return FALSE;
    }
    return TRUE;
}
static void FocusChrome() {
    if (!g.chrome) return;
    if (HWND cw = g.chrome->GetHost()->GetWindowHandle()) {
        HWND rwh = nullptr;
        EnumChildWindows(cw, FocusRwhProc, (LPARAM)&rwh);
        ::SetFocus(rwh ? rwh : cw);
    }
    g.chrome->GetHost()->SetFocus(true);
}
static void FocusUrl() {
    if (!g.chrome) return;
    FocusChrome();
    RunInChrome(L"window.__nn&&window.__nn(" + chromestate::Plain(L"focusUrl") + L")");
}

// ---------------------------------------------------------------------------
// Find in page: the find bar is a third row of the chrome UI, shown while g.findOpen.

static void FindResult(int count, int active) {
    RunInChrome(L"window.__nn&&window.__nn(" + chromestate::FindResult(count, active) + L")");
}

static void DoFind(bool forward) {
    Tab* a = Active();
    if (!a || !a->browser) return;
    if (g.findText.empty()) { a->browser->GetHost()->StopFinding(true); FindResult(0, 0); return; }
    // Always findNext=true: a search started with false only highlights the matches
    // without selecting one, so the first "next" would select match 1 again. A changed
    // text or match-case setting restarts the search either way.
    a->browser->GetHost()->Find(g.findText, forward, g.findCase, true);
}

static void Layout();
static void OpenFind() {
    bool was = g.findOpen;
    g.findOpen = true;
    if (!was) { Layout(); SendState(); }
    if (g.chrome) {
        FocusChrome();
        RunInChrome(L"window.__nn&&window.__nn(" + chromestate::Plain(L"focusFind") + L")");
    }
    if (!was && !g.findText.empty()) DoFind(true);
}

static void CloseFind() {
    if (!g.findOpen) return;
    g.findOpen = false;
    if (Tab* a = Active()) if (a->browser) a->browser->GetHost()->StopFinding(true);
    Layout();
    SendState();
    FocusPage();
}

// ---------------------------------------------------------------------------
// Scanlines and error page

// The script itself is pageeffects::ScanScript(); this runs it in the main frame of a tab.
static void ApplyScan(CefRefPtr<CefBrowser> b, bool on) {
    if (b) b->GetMainFrame()->ExecuteJavaScript(pageeffects::ScanScript(on), b->GetMainFrame()->GetURL(), 0);
}

// The host of a web page, which can have site exceptions. Empty for anything else, NeonNet's own
// pages included.
static std::string WebHost(const std::wstring& url) {
    if (url.rfind(L"http://", 0) != 0 && url.rfind(L"https://", 0) != 0) return {};
    if (url.rfind(UI_HOST, 0) == 0 || url.rfind(CHROME_UI_HOST, 0) == 0) return {};
    std::string host = Utf8(sites::HostOf(url));
    return host == "neonnet.ui" || host == "www.neonnet.ui" ? std::string() : host;
}

static void ApplyForceDark(CefRefPtr<CefBrowser> b, bool enabled) {
    if (!b) return;
    CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
    if (enabled) p->SetBool("enabled", true);
    b->GetHost()->ExecuteDevToolsMethod(0, "Emulation.setAutoDarkModeOverride", p);
}

// The address of a browser's main frame, empty when there is none.
static std::wstring MainUrl(CefRefPtr<CefBrowser> b) {
    return b && b->GetMainFrame() ? b->GetMainFrame()->GetURL().ToWString() : std::wstring();
}

// What the page effects need to know about a tab. `url` is the address the decision is for.
static pageeffects::Page PageOf(const Tab* t, const std::wstring& url) {
    pageeffects::Page p;
    p.tab = true;
    p.hasBrowser = t->browser.get() != nullptr;
    p.asleep = t->discarded;
    p.url = url;
    p.darkExempt = sites::Excepted(sites::List::ForceDark, WebHost(url));
    return p;
}

// The settings the page effects depend on, as they are now.
static pageeffects::Snapshot PageEffectsNow() {
    pageeffects::Snapshot s;
    s.accessibility = On(Setting::A11yTree);
    s.reducedMotion = On(Setting::ReducedMotion);
    s.highContrast = On(Setting::HighContrast);
    s.scanlines = On(Setting::Scanlines);
    s.forceDark = On(Setting::ForceDark);
    s.smooth = On(Setting::SmoothScroll);
    s.smoothStep = settings::Number(Setting::SmoothStep);
    s.smoothTime = settings::Number(Setting::SmoothTime);
    return s;
}

// What the owner-drawn windows (menu, dialog, toast) take from the app.
static winui::Env UiEnv() {
    winui::Env e;
    e.owner = g.hwnd;
    e.inst = g.hmod;
    e.closing = &g.closing;
    e.scale = S;
    e.contentRect = ContentRect;
    e.scanlines = [] { return pageeffects::ScanlinesOn(PageEffectsNow()); };
    e.reducedMotion = [] { return On(Setting::ReducedMotion); };
    e.modal = [](bool open) { RunInChrome(L"window.__nn&&window.__nn(" + chromestate::Modal(open) + L")"); };
    // Same face as the internal pages (--font-mono); Consolas where Cascadia Mono is not installed.
    static const wchar_t* face = [] {
        LOGFONTW lf{}; lf.lfCharSet = DEFAULT_CHARSET; wcscpy_s(lf.lfFaceName, L"Cascadia Mono");
        bool found = false;
        HDC dc = GetDC(nullptr);
        EnumFontFamiliesExW(dc, &lf, [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) -> int {
            *(bool*)p = true; return 0; }, (LPARAM)&found, 0);
        ReleaseDC(nullptr, dc);
        return found ? L"Cascadia Mono" : L"Consolas";
    }();
    e.face = face;
    e.theme.bg = BgCol;
    e.theme.menuBg = MenuBgCol;
    e.theme.text = TextCol;
    e.theme.muted = MutedCol;
    e.theme.dim = DimCol;
    e.theme.yellow = YellowCol;
    e.theme.separator = SepCol;
    e.theme.accent = Accent;
    e.theme.secondary = SecondaryAccent;
    return e;
}

static void RunUserscripts(CefRefPtr<CefBrowser> b, CefRefPtr<CefFrame> frame, userscripts::RunAt phase) {
    if (!b || !frame || !frame->IsMain()) return;
    std::wstring url = frame->GetURL().ToWString();
    if (url.empty()) return;
    for (const auto& s : userscripts::ScriptsForUrl(url, phase, APP_VERSION)) {
        frame->ExecuteJavaScript(s.js, s.label, 0);
    }
}

static bool IsCertError(int code) { return code <= -200 && code >= -219; }

// ---------------------------------------------------------------------------
// Built-in Proxy / Tunnel switcher (Opera GX-style per-browser routing)
// The state and the rules are in proxyconn.h; the servers the user saved are in proxies.h. Here:
// what the module needs from Windows, and what to set on the browser. Applies only inside NeonNet
// via CEF's "proxy" and "webrtc.ip_handling_policy" preferences.

static bool ProxyTcpReachable(const std::wstring& host, int port, int timeoutMs) {
    static std::once_flag wsaOnce;
    std::call_once(wsaOnce, [] { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); });
    ADDRINFOW hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    ADDRINFOW* res = nullptr;
    std::wstring portStr = std::to_wstring(port);
    if (GetAddrInfoW(host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) return false;
    bool ok = false;
    for (ADDRINFOW* p = res; p && !ok; p = p->ai_next) {
        SOCKET s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCKET) continue;
        u_long nb = 1;
        ioctlsocket(s, FIONBIO, &nb);
        int rc = connect(s, p->ai_addr, (int)p->ai_addrlen);
        if (rc == 0) {
            ok = true;
        } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set wfds, efds;
            FD_ZERO(&wfds); FD_ZERO(&efds);
            FD_SET(s, &wfds); FD_SET(s, &efds);
            timeval tv{ timeoutMs / 1000, (timeoutMs % 1000) * 1000 };
            if (select(0, nullptr, &wfds, &efds, &tv) > 0 && FD_ISSET(s, &wfds)) {
                int err = 0; int elen = sizeof(err);
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &elen) == 0 && err == 0) ok = true;
            }
        }
        closesocket(s);
    }
    FreeAddrInfoW(res);
    return ok;
}

// The module's way to the window: a TCP check on a thread of its own, the registry, the message.
class WinProxyHost : public proxyconn::Host {
public:
    void CheckReachable(const std::wstring& host, int port, std::function<void(bool)> done) override {
        std::thread([=] { done(ProxyTcpReachable(host, port, 1500)); }).detach();
    }
    void Remember(const wchar_t* name, unsigned long value) override {
        DWORD d = value;
        RegSetBin(name, REG_DWORD, &d, sizeof(d));
    }
    void Changed(int what) override {
        if (g.hwnd) PostMessageW(g.hwnd, WM_APP_PROXY, what, 0);
    }
    unsigned long long NowMs() override { return GetTickCount64(); }
};

static proxyconn::Connection& Proxy() {
    static WinProxyHost host;
    static proxyconn::Connection conn(host, g.incognito);   // g.incognito is set from the command line before this
    return conn;
}

static void ProxyLoad() {
    const bool incognito = g.incognito;
    const bool enabled = RegGetDword(L"ProxyEnabled", 0) != 0;
    const int activeId = (int)RegGetDword(L"ProxyActiveId", 1);
    const bool noLeak = RegGetDword(L"ProxyNoWebRtcLeak", 1) != 0;
    proxies::Load(DataFolder(), incognito);   // first: Load() looks at the profiles
    Proxy().Load(enabled, activeId, noLeak);
}

static void ApplyProxyPrefs() {
    const proxyconn::Prefs p = Proxy().Current();
    CefRefPtr<CefDictionaryValue> pd = CefDictionaryValue::Create();
    if (p.enabled) {
        pd->SetString("mode", "fixed_servers");
        pd->SetString("server", p.server);
        pd->SetString("bypass_list", p.bypass);
    } else {
        pd->SetString("mode", "system");
    }
    CefRefPtr<CefValue> pv = CefValue::Create();
    pv->SetDictionary(pd);
    CefRefPtr<CefValue> wv = CefValue::Create();
    wv->SetString(p.blockWebRtcLeak ? "disable_non_proxied_udp" : "default");

    auto applyTo = [&](CefRefPtr<CefRequestContext> ctx) {
        if (!ctx) return;
        CefString err;
        ctx->SetPreference("proxy", pv, err);
        ctx->SetPreference("webrtc.ip_handling_policy", wv, err);
    };
    applyTo(CefRequestContext::GetGlobalContext());
    if (g.incognito && g.reqCtx) applyTo(g.reqCtx);
}

static std::wstring ProxyStateJson() { return Proxy().StateJson(); }

static std::string ProxyJsonList();   // below, next to JsonUtf8
static std::wstring RegGetString(const wchar_t* name);

// ---------------------------------------------------------------------------
// Theme Accent (customizable neon primary/secondary colors across UI & window frame)

static std::wstring LightenHex(COLORREF c) {
    int r = (GetRValue(c) + 255) / 2, g2 = (GetGValue(c) + 255) / 2, b = (GetBValue(c) + 255) / 2;
    wchar_t buf[16];
    swprintf_s(buf, L"#%02x%02x%02x", r, g2, b);
    return buf;
}

// The accent colours as painting wants them, kept beside the settings because it reads them often.
static void ThemeRefresh() {
    COLORREF pCol = C_PINK, cCol = C_CYAN;
    std::wstring norm;
    ParseHexColor(settings::Text(Setting::AccentPink), pCol, norm);
    ParseHexColor(settings::Text(Setting::AccentCyan), cCol, norm);
    g_accentCol = (DWORD)pCol;
    g_cyanCol = (DWORD)cCol;
}

static std::string ThemeRuleCss() {
    std::wstring p = settings::Text(Setting::AccentPink), c = settings::Text(Setting::AccentCyan), norm;
    COLORREF pc = C_PINK, cc = C_CYAN;
    ParseHexColor(p, pc, norm);
    ParseHexColor(c, cc, norm);
    bool light = On(Setting::LightMode);
    std::wstring p2;
    if (light) {
        pc = DarkenForLight(pc);
        cc = DarkenForLight(cc);
        p = HexOfCol(pc);
        c = HexOfCol(cc);
        p2 = HexOfCol(RGB((BYTE)(GetRValue(pc) * 0.82), (BYTE)(GetGValue(pc) * 0.82), (BYTE)(GetBValue(pc) * 0.82)));
    } else {
        p2 = LightenHex(pc);
    }
    // The theme colours (dark, light, high contrast) are in tokens.css, generated from design/tokens.json.
    // Only what depends on the user's settings is written here: the accent pair (darkened for light mode
    // above), the light incognito green, scrollbars and the high-contrast / reduced-motion switches.
    char buf[2000];
    const char* trackCol = light ? "#eae5f7" : "#0a0420";
    const char* trackEdge = light ? "rgba(100,85,138,.2)" : "rgba(138,111,192,.18)";
    _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                ":root:not(.incog){--accent-primary:%s;--accent-primary-soft:%s;--accent-secondary:%s;--accent-primary-rgb:%d,%d,%d;--accent-secondary-rgb:%d,%d,%d;}"
                "%s"
                "::-webkit-scrollbar{width:7px;height:7px;}"
                "::-webkit-scrollbar-track{background:%s;border-left:1px solid %s;}"
                "::-webkit-scrollbar-thumb{background:rgba(var(--accent-secondary-rgb,0,229,255),.32);border:1px solid rgba(var(--accent-secondary-rgb,0,229,255),.55);}"
                "::-webkit-scrollbar-thumb:hover{background:var(--accent-primary,#ff2e97);border-color:var(--accent-primary-soft,#ff7bc0);}"
                "::-webkit-scrollbar-corner{background:%s;}",
                Utf8(p).c_str(), Utf8(p2).c_str(), Utf8(c).c_str(),
                GetRValue(pc), GetGValue(pc), GetBValue(pc),
                GetRValue(cc), GetGValue(cc), GetBValue(cc),
                light ? ":root.incog{--accent-primary:#046c4e;--accent-primary-soft:#035940;}" : "",
                trackCol, trackEdge, trackCol);
    std::string css(buf);
    if (On(Setting::HighContrast)) {
        css += light ? ":root:not(.incog){--accent-primary:#0000cc;--accent-primary-soft:#0000ff;--accent-secondary:#004488;--accent-primary-rgb:0,0,204;--accent-secondary-rgb:0,68,136;}"
                     : ":root:not(.incog){--accent-primary:#ffff00;--accent-primary-soft:#ffff80;--accent-secondary:#00ffff;--accent-primary-rgb:255,255,0;--accent-secondary-rgb:0,255,255;}";
    }
    if (On(Setting::ReducedMotion)) {
        css += "html{scroll-behavior:auto!important;}"
               "*,*::before,*::after{animation-duration:0.001ms!important;animation-iteration-count:1!important;"
               "transition-duration:0.001ms!important;scroll-behavior:auto!important;}";
    }
    if (!pageeffects::ScanlinesOn(PageEffectsNow())) css += "body::after,div#scan{display:none!important;}";   // div: the settings page has a button#scan
    return css;
}

// Accessibility glue shared by every NeonNet page: accessible names for fields and toggles, live
// regions for status and error text, dialog roles for the toolbar popups, and focus returning to
// the button that opened a popup.
static const char NN_A11Y_JS[] = R"NNJS((function(){
var n=0;
function lab(el){
  if(el.getAttribute('aria-label')||el.getAttribute('aria-labelledby')||el.type==='hidden'||el.type==='file')return;
  if(el.id&&document.querySelector('label[for="'+el.id+'"]'))return;
  var row=el.closest('.row'),b=row&&row.querySelector('.lab b');
  if(b){
    var all=row.querySelectorAll('input:not([type=hidden]):not([type=file]),select,textarea,button.tog');
    if(all.length===1){
      if(!b.id)b.id='nnl'+(++n);
      if(el.tagName==='BUTTON'){if(!el.id)el.id='nnb'+(++n);el.setAttribute('aria-labelledby',b.id+' '+el.id);}
      else el.setAttribute('aria-labelledby',b.id);
      return;
    }
  }
  if(el.matches('input,textarea')&&el.getAttribute('placeholder')){
    named(el);
    new MutationObserver(function(){named(el);}).observe(el,{attributes:true,attributeFilter:['placeholder']});
  }
}
// A name taken from the placeholder follows it, as when the language changes.
function named(el){var p=el.getAttribute('placeholder');if(p)el.setAttribute('aria-label',p.replace(/\s*\(Ctrl\+K\)/,''));}
function live(el){if(!el.getAttribute('role')&&!el.getAttribute('aria-live'))el.setAttribute('role','status');}
function scan(root){
  root.querySelectorAll('input,select,textarea,button.tog').forEach(lab);
  root.querySelectorAll('.err,#saved,#toast,#msg,#clrMsg,.derr,#proxyStatus').forEach(live);
}
function popups(){
  var names={dlPop:'Recent downloads',zoomPop:'Zoom',tabListPop:'Open tabs',shieldPop:'Shield',vpnPop:'Proxy tunnel',engPop:'Search engine',site:'Site information and permissions',wsModal:'Workspace',pal:'Command palette',bmdrop:'Bookmarks folder'};
  var tabs=document.getElementById('tabs');if(tabs&&!tabs.getAttribute('role')){tabs.setAttribute('role','tablist');tabs.setAttribute('aria-label','Tabs');}
  Object.keys(names).forEach(function(id){
    var e=document.getElementById(id);if(!e)return;
    e.setAttribute('role','dialog');e.setAttribute('aria-label',names[id]);
    new MutationObserver(function(ms){ms.forEach(function(m){
      var on=e.classList.contains('on'),was=(m.oldValue||'').split(' ').indexOf('on')>=0;
      if(on&&!was){var a=document.activeElement;e.__op=(a&&a!==document.body&&!e.contains(a))?a:null;}
      else if(!on&&was){var o=e.__op;e.__op=null;var a2=document.activeElement;
        if(o&&o.isConnected&&(a2===document.body||e.contains(a2)))o.focus();}
    });}).observe(e,{attributes:true,attributeFilter:['class'],attributeOldValue:true});
  });
}
function go(){
  scan(document);popups();
  new MutationObserver(function(ms){ms.forEach(function(m){m.addedNodes.forEach(function(x){if(x.nodeType===1){scan(x);if(x.matches&&x.matches('input,select,textarea,button.tog,.err'))scan(x.parentNode||document);}});});}).observe(document.body,{childList:true,subtree:true});
}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',go);else go();
})();)NNJS";

// ui/tokens.css (generated from design/tokens.json), embedded as a resource.
static std::string TokensStyleTag() {
    static std::string tag;
    if (tag.empty()) {
        std::string css;
        if (!LoadUi(IDR_TOKENS, css)) css.clear();
        tag = "<style id=\"nn-tokens\">" + css + "</style>";
    }
    return tag;
}

// The tooltip every NeonNet page shares (ui/tip.css and ui/tip.js) instead of the native title box. It goes
// into every page, in front of the page's own script, so no page has to ask for it.
static const std::string& TipTags() {
    static const std::string tags = [] {
        std::string css, js;
        if (!LoadUi(IDR_TIP_CSS, css)) css.clear();
        if (!LoadUi(IDR_TIP_JS, js)) js.clear();
        return "<style id=\"nn-tip-style\">" + css + "</style><script>" + js + "</script>";
    }();
    return tags;
}

// What NeonNet's list pages share (ui/common.css and ui/common.js) goes where a page asks for it:
// <!--nn:common--> in its head, before the page's own style and script.
static void InsertCommonTags(std::string& page) {
    static const char MARK[] = "<!--nn:common-->";
    const size_t at = page.find(MARK);
    if (at == std::string::npos) return;
    static const std::string tags = [] {
        std::string css, js;
        if (!LoadUi(IDR_COMMON_CSS, css)) css.clear();
        if (!LoadUi(IDR_COMMON_JS, js)) js.clear();
        return "<style id=\"nn-common\">" + css + "</style><script>" + js + "</script>";
    }();
    page.replace(at, sizeof(MARK) - 1, tags);
}

// How a download is described (ui/download.js) goes where a page asks for it: <!--nn:download--> in
// its head. The downloads page and the toolbar share it.
static void InsertDownloadScript(std::string& page) {
    static const char MARK[] = "<!--nn:download-->";
    const size_t at = page.find(MARK);
    if (at == std::string::npos) return;
    static const std::string tag = [] {
        std::string js;
        if (!LoadUi(IDR_DOWNLOAD_JS, js)) js.clear();
        return "<script>" + js + "</script>";
    }();
    page.replace(at, sizeof(MARK) - 1, tag);
}

static std::string ChromiumVersionString() {
    return std::to_string(cef_version_info(4)) + "." + std::to_string(cef_version_info(5)) + "." +
           std::to_string(cef_version_info(6)) + "." + std::to_string(cef_version_info(7));
}

static std::string WindowsVersionString() {
    DWORD osMaj = 0, osMin = 0, osBld = 0;
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        typedef LONG(WINAPI* FnRtlGetVersion)(PRTL_OSVERSIONINFOW);
        if (auto fn = (FnRtlGetVersion)GetProcAddress(ntdll, "RtlGetVersion")) {
            RTL_OSVERSIONINFOW vi{ sizeof(vi) };
            if (fn(&vi) == 0) { osMaj = vi.dwMajorVersion; osMin = vi.dwMinorVersion; osBld = vi.dwBuildNumber; }
        }
    }
    return std::to_string(osMaj) + "." + std::to_string(osMin) + "." + std::to_string(osBld);
}

static std::string ThemeStyleTag() {
    static const std::string appInfo =
        "<script>window.__nnVersion=" + JsonUtf8(APP_VERSION) +
        ";window.__nnChromium=" + JsonUtf8(Wide(ChromiumVersionString())) +
        ";window.__nnRepo=" + JsonUtf8(UPDATE_REPO) + ";</script>";
    return "<style id=\"nn-accent\">" + ThemeRuleCss() + "</style><script>" + std::string(NN_A11Y_JS) + "</script>" +
           (On(Setting::LightMode) ? "<script>document.documentElement.classList.add('light');</script>" : "") +
           (On(Setting::HighContrast) ? "<script>document.documentElement.classList.add('hc');</script>" : "") +
           // The page language also goes on <html lang>, so a screen reader pronounces the page in the right language.
           (Indonesian() ? "<script>window.__nnLang='id';document.documentElement.lang='id';</script>"
                                 : "<script>window.__nnLang='en';document.documentElement.lang='en';</script>") +
           appInfo;
}

static std::wstring ThemeStateJson() {
    std::wstring pr = settings::Text(Setting::AccentPreset), pk = settings::Text(Setting::AccentPink),
                 cy = settings::Text(Setting::AccentCyan), norm;
    COLORREF pc = C_PINK;
    ParseHexColor(pk, pc, norm);
    chromestate::ThemeView t;
    t.preset = pr;
    t.pink = pk;
    t.pink2 = LightenHex(pc);
    t.cyan = cy;
    t.light = On(Setting::LightMode);
    t.lang = Indonesian() ? L"id" : L"en";
    return chromestate::ThemeJson(t);
}
static void BroadcastThemeAccent();

// ---------------------------------------------------------------------------
// Keyboard shortcuts (commands.h keeps them): where they are saved, and the settings page's changes

static std::wstring KeybindsPath() { return KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME + L"\\keybindings.dat"; }

// ---------------------------------------------------------------------------
// Search engines (engines.h keeps them)

static std::wstring SearchUrlFor(const std::wstring& query) { return engines::SearchUrl(CefURIEncode(query, false).ToWString()); }

// ---------------------------------------------------------------------------
// Site permissions (permissions.h keeps them): what CEF asks in its own words, and what Chromium
// has to be told

// Which of CEF's flags mean which permission, in the order of permissions::Kind. `bit`:
// CEF_PERMISSION_TYPE_* (permission prompt). `media`: CEF_MEDIA_PERMISSION_* (camera and
// microphone requests).
using PermFlags = asks::PermBits;
static const PermFlags PERM_FLAGS[] = {
    { CEF_PERMISSION_TYPE_GEOLOCATION, 0 },                                                       // Location
    { CEF_PERMISSION_TYPE_CAMERA_STREAM, CEF_MEDIA_PERMISSION_DEVICE_VIDEO_CAPTURE },             // Camera
    { CEF_PERMISSION_TYPE_MIC_STREAM, CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE },                // Microphone
    { CEF_PERMISSION_TYPE_NOTIFICATIONS, 0 },                                                     // Notifications
    { CEF_PERMISSION_TYPE_CLIPBOARD, 0 },                                                         // Clipboard
    { 0, 0 },                                                                                     // Popups
    { 0, 0 },                                                                                     // Javascript
    { CEF_PERMISSION_TYPE_SENSORS, 0 },                                                           // Sensors
    { 0, CEF_MEDIA_PERMISSION_DESKTOP_VIDEO_CAPTURE | CEF_MEDIA_PERMISSION_DESKTOP_AUDIO_CAPTURE },   // Screen
    { CEF_PERMISSION_TYPE_CAMERA_PAN_TILT_ZOOM, 0 },                                              // CameraControl
    { CEF_PERMISSION_TYPE_MIDI_SYSEX, 0 },                                                        // Midi
    { CEF_PERMISSION_TYPE_KEYBOARD_LOCK, 0 },                                                     // KeyboardLock
    { CEF_PERMISSION_TYPE_POINTER_LOCK, 0 },                                                      // PointerLock
    { CEF_PERMISSION_TYPE_MULTIPLE_DOWNLOADS, 0 },                                                // MultipleDownloads
    { CEF_PERMISSION_TYPE_LOCAL_FONTS, 0 },                                                       // LocalFonts
    { CEF_PERMISSION_TYPE_IDLE_DETECTION, 0 },                                                    // IdleDetection
    { CEF_PERMISSION_TYPE_WINDOW_MANAGEMENT, 0 },                                                 // WindowManagement
    { CEF_PERMISSION_TYPE_FILE_SYSTEM_ACCESS, 0 },                                                // FileSystem
    { CEF_PERMISSION_TYPE_STORAGE_ACCESS | CEF_PERMISSION_TYPE_TOP_LEVEL_STORAGE_ACCESS, 0 },     // EmbeddedStorage
    { CEF_PERMISSION_TYPE_PROTECTED_MEDIA_IDENTIFIER, 0 },                                        // ProtectedMedia
    { CEF_PERMISSION_TYPE_REGISTER_PROTOCOL_HANDLER, 0 },                                         // ProtocolHandler
    { CEF_PERMISSION_TYPE_LOCAL_NETWORK | CEF_PERMISSION_TYPE_LOOPBACK_NETWORK, 0 },              // LocalNetwork
    { 0, 0 },                                                                                     // Other
};
static_assert(sizeof(PERM_FLAGS) / sizeof(PERM_FLAGS[0]) == (size_t)permissions::Kind::Count, "one row per permission");

// The permissions a request is for, by key (a request can ask for several at once).
static std::vector<std::wstring> PermKeys(bool media, uint32_t p) {
    std::vector<std::wstring> v;
    for (permissions::Kind k : asks::PermissionKinds(media, p, PERM_FLAGS, sizeof(PERM_FLAGS) / sizeof(PERM_FLAGS[0])))
        v.push_back(permissions::About(k).key);
    return v;
}

static void ApplySiteContentSetting(const std::wstring& origin, const std::wstring& key, int v) {
    cef_content_setting_types_t ctype;
    if (key == L"javascript") ctype = CEF_CONTENT_SETTING_TYPE_JAVASCRIPT;
    else if (key == L"popups") ctype = CEF_CONTENT_SETTING_TYPE_POPUPS;
    else return;
    cef_content_setting_values_t val = (v == permissions::ALLOW) ? CEF_CONTENT_SETTING_VALUE_ALLOW :
                                       (v == permissions::BLOCK) ? CEF_CONTENT_SETTING_VALUE_BLOCK :
                                                                   CEF_CONTENT_SETTING_VALUE_DEFAULT;
    std::string pat = Utf8(origin) + "/";
    auto apply = [&](CefRefPtr<CefRequestContext> ctx) {
        if (ctx) ctx->SetContentSetting(pat, pat, ctype, val);
    };
    apply(CefRequestContext::GetGlobalContext());
    if (g.reqCtx) apply(g.reqCtx);
}

// An answer was given or taken back (an empty key: every answer of the site).
static void OnSiteAnswer(const std::wstring& origin, const std::wstring& key, int v) {
    if (!key.empty()) { ApplySiteContentSetting(origin, key, v); return; }
    ApplySiteContentSetting(origin, L"javascript", permissions::ASK);
    ApplySiteContentSetting(origin, L"popups", permissions::ASK);
}

// What the lock icon panel shows for the page at this address (null: no panel for it)
static std::wstring SiteJson(const std::wstring& url) {
    std::wstring sc, h; int p;
    SplitUrl(url, sc, h, p);
    chromestate::SiteView v;
    v.shown = !h.empty() && (sc == L"https" || sc == L"http");
    v.internal = h == L"neonnet.ui";
    v.https = sc == L"https";
    v.host = h;
    v.origin = OriginOf(url);
    v.warn = g.certAllow.count(HostPortKey(url)) != 0;
    if (v.shown && !v.internal) {
        v.perms = Wide(permissions::SiteJson(v.origin));
        v.darkHost = Wide(sites::EntryFor(sites::List::ForceDark, WebHost(url)));
        v.darkExempt = sites::Excepted(sites::List::ForceDark, WebHost(url));
    }
    return chromestate::SiteJson(v);
}

// Smooth scrolling is done by SMOOTH_JS in the page; the browser process tells it whether it is on and how
// far and how long to scroll (message nn.cfg), when the page starts and when the setting changes.
static bool IsBatterySaverActive();

static void SendSmooth(CefRefPtr<CefFrame> f, const pageeffects::SmoothConfig& cfg) {
    if (!f) return;
    CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("nn.cfg");
    CefRefPtr<CefListValue> l = m->GetArgumentList();
    l->SetInt(0, cfg.on ? 1 : 0); l->SetInt(1, cfg.step); l->SetInt(2, cfg.time);
    f->SendProcessMessage(PID_RENDERER, m);
}

// The page effects of one browser, in the order pageeffects.h lists them. Nothing for a browser that is not open.
static void ApplyEffects(CefRefPtr<CefBrowser> b, const pageeffects::Effects& fx) {
    if (!b) return;
    if (fx.accessibility) ApplyAccessibility(b, *fx.accessibility);
    if (fx.reducedMotion) ApplyReducedMotion(b, *fx.reducedMotion);
    if (fx.scanlines) ApplyScan(b, *fx.scanlines);
    if (fx.forceDark) ApplyForceDark(b, *fx.forceDark);
    if (fx.smooth) SendSmooth(b->GetMainFrame(), *fx.smooth);
}



// The warning page (certificate errors, HTTPS-only mode). It is a NeonNet page, so its buttons can
// talk to the app; "kind" is "cert" or "https", "url" the address the user asked for.
static std::wstring WarningPageUrl(const wchar_t* kind, const std::wstring& url, int code) {
    return std::wstring(L"https://neonnet.ui/warning.html?kind=") + kind + L"&code=" + std::to_wstring(code) +
           L"&url=" + CefURIEncode(url, false).ToWString();
}

// The SIGNAL LOST page for a load that failed or a renderer that died: a NeonNet page like the warning
// page, so it takes the theme, tokens and scanline rule from the same place. "url" is the address
// that failed, "code" the Chromium error.
static std::wstring ErrorPageUrl(const std::wstring& url, int code, bool crashed = false) {
    return std::wstring(L"https://neonnet.ui/error.html?code=") + std::to_wstring(code) +
           (crashed ? L"&crash=1" : L"") +
           L"&url=" + CefURIEncode(url, false).ToWString();
}

// ---------------------------------------------------------------------------
// Fullscreen

static void SetFullscreen(bool on) {
    if (on == g.fullscreen) return;
    if (on) {
        g.fsPrev.length = sizeof(g.fsPrev);
        GetWindowPlacement(g.hwnd, &g.fsPrev);
        if (IsZoomed(g.hwnd)) ShowWindow(g.hwnd, SW_RESTORE);
        g.fullscreen = true;
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(MonitorFromWindow(g.hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        RECT m = mi.rcMonitor;
        SetWindowPos(g.hwnd, HWND_TOP, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        g.fullscreen = false;
        SetWindowPlacement(g.hwnd, &g.fsPrev);
        SetWindowPos(g.hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    Layout();
}
static void UpdateFullscreen() { SetFullscreen(g.fsUser || g.fsElement); }

// ---------------------------------------------------------------------------
// Tabs

static void ExecCmd(Cmd cmd);
static int CreateTab(const std::wstring& url, bool activate, int at = -1);
static void CloseTab(int id);
static CefRefPtr<CefClient> MainClient();

// The find bar belongs to the tab it was opened in: it closes when another tab becomes
// active. `owner` is the tab whose search is stopped, null when that tab is gone. Callers update
// the layout afterwards.
static void HideFind(Tab* owner) {
    if (!g.findOpen) return;
    if (owner && owner->browser) owner->browser->GetHost()->StopFinding(true);
    g.findOpen = false;
}

static void RestoreTab(Tab* t);   // below: gives an unloaded tab its page back

// What follows once the strip has selected the tab that is active now. `previous` is the one that
// was active before.
static void ShowActiveTab(int previous, bool focus) {
    Tab* sel = Active();
    if (!sel) return;
    if (sel->id() != previous && previous) g.prevTabId = previous;
    if (sel->id() != previous) { HideFind(FindTab(previous)); g_kbCapturing = false; ExtPopupEvent(extpopup::Event::TabSelected); }
    sel->lastActive = GetTickCount64();
    if (sel->discarded) RestoreTab(sel);
    if (const tabs::Panes on = g.strip.SplitView())   // a split coming back: its other pane may be asleep
        if (Tab* o = FindTab(on.left == sel->id() ? on.right : on.left)) if (o->discarded) RestoreTab(o);
    if (g.fsElement) { g.fsElement = false; UpdateFullscreen(); }
    g.hoverText.clear();
    Layout();
    SendState();
    InvalidateStatus();
    ApplyBackgroundLimit();
    ApplyNetworkLimit();
    if (focus) FocusPage();
}

static void SelectTab(int id, bool focus) {
    const tabs::Change c = g.strip.Select(id);
    if (c.done) ShowActiveTab(c.previous, focus);
}

// Carries out what the strip decided: shows the tab it selected, opens the one the active
// workspace needs, or else draws the strip again.
static void Follow(const tabs::Change& c) {
    switch (c.next) {
    case tabs::Next::Show: ShowActiveTab(c.previous, true); break;
    case tabs::Next::Open: CreateTab(NEWTAB, true); break;
    case tabs::Next::Keep:
        if (c.paneRemoved) Layout();
        SendState();
        break;
    }
}

// Split view of the active tab (left) and another one (right).
static void SplitWithTab(int otherId) {
    Tab* cur = Active();
    if (!cur) return;
    if (otherId == 0) otherId = CreateTab(NEWTAB, false);
    Tab* other = FindTab(otherId);
    if (!other || other == cur) return;
    const int curId = cur->id();
    if (cur->discarded) RestoreTab(cur);
    if (other->discarded) RestoreTab(other);
    if (!g.strip.Split(curId, otherId)) return;
    g.splitStacked = false;
    g.splitRatio = 0.5;
    Layout();
    SendState();
    FocusPage();
}

static void OpenPalette(bool splitPartner);

static void ToggleSplitView() {
    if (g.strip.EndSplit()) {
        g.splitStacked = false;
        Layout();
        SendState();
        FocusPage();
        return;
    }
    Tab* cur = Active();
    if (!cur) return;
    const int curId = cur->id();
    if (g.strip.Others(curId).size() >= 2) {
        OpenPalette(true);
        return;
    }
    int otherId = g.strip.Neighbour(1);   // the next tab of the workspace, or a new one
    if (!otherId) otherId = CreateTab(NEWTAB, false);
    if (otherId && otherId != curId) SplitWithTab(otherId);
}

static void SwapSplitPanes() {
    if (!g.strip.SwapPanes()) return;
    Layout();
    SendState();
}

static void RotateSplitLayout() {
    if (!g.strip.SplitView()) return;
    g.splitStacked = !g.splitStacked;
    g.splitHover = false;
    g.splitHoverBtn = -1;
    Layout();
    SendState();
}

static LRESULT CALLBACK SplitBarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

static void UpdateSplitDropPreview(bool dragging) {
    if (!dragging || !g.hwnd || g.fullscreen) {
        g.splitDropSide = geometry::SplitDropSide::None;
        if (g.splitDropPreview) ShowWindow(g.splitDropPreview, SW_HIDE);
        return;
    }
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(g.hwnd, &pt);
    const RECT cr = ContentRect();
    const geometry::Rect gr{ cr.left, cr.top, cr.right, cr.bottom };
    const tabs::Panes curSplit = g.strip.SplitView();
    const auto side = geometry::HitTestSplitDrop(pt.x, pt.y, gr, g.dpi, (bool)curSplit, g.splitStacked, g.splitRatio);
    if (side == g.splitDropSide && (side == geometry::SplitDropSide::None || (g.splitDropPreview && IsWindowVisible(g.splitDropPreview)))) {
        return;
    }
    g.splitDropSide = side;
    if (side == geometry::SplitDropSide::None) {
        if (g.splitDropPreview) ShowWindow(g.splitDropPreview, SW_HIDE);
        return;
    }
    if (!g.splitDropPreview) {
        static bool regDrop = false;
        const HINSTANCE inst = GetModuleHandleW(nullptr);
        if (!regDrop) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = SplitBarProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetSplitDropPreview";
            RegisterClassW(&wc);
            regDrop = true;
        }
        g.splitDropPreview = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT, L"NeonNetSplitDropPreview", L"", WS_CHILD,
                                             0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
        if (g.splitDropPreview) SetLayeredWindowAttributes(g.splitDropPreview, 0, 72, LWA_ALPHA);
    }
    if (g.splitDropPreview) {
        RECT pr{};
        if (side == geometry::SplitDropSide::ReplaceLeft || side == geometry::SplitDropSide::ReplaceRight) {
            RECT leftR{}, rightR{}, divR{};
            SplitRects(cr, leftR, rightR, divR);
            pr = (side == geometry::SplitDropSide::ReplaceLeft) ? leftR : rightR;
        } else if (side == geometry::SplitDropSide::Top || side == geometry::SplitDropSide::Bottom) {
            const int midY = (cr.top + cr.bottom) / 2;
            pr = (side == geometry::SplitDropSide::Top) ? RECT{ cr.left, cr.top, cr.right, midY }
                                                        : RECT{ cr.left, midY, cr.right, cr.bottom };
        } else {
            const int midX = (cr.left + cr.right) / 2;
            pr = (side == geometry::SplitDropSide::Left) ? RECT{ cr.left, cr.top, midX, cr.bottom }
                                                         : RECT{ midX, cr.top, cr.right, cr.bottom };
        }
        SetWindowPos(g.splitDropPreview, HWND_TOP, pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top,
                     SWP_NOACTIVATE | (IsWindowVisible(g.splitDropPreview) ? 0 : SWP_SHOWWINDOW));
        InvalidateRect(g.splitDropPreview, nullptr, FALSE);
    }
}

// ---- a tab dragged out of the strip -----------------------------------------------------
// Past the strip the tab leaves it (ui/chrome.html sends 'splitdrag' 2 with the tab and where it
// is held) and a card follows the pointer. The toolbar cannot draw that card itself: the page's
// own child windows sit above it (see CreateBrowser). So the card is a layered child window of the
// frame, raised above those windows, that takes no mouse input (WS_EX_TRANSPARENT) and is painted
// row by row with per-pixel alpha for its rounded corners and shadow.
static LRESULT CALLBACK TabDragGhostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

static COLORREF SurfaceActiveCol() {   // the active tab's surface in ui/tokens.css
    return Pal().surface_active;
}

// How far a point is from the edge of a rounded rectangle: below 0 inside, above 0 outside.
static double RoundRectEdge(double x, double y, double w, double h, double r) {
    const double qx = std::fabs(x - w / 2) - (w / 2 - r);
    const double qy = std::fabs(y - h / 2) - (h / 2 - r);
    const double ax = std::max(qx, 0.0), ay = std::max(qy, 0.0);
    return std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.0) - r;
}

// Frees the card's pixels. The next drag paints them again.
static void ReleaseTabDragGhost() {
    if (g.dragGhostMem && g.dragGhostOld) SelectObject(g.dragGhostMem, g.dragGhostOld);
    if (g.dragGhostBmp) DeleteObject(g.dragGhostBmp);
    if (g.dragGhostMem) DeleteDC(g.dragGhostMem);
    g.dragGhostMem = nullptr;
    g.dragGhostBmp = nullptr;
    g.dragGhostOld = nullptr;
    g.dragGhostKey.clear();
}

static void HideTabDragGhost() {
    if (g.dragGhost) ShowWindow(g.dragGhost, SW_HIDE);
    g.dragGhostShown = false;
}

// Paints the card into the surface the window shows. Only the look matters here (the tab's title and
// the theme): the position is set on every move, so this runs once per drag, or when the title or
// the theme changes while the card is up. The surface is the card plus GhostPad() on every side, room
// for its shadow.
static int GhostPad() { return S(4); }

static bool PaintTabDragGhost(const std::wstring& title, int w, int h) {
    const int pad = GhostPad(), pw = w + 2 * pad, ph = h + 2 * pad;
    const int rad = S(8), msz = S(14), mx = pad + S(10), my = pad + (h - msz) / 2;   // the mark, cut like a tab's
    const COLORREF card = SurfaceActiveCol(), edge = Accent(), fg = TextCol();
    std::wstring key = title + L'|' + std::to_wstring(pw) + L',' + std::to_wstring(ph) + L'|' +
                       HexOfCol(card) + HexOfCol(edge) + HexOfCol(fg) + std::to_wstring((size_t)g.font);
    if (g.dragGhostMem && g.dragGhostKey == key) return true;
    ReleaseTabDragGhost();

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = pw;
    bi.bmiHeader.biHeight = -ph;   // top down, like the rows below
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = screen ? CreateCompatibleDC(screen) : nullptr;
    HBITMAP bmp = mem ? CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (screen) ReleaseDC(nullptr, screen);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        return false;
    }
    g.dragGhostMem = mem;
    g.dragGhostBmp = bmp;
    g.dragGhostOld = SelectObject(mem, bmp);
    g.dragGhostKey = std::move(key);
    memset(bits, 0, (size_t)pw * (size_t)ph * 4);   // transparent: the card and its shadow set the alpha below

    HBRUSH cb = CreateSolidBrush(card);
    HPEN bp = CreatePen(PS_SOLID, std::max(1, S(1)), edge);
    HGDIOBJ ob = SelectObject(mem, cb);
    HGDIOBJ op = SelectObject(mem, bp);
    RoundRect(mem, pad, pad, pad + w, pad + h, rad * 2, rad * 2);
    SelectObject(mem, op);
    SelectObject(mem, ob);
    DeleteObject(bp);
    DeleteObject(cb);

    POINT mark[5] = { { mx, my }, { mx + msz - S(4), my }, { mx + msz, my + S(4) }, { mx + msz, my + msz }, { mx, my + msz } };
    HBRUSH mb = CreateSolidBrush(edge);
    HGDIOBJ omb = SelectObject(mem, mb);
    HGDIOBJ omp = SelectObject(mem, GetStockObject(NULL_PEN));
    Polygon(mem, mark, 5);
    SelectObject(mem, omp);
    SelectObject(mem, omb);
    DeleteObject(mb);

    if (g.font) {
        RECT tr{ mx + msz + S(8), pad, pad + w - S(10), pad + h };
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, fg);
        HGDIOBJ of = SelectObject(mem, g.font);
        DrawTextW(mem, title.c_str(), (int)title.size(), &tr, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(mem, of);
    }

    // The alpha: the card, then a soft shadow (a larger copy of it, lower down) outside its edge.
    // The colours are premultiplied, which is what a layered window takes.
    const double ex = S(2), down = S(2);
    DWORD* px = (DWORD*)bits;
    for (int py = 0; py < ph; py++) {
        for (int pxi = 0; pxi < pw; pxi++) {
            const double cx = pxi + 0.5 - pad, cy = py + 0.5 - pad;   // from the card's top left
            double a = std::clamp(0.5 - RoundRectEdge(cx, cy, w, h, rad), 0.0, 1.0);
            if (a < 1.0) {
                const double sh = std::clamp(0.5 - RoundRectEdge(cx + ex, cy + ex - down, w + 2 * ex, h + 2 * ex, rad + ex), 0.0, 1.0);
                a = std::max(a, sh * 0.45 * (1.0 - a));
            }
            const int ai = (int)std::lround(a * 255.0);
            if (!ai) continue;
            const DWORD p = px[py * pw + pxi];
            const DWORD b = p & 0xff, gr = (p >> 8) & 0xff, r = (p >> 16) & 0xff;
            px[py * pw + pxi] = ((DWORD)ai << 24) | ((r * ai / 255) << 16) | ((gr * ai / 255) << 8) | (b * ai / 255);
        }
    }
    return true;
}

// tabId: the tab the card shows; grabX, grabY: where the pointer holds it, from its top left (CSS px).
static void UpdateTabDragGhost(int tabId, int grabX, int grabY) {
    if (!g.hwnd || g.fullscreen || IsIconic(g.hwnd)) { HideTabDragGhost(); return; }
    if (!g.dragGhost) {
        static bool regGhost = false;
        const HINSTANCE inst = GetModuleHandleW(nullptr);
        if (!regGhost) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = TabDragGhostProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetTabDragGhost";
            RegisterClassW(&wc);
            regGhost = true;
        }
        g.dragGhost = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT, L"NeonNetTabDragGhost", L"", WS_CHILD,
                                      0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
        if (!g.dragGhost) return;
    }
    Tab* t = FindTab(tabId);
    const std::wstring title = (t && !t->title.empty()) ? t->title : std::wstring(L"TAB");
    const int w = S(200), h = S(34);
    if (!PaintTabDragGhost(title, w, h)) { HideTabDragGhost(); return; }
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(g.hwnd, &pt);
    RECT cr{};
    GetClientRect(g.hwnd, &cr);
    const int gx = (int)pt.x - MulDiv(grabX, (int)g.dpi, 96), gy = (int)pt.y - MulDiv(grabY, (int)g.dpi, 96);
    const int x = std::clamp(gx, 0, std::max(0, (int)cr.right - w));
    const int y = std::clamp(gy, 0, std::max(0, (int)cr.bottom - h));
    POINT dst{ x - GhostPad(), y - GhostPad() }, src{ 0, 0 };
    SIZE sz{ w + 2 * GhostPad(), h + 2 * GhostPad() };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 230, AC_SRC_ALPHA };   // the card itself at about 90 %
    HDC screen = GetDC(nullptr);
    UpdateLayeredWindow(g.dragGhost, screen, &dst, &sz, g.dragGhostMem, &src, 0, &bf, ULW_ALPHA);
    if (screen) ReleaseDC(nullptr, screen);
    // Above the page windows and the split drop preview (which raises itself on every move), without
    // taking focus. A child window is not visible until it is shown: UpdateLayeredWindow does not do that.
    SetWindowPos(g.dragGhost, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (g.dragGhostShown ? 0 : SWP_SHOWWINDOW));
    g.dragGhostShown = true;
}

static LRESULT CALLBACK TabDragGhostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void SplitDropTab(int tabId) {
    const auto side = g.splitDropSide;
    UpdateSplitDropPreview(false);
    HideTabDragGhost();
    Tab* dragged = FindTab(tabId);
    if (!dragged) return;
    if (side == geometry::SplitDropSide::None) {   // dropped elsewhere: the dragged tab is the one to show
        if (g.strip.Active() != tabId) SelectTab(tabId, false);
        return;
    }
    if (dragged->discarded) RestoreTab(dragged);
    if (side == geometry::SplitDropSide::ReplaceLeft || side == geometry::SplitDropSide::ReplaceRight) {
        const bool isLeft = (side == geometry::SplitDropSide::ReplaceLeft);
        if (!g.strip.ReplacePane(isLeft, tabId)) return;
        Layout();
        SendState();
        SyncSplitOverlays();
        FocusPage();
        return;
    }
    Tab* cur = Active();
    if (cur == dragged) {   // the active tab itself was dragged: its partner is the tab shown before it
        Tab* prev = FindTab(g.prevTabId);
        if (!prev || prev == dragged || prev->workspace() != dragged->workspace()) return;
        cur = prev;
    }
    if (!cur) return;
    if (cur->discarded) RestoreTab(cur);
    const bool stacked = (side == geometry::SplitDropSide::Top || side == geometry::SplitDropSide::Bottom);
    const bool draggedFirst = (side == geometry::SplitDropSide::Left || side == geometry::SplitDropSide::Top);
    const int leftId = draggedFirst ? tabId : cur->id();
    const int rightId = draggedFirst ? cur->id() : tabId;
    g.splitStacked = stacked;
    g.splitRatio = 0.5;
    if (!g.strip.Split(leftId, rightId)) return;
    Layout();
    SendState();
    FocusPage();
}

// ---- the buttons on the divider of split view -------------------------------------------------
// Four buttons (swap the panes, rotate the layout, close the active pane, exit split view) in a
// pill that shows while the pointer is on the divider. The pill is a layered window of its own, not
// a child of the frame: the page browsers are child windows too and, being siblings, can cover a
// child pill, while a window owned by the frame always sits above all of its children. Every pixel
// is drawn here with its own alpha (edges, shadow and icons are anti-aliased, so it stays sharp at
// any DPI) rather than with GDI lines, which are not.
static const int SPLIT_PILL_BTNS = 4;
static const UINT_PTR TIMER_SPLIT_PILL = 1;

struct PillGeo {
    int pw = 0, ph = 0;       // the window: the pill and room for its shadow
    RECT body{};              // the pill
    RECT btn[SPLIT_PILL_BTNS]{};
};

static PillGeo SplitPillGeo() {
    PillGeo q;
    const int btn = S(28), gap = S(2), inset = S(4), room = S(10);
    const int len = SPLIT_PILL_BTNS * btn + (SPLIT_PILL_BTNS - 1) * gap + 2 * inset;
    const int thick = btn + 2 * inset;
    const int bw = g.splitStacked ? len : thick, bh = g.splitStacked ? thick : len;
    q.pw = bw + 2 * room;
    q.ph = bh + 2 * room;
    q.body = { room, room, room + bw, room + bh };
    for (int i = 0; i < SPLIT_PILL_BTNS; i++) {
        const int off = i * (btn + gap);
        const int x = q.body.left + inset + (g.splitStacked ? off : 0);
        const int y = q.body.top + inset + (g.splitStacked ? 0 : off);
        q.btn[i] = { x, y, x + btn, y + btn };
    }
    return q;
}

// Room along the divider for the pill, with some margin.
static bool SplitPillAvailable() {
    RECT l{}, r{}, d{};
    SplitRects(ContentRect(), l, r, d);
    const PillGeo q = SplitPillGeo();
    const int room = g.splitStacked ? (int)(d.right - d.left) : (int)(d.bottom - d.top);
    const int need = g.splitStacked ? (int)(q.body.right - q.body.left) : (int)(q.body.bottom - q.body.top);
    return room >= need + S(16);
}

struct Seg { double x1, y1, x2, y2; };

static void AddHead(std::vector<Seg>& v, double tx, double ty, double dx, double dy, double len, double deg) {
    const double n = std::sqrt(dx * dx + dy * dy);
    if (n <= 0) return;
    dx /= n; dy /= n;
    const double a = deg * 3.14159265358979 / 180.0;
    for (int side = -1; side <= 1; side += 2) {   // the two wings, back along the direction of the tip
        const double c = std::cos(side * a), s = std::sin(side * a);
        const double bx = -(dx * c - dy * s), by = -(dx * s + dy * c);
        v.push_back({ tx, ty, tx + bx * len, ty + by * len });
    }
}

// The line work of button i in a 16 x 16 unit box around its centre, scaled to pixels.
static std::vector<Seg> SplitPillIcon(int i) {
    std::vector<Seg> v;
    const bool st = g.splitStacked;
    auto line = [&](double x1, double y1, double x2, double y2, bool transpose) {
        if (transpose && st) { std::swap(x1, y1); std::swap(x2, y2); }
        v.push_back({ x1, y1, x2, y2 });
    };
    if (i == 0) {            // swap: two arrows, side by side or one above the other
        line(-5, -2.5, 5, -2.5, true);   line(2, -5.5, 5, -2.5, true);   line(5, -2.5, 2, 0.5, true);
        line(5, 2.5, -5, 2.5, true);     line(-2, -0.5, -5, 2.5, true);  line(-5, 2.5, -2, 5.5, true);
    } else if (i == 1) {     // rotate: an arc almost all the way round, with an arrow head
        const double R = 5.0, pi = 3.14159265358979;
        double px = 0, py = 0;
        for (int k = 0; k <= 14; k++) {
            const double th = (-50.0 + 20.0 * k) * pi / 180.0;
            const double x = R * std::cos(th), y = R * std::sin(th);
            if (k > 0) v.push_back({ px, py, x, y });
            px = x; py = y;
        }
        const double th = 230.0 * pi / 180.0;
        AddHead(v, R * std::cos(th), R * std::sin(th), -std::sin(th), std::cos(th), 3.4, 38);
    } else if (i == 2) {     // close: a cross
        line(-4, -4, 4, 4, false);
        line(4, -4, -4, 4, false);
    } else {                 // exit: a box split in two, struck through
        line(-6, -5, 6, -5, false); line(6, -5, 6, 5, false); line(6, 5, -6, 5, false); line(-6, 5, -6, -5, false);
        line(0, -5, 0, 5, true);
        line(-6.5, 6.5, 6.5, -6.5, false);
    }
    const double u = (double)S(1);
    for (Seg& s : v) { s.x1 *= u; s.y1 *= u; s.x2 *= u; s.y2 *= u; }
    return v;
}

static double SegDist(double px, double py, const Seg& s) {
    const double vx = s.x2 - s.x1, vy = s.y2 - s.y1, wx = px - s.x1, wy = py - s.y1;
    const double l2 = vx * vx + vy * vy;
    const double t = l2 > 0 ? std::clamp((wx * vx + wy * vy) / l2, 0.0, 1.0) : 0.0;
    const double dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy);
}

struct PremulPx { double r = 0, g = 0, b = 0, a = 0; };
static void OverPx(PremulPx& d, COLORREF c, double a) {
    if (a <= 0) return;
    a = std::min(a, 1.0);
    d.r = GetRValue(c) / 255.0 * a + d.r * (1 - a);
    d.g = GetGValue(c) / 255.0 * a + d.g * (1 - a);
    d.b = GetBValue(c) / 255.0 * a + d.b * (1 - a);
    d.a = a + d.a * (1 - a);
}

// Draws the pill into `bits` (premultiplied BGRA, top down), with the hovered button lit.
static void RenderSplitPill(DWORD* bits, const PillGeo& q, int hot) {
    const double bwid = q.body.right - q.body.left, bhei = q.body.bottom - q.body.top;
    const double rad = S(12), edgeW = std::max(1, S(1)), blur = S(7), down = S(3);
    const double stroke = std::max(1.5, 1.6 * S(1));
    const COLORREF fill = MenuBgCol(), edge = SecondaryAccent();
    std::vector<Seg> icons[SPLIT_PILL_BTNS];
    for (int i = 0; i < SPLIT_PILL_BTNS; i++) icons[i] = SplitPillIcon(i);
    for (int y = 0; y < q.ph; y++) {
        for (int x = 0; x < q.pw; x++) {
            const double cx = x + 0.5, cy = y + 0.5;
            PremulPx d;
            const double sh = RoundRectEdge(cx - q.body.left, cy - q.body.top - down, bwid, bhei, rad);
            OverPx(d, RGB(0, 0, 0), 0.42 * std::pow(std::clamp(1.0 - std::max(sh, 0.0) / blur, 0.0, 1.0), 2.0));
            const double e = RoundRectEdge(cx - q.body.left, cy - q.body.top, bwid, bhei, rad);
            OverPx(d, fill, std::clamp(0.5 - e, 0.0, 1.0));
            OverPx(d, edge, 0.85 * std::clamp(edgeW / 2 + 0.5 - std::fabs(e + edgeW / 2), 0.0, 1.0));
            if (e < 1.0) {
                for (int i = 0; i < SPLIT_PILL_BTNS; i++) {
                    const RECT& b = q.btn[i];
                    if (x < b.left - 2 || x >= b.right + 2 || y < b.top - 2 || y >= b.bottom + 2) continue;
                    const bool lit = (i == hot);
                    const COLORREF hi = i <= 1 ? SecondaryAccent() : Accent();
                    if (lit) {
                        const double he = RoundRectEdge(cx - b.left, cy - b.top, b.right - b.left, b.bottom - b.top, S(8));
                        OverPx(d, hi, std::clamp(0.5 - he, 0.0, 1.0));
                    }
                    const double mx = cx - (b.left + b.right) / 2.0, my = cy - (b.top + b.bottom) / 2.0;
                    double best = 1e9;
                    for (const Seg& s : icons[i]) best = std::min(best, SegDist(mx, my, s));
                    const COLORREF ink = lit ? BgCol() : (i <= 1 ? SecondaryAccent() : TextCol());
                    OverPx(d, ink, std::clamp(0.5 - (best - stroke / 2), 0.0, 1.0));
                }
            }
            auto ch = [](double v) { return (DWORD)std::lround(std::clamp(v, 0.0, 1.0) * 255.0); };
            bits[(size_t)y * q.pw + x] = (ch(d.a) << 24) | (ch(d.r) << 16) | (ch(d.g) << 8) | ch(d.b);
        }
    }
}

// Paints the pill and puts it on the divider, centred; shows it when `show`.
static void UpdateSplitPill(bool show) {
    if (!g.splitPill || !g.hwnd) return;
    const PillGeo q = SplitPillGeo();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = q.pw;
    bi.bmiHeader.biHeight = -q.ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = screen ? CreateCompatibleDC(screen) : nullptr;
    HBITMAP bmp = mem ? CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mem, bmp);
        RenderSplitPill((DWORD*)bits, q, g.splitHoverBtn);
        RECT l{}, r{}, d{};
        SplitRects(ContentRect(), l, r, d);
        POINT at{ (d.left + d.right) / 2 - q.pw / 2, (d.top + d.bottom) / 2 - q.ph / 2 };
        ClientToScreen(g.hwnd, &at);
        POINT src{ 0, 0 };
        SIZE sz{ q.pw, q.ph };
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(g.splitPill, screen, &at, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mem, old);
        if (show && !IsWindowVisible(g.splitPill)) SetWindowPos(g.splitPill, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
    if (screen) ReleaseDC(nullptr, screen);
}

// A label for the hovered button, a layered window like the pill itself: beside the pill when the
// divider is vertical, under it when it is horizontal.
static void HideSplitTip() {
    if (g.splitTip && IsWindowVisible(g.splitTip)) ShowWindow(g.splitTip, SW_HIDE);
}

static void UpdateSplitTip(int btn) {
    static constexpr const wchar_t* kTips[SPLIT_PILL_BTNS] = { L"Swap panes", L"Rotate layout", L"Close active pane", L"Exit split view" };
    if (btn < 0 || btn >= SPLIT_PILL_BTNS || !g.splitTip || !g.splitPill || !IsWindowVisible(g.splitPill)) { HideSplitTip(); return; }
    const std::wstring text = kTips[btn];
    HDC screen = GetDC(nullptr);
    HDC mem = screen ? CreateCompatibleDC(screen) : nullptr;
    if (!mem) { if (screen) ReleaseDC(nullptr, screen); return; }
    HGDIOBJ oldFont = g.font ? SelectObject(mem, g.font) : nullptr;
    RECT tr{ 0, 0, 0, 0 };
    DrawTextW(mem, text.c_str(), (int)text.size(), &tr, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    const int padX = S(10), padY = S(6), room = S(8);
    const int cw = (int)(tr.right - tr.left) + 2 * padX, ch = (int)(tr.bottom - tr.top) + 2 * padY;
    const int pw = cw + 2 * room, ph = ch + 2 * room;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = pw;
    bi.bmiHeader.biHeight = -ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp && bits) {
        HGDIOBJ oldBmp = SelectObject(mem, bmp);
        memset(bits, 0, (size_t)pw * (size_t)ph * 4);
        const COLORREF fill = MenuBgCol(), edge = SecondaryAccent();
        RECT card{ room, room, room + cw, room + ch };
        HBRUSH fb = CreateSolidBrush(fill);
        FillRect(mem, &card, fb);
        DeleteObject(fb);
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, TextCol());
        DrawTextW(mem, text.c_str(), (int)text.size(), &card, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
        // The alpha, from the shape: the rounded card, a thin edge and a soft shadow. Premultiplied.
        const double rad = S(7), edgeW = std::max(1, S(1)), blur = S(6), down = S(2);
        DWORD* px = (DWORD*)bits;
        for (int y = 0; y < ph; y++) {
            for (int x = 0; x < pw; x++) {
                const double cx = x + 0.5 - room, cy = y + 0.5 - room;
                const double e = RoundRectEdge(cx, cy, cw, ch, rad);
                const double body = std::clamp(0.5 - e, 0.0, 1.0);
                const double ring = 0.85 * std::clamp(edgeW / 2 + 0.5 - std::fabs(e + edgeW / 2), 0.0, 1.0);
                const double sh = RoundRectEdge(cx, cy - down, cw, ch, rad);
                const double shadow = 0.38 * std::pow(std::clamp(1.0 - std::max(sh, 0.0) / blur, 0.0, 1.0), 2.0) * (1.0 - body);
                const double a = body + shadow;
                if (a <= 0) { px[(size_t)y * pw + x] = 0; continue; }
                const DWORD p = px[(size_t)y * pw + x];
                const double r = ((p >> 16) & 0xff) / 255.0, gr = ((p >> 8) & 0xff) / 255.0, b = (p & 0xff) / 255.0;
                const double er = GetRValue(edge) / 255.0, eg = GetGValue(edge) / 255.0, eb = GetBValue(edge) / 255.0;
                auto ch8 = [](double v) { return (DWORD)std::lround(std::clamp(v, 0.0, 1.0) * 255.0); };
                px[(size_t)y * pw + x] = (ch8(a) << 24) | (ch8((r + (er - r) * ring) * body) << 16) |
                                         (ch8((gr + (eg - gr) * ring) * body) << 8) | ch8((b + (eb - b) * ring) * body);
            }
        }
        RECT pr{};
        GetWindowRect(g.splitPill, &pr);
        const PillGeo q = SplitPillGeo();
        const RECT b{ pr.left + q.btn[btn].left, pr.top + q.btn[btn].top, pr.left + q.btn[btn].right, pr.top + q.btn[btn].bottom };
        const int gap = S(6);
        const int cardX = g.splitStacked ? (b.left + b.right) / 2 - cw / 2 : pr.left + q.body.right + gap;
        const int cardY = g.splitStacked ? pr.top + q.body.bottom + gap : (b.top + b.bottom) / 2 - ch / 2;
        POINT at{ cardX - room, cardY - room }, src{ 0, 0 };
        SIZE sz{ pw, ph };
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(g.splitTip, screen, &at, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        SetWindowPos(g.splitTip, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SelectObject(mem, oldBmp);
    }
    if (bmp) DeleteObject(bmp);
    if (oldFont) SelectObject(mem, oldFont);
    DeleteDC(mem);
    if (screen) ReleaseDC(nullptr, screen);
}

static LRESULT CALLBACK SplitTipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void HideSplitPill() {
    HideSplitTip();
    if (!g.splitPill) return;
    KillTimer(g.splitPill, TIMER_SPLIT_PILL);
    if (IsWindowVisible(g.splitPill)) ShowWindow(g.splitPill, SW_HIDE);
    g.splitHoverBtn = -1;
    if (!g.hoverText.empty()) { g.hoverText.clear(); InvalidateStatus(); }
}

// The pill stays while the pointer is on it or on the divider.
static bool SplitPillKept() {
    POINT pt{}; GetCursorPos(&pt);
    RECT r{};
    if (g.splitPill && IsWindowVisible(g.splitPill)) {
        GetWindowRect(g.splitPill, &r);
        const PillGeo q = SplitPillGeo();
        RECT body{ r.left + q.body.left, r.top + q.body.top, r.left + q.body.right, r.top + q.body.bottom };
        if (PtInRect(&body, pt)) return true;
    }
    if (g.splitDiv && IsWindowVisible(g.splitDiv)) {
        GetWindowRect(g.splitDiv, &r);
        if (PtInRect(&r, pt)) return true;
    }
    return false;
}

static void SplitPillLeft() {   // the pointer left the divider or the pill: hide the pill unless it went to the other one
    if (g.splitPill && IsWindowVisible(g.splitPill)) SetTimer(g.splitPill, TIMER_SPLIT_PILL, 120, nullptr);
}

static LRESULT CALLBACK SplitPillProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto hit = [&](LPARAM l) {
        const POINT pt{ (short)LOWORD(l), (short)HIWORD(l) };
        const PillGeo q = SplitPillGeo();
        for (int i = 0; i < SPLIT_PILL_BTNS; i++) if (PtInRect(&q.btn[i], pt)) return i;
        return -1;
    };
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE;
    case WM_MOUSEMOVE: {
        KillTimer(hwnd, TIMER_SPLIT_PILL);
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        const int h = hit(lp);
        if (h != g.splitHoverBtn) {
            g.splitHoverBtn = h;
            UpdateSplitPill(false);
            UpdateSplitTip(h);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g.splitHoverBtn != -1) { g.splitHoverBtn = -1; UpdateSplitPill(false); }
        HideSplitTip();
        SplitPillLeft();
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SPLIT_PILL) {
            KillTimer(hwnd, TIMER_SPLIT_PILL);
            if (!SplitPillKept()) HideSplitPill();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        const int h = hit(lp);
        if (h < 0) return 0;
        HideSplitPill();
        g.splitHover = false;
        if (h == 0) SwapSplitPanes();
        else if (h == 1) RotateSplitLayout();
        else if (h == 2) { if (Tab* a = Active()) CloseTab(a->id()); }
        else ToggleSplitView();
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowSplitPill() {
    if (!g.splitPill || g.splitDragging || g.fullscreen || !g.strip.SplitView() || !SplitPillAvailable()) return;
    KillTimer(g.splitPill, TIMER_SPLIT_PILL);
    UpdateSplitPill(true);
}

static LRESULT CALLBACK SplitDimProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HBRUSH br = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(hdc, &rc, br);
        DeleteObject(br);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK SplitBarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HBRUSH br = CreateSolidBrush(Accent());
        FillRect(hdc, &rc, br);
        DeleteObject(br);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// The divider itself: a line to drag. Hovering it shows the pill of buttons (above).
static LRESULT CALLBACK SplitDivProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(BgCol());
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        HPEN dp = CreatePen(PS_SOLID, std::max(1, S(1)), g.splitDragging ? Accent() : SecondaryAccent());
        HGDIOBJ op = SelectObject(hdc, dp);
        if (g.splitStacked) {
            const int cy = (rc.top + rc.bottom) / 2;
            MoveToEx(hdc, rc.left, cy, nullptr);
            LineTo(hdc, rc.right, cy);
        } else {
            const int cx = (rc.left + rc.right) / 2;
            MoveToEx(hdc, cx, rc.top, nullptr);
            LineTo(hdc, cx, rc.bottom);
        }
        SelectObject(hdc, op);
        DeleteObject(dp);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_SETCURSOR) {
        SetCursor(LoadCursorW(nullptr, g.splitStacked ? IDC_SIZENS : IDC_SIZEWE));
        return TRUE;
    }
    if (msg == WM_MOUSEMOVE) {
        if (g.splitDragging && g.strip.SplitView()) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(g.hwnd, &pt);
            RECT c = ContentRect();
            if (g.splitStacked) {
                int h = std::max(1, (int)(c.bottom - c.top));
                g.splitRatio = geometry::ClampSplitRatio((double)(pt.y - c.top) / (double)h, h, g.dpi, 160);
            } else {
                int w = std::max(1, (int)(c.right - c.left));
                g.splitRatio = geometry::ClampSplitRatio((double)(pt.x - c.left) / (double)w, w, g.dpi);
            }
            Layout();
            return 0;
        }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        if (!g.splitHover) {
            g.splitHover = true;
            g.hoverText = L"Drag to resize, double-click to reset 50/50";
            InvalidateStatus();
        }
        if (g.splitPill && IsWindowVisible(g.splitPill)) KillTimer(g.splitPill, TIMER_SPLIT_PILL);
        else ShowSplitPill();
        return 0;
    }
    if (msg == WM_MOUSELEAVE) {
        g.splitHover = false;
        if (!SplitPillKept()) { g.hoverText.clear(); InvalidateStatus(); }
        SplitPillLeft();
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        g.splitDragging = true;
        g.splitHover = false;
        HideSplitPill();
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    if (msg == WM_LBUTTONDBLCLK) {
        g.splitDragging = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        g.splitRatio = geometry::ResetSplitRatio();
        Layout();
        return 0;
    }
    if (msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) {
        if (g.splitDragging) {
            g.splitDragging = false;
            if (msg == WM_LBUTTONUP) ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void EnsureSplitOverlays() {
    if (!g.hwnd) return;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!g.splitDim) {
        static bool regDim = false;
        if (!regDim) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = SplitDimProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetSplitDim";
            RegisterClassW(&wc);
            regDim = true;
        }
        g.splitDim = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT, L"NeonNetSplitDim", L"", WS_CHILD,
                                     0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
        if (g.splitDim) SetLayeredWindowAttributes(g.splitDim, 0, 42, LWA_ALPHA);
    }
    if (!g.splitActiveBar) {
        static bool regBar = false;
        if (!regBar) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = SplitBarProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetSplitBar";
            RegisterClassW(&wc);
            regBar = true;
        }
        g.splitActiveBar = CreateWindowExW(WS_EX_TRANSPARENT, L"NeonNetSplitBar", L"", WS_CHILD,
                                           0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
    }
    if (!g.splitDiv) {
        static bool regDiv = false;
        if (!regDiv) {
            WNDCLASSW wc{};
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = SplitDivProc;
            wc.hInstance = inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEWE);
            wc.lpszClassName = L"NeonNetSplitDiv";
            RegisterClassW(&wc);
            regDiv = true;
        }
        g.splitDiv = CreateWindowExW(0, L"NeonNetSplitDiv", L"", WS_CHILD,
                                     0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
    }
    if (!g.splitPill) {
        static bool regPill = false;
        if (!regPill) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = SplitPillProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetSplitPill";
            RegisterClassW(&wc);
            regPill = true;
        }
        g.splitPill = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"NeonNetSplitPill", L"", WS_POPUP,
                                      0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);   // owned by the frame: above all its child windows
    }
    if (!g.splitTip) {
        static bool regTip = false;
        if (!regTip) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = SplitTipProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"NeonNetSplitTip";
            RegisterClassW(&wc);
            regTip = true;
        }
        g.splitTip = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT, L"NeonNetSplitTip", L"", WS_POPUP,
                                     0, 0, 0, 0, g.hwnd, nullptr, inst, nullptr);
    }
}

static void SyncSplitOverlays() {
    if (!g.hwnd) return;
    const tabs::Panes split = g.strip.SplitView();
    if (!split || g.fullscreen) {
        g.splitHover = false;
        g.splitHoverBtn = -1;
        if (g.splitDim) ShowWindow(g.splitDim, SW_HIDE);
        if (g.splitActiveBar) ShowWindow(g.splitActiveBar, SW_HIDE);
        if (g.splitDiv) ShowWindow(g.splitDiv, SW_HIDE);
        HideSplitPill();
        return;
    }
    EnsureSplitOverlays();
    RECT leftR{}, rightR{}, divR{};
    SplitRects(ContentRect(), leftR, rightR, divR);
    const bool rightActive = (g.strip.Active() == split.right);
    const RECT actR = rightActive ? rightR : leftR;
    const RECT inactR = rightActive ? leftR : rightR;
    if (g.splitDim) {
        if (inactR.right > inactR.left && inactR.bottom > inactR.top) {
            SetWindowPos(g.splitDim, HWND_TOP, inactR.left, inactR.top, inactR.right - inactR.left, inactR.bottom - inactR.top,
                         SWP_NOACTIVATE | (IsWindowVisible(g.splitDim) ? 0 : SWP_SHOWWINDOW));
            InvalidateRect(g.splitDim, nullptr, FALSE);
        } else {
            ShowWindow(g.splitDim, SW_HIDE);
        }
    }
    if (g.splitActiveBar) {
        const int barH = std::max(2, S(2));
        if (actR.right > actR.left && actR.bottom > actR.top) {
            SetWindowPos(g.splitActiveBar, HWND_TOP, actR.left, actR.top, actR.right - actR.left, std::min((int)(actR.bottom - actR.top), barH),
                         SWP_NOACTIVATE | (IsWindowVisible(g.splitActiveBar) ? 0 : SWP_SHOWWINDOW));
            InvalidateRect(g.splitActiveBar, nullptr, FALSE);
        } else {
            ShowWindow(g.splitActiveBar, SW_HIDE);
        }
    }
    if (g.splitDiv) {
        // The strip the pointer must be on to show the buttons: a little wider than the gap itself.
        const int divW = std::max(0, (int)(divR.right - divR.left)), divH = std::max(0, (int)(divR.bottom - divR.top));
        const int hit = S(6);
        const int dw = g.splitStacked ? divW : std::max(divW, hit), dh = g.splitStacked ? std::max(divH, hit) : divH;
        const int x = (divR.left + divR.right) / 2 - dw / 2, y = (divR.top + divR.bottom) / 2 - dh / 2;
        if (dw > 0 && dh > 0) {
            SetWindowPos(g.splitDiv, HWND_TOP, x, y, dw, dh, SWP_NOACTIVATE | (IsWindowVisible(g.splitDiv) ? 0 : SWP_SHOWWINDOW));
            InvalidateRect(g.splitDiv, nullptr, FALSE);
        } else {
            ShowWindow(g.splitDiv, SW_HIDE);
        }
    }
    if (g.splitPill && IsWindowVisible(g.splitPill)) UpdateSplitPill(false);   // the layout moved: follow the divider
}

static CefWindowInfo ChildInfo(const RECT& r) {
    CefWindowInfo wi;
    wi.SetAsChild(g.hwnd, CefRect(r.left, r.top, r.right - r.left, r.bottom - r.top));
    return wi;
}

static CefBrowserSettings BrowserSettings(bool webTab = false) {
    CefBrowserSettings s;
    s.background_color = CefBgCol();
    // Our browsers are Chrome style, which brings Chromium's own bubbles. NeonNet shows the
    // link under the mouse and the zoom level in its status bar, so these would be shown twice.
    s.chrome_status_bubble = STATE_DISABLED;
    s.chrome_zoom_bubble = STATE_DISABLED;
    if (webTab && settings::Number(Setting::MinFontSize) > 0) s.minimum_font_size = settings::Number(Setting::MinFontSize);
    return s;
}

// A new tab in the active workspace, with its browser. at: position in the tab strip, or -1 for
// right after the active tab. Returns its id, 0 when there is no such tab afterwards.
static int CreateTab(const std::wstring& url, bool activate, int at) {
    auto tab = std::make_unique<Tab>();
    tab->url = url;
    tab->lastActive = GetTickCount64();
    if (activate) HideFind(Active());
    const int id = g.strip.Open(std::move(tab), activate, at);

    g.creatingTab = id;
    CefRefPtr<CefBrowser> b = CefBrowserHost::CreateBrowserSync(ChildInfo(ContentRect()), MainClient(),
        url.empty() ? NEWTAB : url, BrowserSettings(true), nullptr, g.reqCtx);
    g.creatingTab = 0;
    Tab* t = FindTab(id);
    if (!b) { if (t) CloseTab(id); return 0; }
    if (t && !t->browser) t->browser = b;
    Layout();
    SendState();
    if (activate) FocusPage();
    return FindTab(id) ? id : 0;
}

// A tab unloaded by the performance panel gets a browser again, showing the address it had.
static void RestoreTab(Tab* t) {
    if (!t || !t->discarded || t->browser) return;
    t->discarded = false; t->loading = true; t->pid = 0; t->netEnabled = false; t->netLimitKB = -1;
    std::wstring url = DisplayUrl(t);
    g.creatingTab = t->id();
    CefRefPtr<CefBrowser> b = CefBrowserHost::CreateBrowserSync(ChildInfo(ContentRect()), MainClient(),
        url.empty() ? NEWTAB : url, BrowserSettings(true), nullptr, g.reqCtx);
    g.creatingTab = 0;
    if (b && !t->browser) t->browser = b;
}

static void CloseTab(int id) {
    Tab* t = FindTab(id);
    if (!t) return;
    if (t->browser && !g.closing) {
        // Ask the browser first: a beforeunload prompt lets the user choose Stay, in which case
        // OnBeforeClose never fires and the tab must stay intact and visible.
        t->browser->GetHost()->CloseBrowser(false);
        return;
    }
    const tabs::Closed closed = g.strip.Close(id);   // holds the tab until this function ends
    t = static_cast<Tab*>(closed.tab.get());
    if (!t) return;
    if (!g.closing) {
        std::wstring u = DisplayUrl(t);
        if (!u.empty() && u.rfind(NEWTAB, 0) != 0 && u.rfind(L"data:", 0) != 0) {
            g.closed.push_back({ u, closed.index, t->pinned(), t->workspace() });
            if (g.closed.size() > 25) g.closed.erase(g.closed.begin());
        }
    }
    Follow(closed.change);
}

static void SetPinned(int id, bool pin) {
    if (g.strip.SetPinned(id, pin)) SendState();
}

// Drag and drop in the tab strip.
static void MoveTab(int id, int visTo) {
    if (g.strip.Move(id, visTo)) SendState();   // also when nothing moved: the strip then snaps back to the real order
}

static void SwitchWorkspace(int wsId) {
    const tabs::Change c = g.strip.SwitchWorkspace(wsId);
    if (!c.done) return;
    SaveWorkspaces();
    Follow(c);
}

// moveTabId: a tab that goes to the new workspace (0: none). The new one is switched to.
static void CreateWorkspace(std::wstring name, std::wstring icon, std::wstring color, int moveTabId = 0) {
    if (!g.strip.CanAddWorkspace()) return;
    const session::Look look = session::CleanLook(std::move(name), std::move(icon), std::move(color));
    tabs::Workspace w;   // an empty icon or colour keeps the default look
    w.name = look.name.empty() ? L"WS " + std::to_wstring(g.strip.NextWorkspaceId()) : look.name;
    if (!look.icon.empty()) w.icon = look.icon;
    if (!look.color.empty()) w.color = look.color;
    const tabs::Change c = g.strip.AddWorkspace(std::move(w), moveTabId);
    SaveWorkspaces();
    Follow(c);
}

static void UpdateWorkspace(int wsId, std::wstring name, std::wstring icon, std::wstring color) {
    const session::Look look = session::CleanLook(std::move(name), std::move(icon), std::move(color));
    if (!g.strip.UpdateWorkspace(wsId, look.name, look.icon, look.color)) return;
    SaveWorkspaces();
    SendState();
}

static void MoveTabToWorkspace(int tabId, int wsId) {
    const tabs::Change c = g.strip.MoveToWorkspace(tabId, wsId);
    if (!c.done) return;
    Follow(c);
    if (c.paneRemoved) { ApplyBackgroundLimit(); ApplyNetworkLimit(); }   // it is a background tab now
}

static void DeleteWorkspace(int wsId) {
    const tabs::Change c = g.strip.DeleteWorkspace(wsId);
    if (!c.done) return;
    SaveWorkspaces();
    Follow(c);
}

// ---------------------------------------------------------------------------
// Shutdown: close every browser, quit the CEF loop once the last one is gone.

static size_t OpenBrowsers();
static void MaybeFinishClose() {
    if (g.closing && OpenBrowsers() == 0 && g.devtools == 0) {
        // Post it: destroying the window from inside OnBeforeClose crashes libcef while the loop unwinds.
        static bool posted = false; if (!posted) { posted = true; PostMessageW(g.hwnd, WM_APP_FINISH, 0, 0); }
    }
}

// ---------------------------------------------------------------------------
// CEF client (shared by the chrome UI browser and all tab browsers)

// The tools' own "Dock side" menu (the three dots) reports a choice to the embedder with
// DevToolsHost.sendMessageToEmbedder({method:'setPreference', params:['currentDockState','"right"']}). This
// wrapper passes it on as a console message that DevToolsClient::OnConsoleMessage turns into the new position.
static const char DEVTOOLS_DOCK_JS[] =
    "(function(){var d=window.DevToolsHost;if(!d||d.__nnDock)return;d.__nnDock=1;var o=d.sendMessageToEmbedder;"
    "d.sendMessageToEmbedder=function(m){try{var j=JSON.parse(m);"
    // the tools' own X button asks the embedder to close "the window"; here that would close the whole browser
    "if(j.method==='closeWindow'){console.log('__NN_CLOSE__');return;}"
    "if(j.method==='setPreference'&&j.params&&j.params[0]==='currentDockState')console.log('__NN_DOCK__'+JSON.parse(j.params[1]));"
    // where the tools leave room for the page (CSS pixels from their own top left corner)
    "else if(j.method==='setInspectedPageBounds'&&j.params&&j.params[0]){var b=j.params[0];console.log('__NN_BOUNDS__'+b.x+','+b.y+','+b.width+','+b.height);}}catch(e){}"
    "return o.apply(this,arguments);};"
    // The tools remember their own last dock side, which is not necessarily the one NeonNet wants (or knows):
    // tell them where they are meant to be once they are ready.
    "var want=window.__nnWant,n=0;if(want)import('devtools://devtools/bundled/ui/legacy/legacy.js').then(function(m){"
    "(function t(){try{var c=m.DockController.DockController.instance();if(c.dockSide()!==want)c.setDockSide(want);setTimeout(function(){console.log('__NN_READY__');},300);}"
    "catch(e){if(++n<40)setTimeout(t,250);else console.log('__NN_READY__');}})();"
    "}).catch(function(){console.log('__NN_READY__');});"
    "})();";

static void LaunchIncognito(const std::wstring& url);

// Intercept Chromium tab/window dispositions (middle-click, Ctrl+click, noopener links, PDF viewer links,
// DevTools links) so they always open inside NeonNet instead of spawning a stray Chromium window.
static bool HandleOpenDisposition(const CefString& target_url, cef_window_open_disposition_t disp, bool isUi) {
    if (g.closing || disp == CEF_WOD_IGNORE_ACTION) return true;
    if (disp == CEF_WOD_CURRENT_TAB) return isUi;
    if (disp == CEF_WOD_SAVE_TO_DISK || disp == CEF_WOD_NEW_PICTURE_IN_PICTURE) return false;
    std::wstring u = target_url.ToWString();
    if (disp == CEF_WOD_OFF_THE_RECORD) {
        if (!u.empty()) { if (g.incognito) CreateTab(u, true, -1); else LaunchIncognito(u); }
        return true;
    }
    if (!u.empty()) CreateTab(u, disp != CEF_WOD_NEW_BACKGROUND_TAB, -1);
    return true;
}

static bool HandleShortcutKey(bool ctrl, bool shift, bool alt, bool repeat, int vk);

class DevToolsClient : public CefClient, public CefLifeSpanHandler, public CefKeyboardHandler, public CefLoadHandler, public CefDisplayHandler, public CefRequestHandler {
public:
    explicit DevToolsClient(int tabId) : tabId_(tabId) {}
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefKeyboardHandler> GetKeyboardHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString& target_url,
                       const CefString&, CefLifeSpanHandler::WindowOpenDisposition disp, bool, const CefPopupFeatures&,
                       CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&,
                       CefRefPtr<CefDictionaryValue>&, bool*) override {
        return HandleOpenDisposition(target_url, disp == CEF_WOD_CURRENT_TAB ? CEF_WOD_NEW_FOREGROUND_TAB : disp, true);
    }
    bool OnOpenURLFromTab(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString& target_url,
                          CefRequestHandler::WindowOpenDisposition target_disposition, bool) override {
        return HandleOpenDisposition(target_url, target_disposition, true);
    }
    void OnLoadEnd(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, int) override {
        if (!frame->IsMain()) return;
        // Some of the tools' features (the device toolbar) exist only when their address says "can_dock=true",
        // which an embedded window does not get: load the same address once more with it. The script below runs
        // after that load.
        std::string url = frame->GetURL().ToString();
        if (url.rfind("devtools://", 0) == 0 && url.find("can_dock=") == std::string::npos) {
            frame->LoadURL(url + (url.find('?') == std::string::npos ? "?" : "&") + "can_dock=true");
            return;
        }
        Tab* t = FindTab(tabId_);
        static const char* SIDES[] = { "bottom", "right", "left", "undocked" };
        std::string js = std::string("window.__nnWant='") + SIDES[t ? t->devDock : 3] + "';" + DEVTOOLS_DOCK_JS;
        frame->ExecuteJavaScript(js, "devtools://neonnet-dock", 0);
    }
    bool OnConsoleMessage(CefRefPtr<CefBrowser>, cef_log_severity_t, const CefString& message, const CefString&, int) override {
        std::wstring m = message.ToWString();
        if (m.rfind(L"__NN_BOUNDS__", 0) == 0) {
            wchar_t* p = &m[13];
            double v[4];
            for (int i = 0; i < 4; i++) { wchar_t* e; v[i] = wcstod(p, &e); if (e == p) return true; p = *e ? e + 1 : e; }
            Tab* t = FindTab(tabId_);
            if (!t || !t->dev || g.closing) return true;
            double sc = g.dpi / 96.0;
            RECT h = { (LONG)lround(v[0] * sc), (LONG)lround(v[1] * sc), (LONG)lround((v[0] + v[2]) * sc), (LONG)lround((v[1] + v[3]) * sc) };
            if (h.right <= h.left || h.bottom <= h.top) return true;
            if (!t->devHoleSet || memcmp(&h, &t->devHole, sizeof(RECT)) != 0) { t->devHole = h; t->devHoleSet = true; Layout(); }
            return true;
        }
        if (m == L"__NN_READY__") { ready_ = true; return true; }
        if (m == L"__NN_CLOSE__") {   // the X button of the tools: close only them
            Tab* t = FindTab(tabId_);
            if (t && t->browser && t->dev && !g.closing) { t->browser->GetHost()->CloseDevTools(); FocusPage(); }
            return true;
        }
        if (m.rfind(L"__NN_DOCK__", 0) != 0) return false;
        if (!ready_) return true;   // what the tools report while they start up is their own old choice, not a new one
        std::wstring side = m.substr(11);
        int nd = side == L"bottom" ? 0 : side == L"right" ? 1 : side == L"left" ? 2 : side == L"undocked" ? 3 : -1;
        Tab* t = FindTab(tabId_);
        if (nd < 0 || !t || !t->dev || nd == t->devDock || g.closing) return true;
        settings::SetNumber(Setting::DevDock, nd);   // the next tools open where this choice put them
        if ((nd == 3) != (t->devDock == 3)) {   // to or from a window of its own: reopen, the kind of host window changes
            t->devReopen = true;
            t->browser->GetHost()->CloseDevTools();
        } else { t->devDock = nd; Layout(); }
        return true;
    }
    // The developer tools are a Chromium page: without this, Chromium would answer window shortcuts itself
    // (Ctrl+Shift+N would open a Chromium window). Only the shortcuts the tools do not use themselves are taken;
    // the rest (Ctrl+F, Ctrl+P, Ctrl+Shift+P, Ctrl+Shift+M, zoom ...) stay with the tools.
    bool OnPreKeyEvent(CefRefPtr<CefBrowser>, const CefKeyEvent& e, CefEventHandle, bool*) override {
        if (e.type != KEYEVENT_RAWKEYDOWN) return false;
        bool ctrl = (e.modifiers & EVENTFLAG_CONTROL_DOWN) != 0, shift = (e.modifiers & EVENTFLAG_SHIFT_DOWN) != 0;
        bool alt = (e.modifiers & EVENTFLAG_ALT_DOWN) != 0, repeat = (e.modifiers & EVENTFLAG_IS_REPEAT) != 0;
        const commands::Action a = commands::OnKey(commands::Where::DevTools, ctrl, shift, alt, repeat, e.windows_key_code);
        if (a.kind != commands::Action::Run) return false;
        ExecCmd(a.id);
        return true;
    }
    void OnAfterCreated(CefRefPtr<CefBrowser> b) override {
        g.devtools++;
        if (Tab* t = FindTab(tabId_)) { t->dev = b; Layout(); }
    }
    void OnBeforeClose(CefRefPtr<CefBrowser>) override {
        g.devtools--;
        if (Tab* t = FindTab(tabId_)) {
            t->dev = nullptr; t->devHoleSet = false;
            if (!g.closing) Layout();
            if (t->devReopen) { t->devReopen = false; if (!g.closing) PostMessageW(g.hwnd, WM_APP_DEVOPEN, (WPARAM)t->id(), 0); }
        }
        MaybeFinishClose();
    }
private:
    int tabId_;
    bool ready_ = false;   // the tools have been told where they are: from now on a dock message is the user's choice
    IMPLEMENT_REFCOUNTING(DevToolsClient);
};

// Opens (or, when already open, shows and points at an element of) the developer tools of a tab,
// docked in the NeonNet window below the page.
static void OpenDevTools(Tab* t, CefPoint at) {
    if (!t || !t->browser) return;
    if (!t->dev) {
        t->devDock = settings::Number(Setting::DevDock);
        // Tell the tools where they are, so their Dock side menu marks the right choice (they would start as "undocked")
        if (CefRefPtr<CefRequestContext> ctx = t->browser->GetHost()->GetRequestContext()) {
            CefRefPtr<CefValue> cur = ctx->GetPreference("devtools.preferences");
            CefRefPtr<CefDictionaryValue> d = cur && cur->GetType() == VTYPE_DICTIONARY ? cur->GetDictionary()->Copy(false) : CefDictionaryValue::Create();
            static const char* SIDES[] = { "\"bottom\"", "\"right\"", "\"left\"", "\"undocked\"" };
            d->SetString("currentDockState", SIDES[t->devDock]);
            CefRefPtr<CefValue> nv = CefValue::Create();
            nv->SetDictionary(d);
            CefString err;
            ctx->SetPreference("devtools.preferences", nv, err);
        }
    }
    CefWindowInfo wi;
    if (t->devDock == 3) wi.SetAsPopup(nullptr, "NeonNet DevTools");
    else {
        RECT r = ContentRect();   // the tools fill the whole page area and leave a hole for the page (see Layout)
        wi.SetAsChild(g.hwnd, CefRect(r.left, r.top, r.right - r.left, r.bottom - r.top));
    }
    t->browser->GetHost()->ShowDevTools(wi, new DevToolsClient(t->id()), CefBrowserSettings(), at);
}

// A right-click menu taken over from Chromium: its rows, and the callback that gets the choice.
struct CtxMenu {
    CefRefPtr<CefRunContextMenuCallback> callback;
    std::vector<MenuItem> items;
    POINT at{};
};

// "&Back" -> "Back" (the "&" marks a keyboard mnemonic; "&&" is a literal ampersand), and
// "Back\tAlt+Left" -> "Back".
static std::wstring CleanMenuLabel(const std::wstring& in) {
    std::wstring s = in.substr(0, in.find(L'\t')), o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == L'&') { if (i + 1 < s.size() && s[i + 1] == L'&') { o += L'&'; i++; } continue; }
        o += s[i];
    }
    if (o.size() > 56) { o.resize(55); o += L"\x2026"; }
    return o;
}

static std::wstring AcceleratorText(CefRefPtr<CefMenuModel> m, size_t i) {
    int key = 0; bool shift = false, ctrl = false, alt = false;
    if (!m->GetAcceleratorAt(i, key, shift, ctrl, alt) || !key) return {};
    std::wstring k;
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) k = std::wstring(1, (wchar_t)key);
    else if (key >= VK_F1 && key <= VK_F12) k = L"F" + std::to_wstring(key - VK_F1 + 1);
    else switch (key) {
        case VK_LEFT: k = L"Left"; break;
        case VK_RIGHT: k = L"Right"; break;
        case VK_DELETE: k = L"Del"; break;
        case VK_RETURN: k = L"Enter"; break;
        default: return {};
    }
    return std::wstring(ctrl ? L"Ctrl+" : L"") + (alt ? L"Alt+" : L"") + (shift ? L"Shift+" : L"") + k;
}

// Chromium's own items that open a new tab or window would open a stray Chromium window (its
// commands know nothing about NeonNet's tabs), or lead to Chromium pages and Google services.
// NeonNet adds its own versions of the useful ones (see OnBeforeContextMenu); these are hidden.
static bool ReplacedByNeonNet(const std::wstring& label) {
    std::wstring l = label;
    for (auto& c : l) c = (wchar_t)towlower(c);
    static const wchar_t* exact[] = {
        L"open link in new tab", L"open link in new window", L"open link in incognito window",
        L"open image in new tab", L"open video in new tab", L"open audio in new tab", L"view page source", L"inspect",
        L"language settings", L"cast\x2026", L"cast...",
        L"import passwords",           // opens Chromium's password manager
        L"use enhanced spell check",   // a Google service
    };
    for (auto* e : exact) if (l == e) return true;
    return l.rfind(L"search ", 0) == 0 || l.rfind(L"create qr", 0) == 0 || l.rfind(L"send to your", 0) == 0 ||
           l.rfind(L"copy link to highlight", 0) == 0;
}

// Copy a Chromium menu model into rows.
static void AppendMenuModel(CefRefPtr<CefMenuModel> m, std::vector<MenuItem>& out, int depth) {
    for (size_t i = 0; i < m->GetCount(); i++) {
        if (!m->IsVisibleAt(i)) continue;
        cef_menu_item_type_t type = m->GetTypeAt(i);
        if (type == MENUITEMTYPE_SEPARATOR) { out.push_back(MenuItem()); continue; }
        MenuItem it;
        it.text = CleanMenuLabel(m->GetLabelAt(i).ToWString());
        if (it.text.empty()) continue;
        // Submenus (spell check languages, writing direction) are not offered: they are long, and
        // some lead to Chromium settings pages.
        if (type == MENUITEMTYPE_SUBMENU) continue;
        it.cmd = m->GetCommandIdAt(i);
        if (!it.cmd) continue;
        bool ours = it.cmd >= MENU_OPEN_LINK_TAB && it.cmd <= MENU_COPY_CLEAN_LINK;   // added in OnBeforeContextMenu
        if (!ours && ReplacedByNeonNet(it.text)) continue;
        it.disabled = !m->IsEnabledAt(i);
        it.checked = (type == MENUITEMTYPE_CHECK || type == MENUITEMTYPE_RADIO) && m->IsCheckedAt(i);
        it.keys = AcceleratorText(m, i);
        out.push_back(std::move(it));
    }
    if (depth == 0) {   // no separator first, last or twice in a row
        std::vector<MenuItem> t;
        for (auto& r : out) { if (!r.cmd && (t.empty() || !t.back().cmd)) continue; t.push_back(std::move(r)); }
        while (!t.empty() && !t.back().cmd) t.pop_back();
        out = std::move(t);
    }
}

static std::vector<CefRefPtr<CefBrowser>> g_all;   // every live browser we own (for shutdown)
static size_t OpenBrowsers() { return g_all.size(); }

// ---------------------------------------------------------------------------
// Tracker and ad blocking
//
// ui/blocklist.txt (embedded) lists advertising and tracking domains. webrules.h decides which
// requests are cancelled; here the list is read from the resource and the cancelled ones are counted.

static void LoadBlocklistAsync() {
    if (webrules::BlocklistReady()) return;
    std::thread([] {
        webrules::LoadBlocklist([](std::string& text) { return LoadUi(IDR_BLOCKLIST, text); });
    }).detach();
}

struct TabBlockStats {
    int ads = 0, trackers = 0;
    std::vector<std::string> trackerHosts;
    std::vector<std::string> adHosts;
};
static std::mutex g_blockMu;
static std::map<int, TabBlockStats> g_tabBlocks;

static std::string ActiveShieldSiteUtf8(Tab* a) {
    if (!a) return {};
    const std::string host = WebHost(DisplayUrl(a));
    return std::string(SiteOf(host));
}

static std::wstring ShieldJsonForTab(Tab* a) {
    std::string site = ActiveShieldSiteUtf8(a);
    int bid = (a && a->browser) ? a->browser->GetIdentifier() : 0;
    bool adsEx = false, trkEx = false;
    int ads = 0, trk = 0;
    std::vector<std::string> trkList;
    adsEx = sites::Excepted(sites::List::Ads, site);
    trkEx = sites::Excepted(sites::List::Trackers, site);
    {
        std::lock_guard<std::mutex> lk(g_blockMu);
        if (bid) {
            auto it = g_tabBlocks.find(bid);
            if (it != g_tabBlocks.end()) {
                ads = it->second.ads;
                trk = it->second.trackers;
                trkList = it->second.trackerHosts;
            }
        }
    }
    chromestate::ShieldView v;
    v.adsOn = On(Setting::BlockAds);
    v.trackersOn = On(Setting::BlockTrackers);
    v.host = Wide(site);
    v.siteAdsOff = adsEx;
    v.siteTrackersOff = trkEx;
    v.ads = ads;
    v.trackers = trk;
    for (const std::string& host : trkList) v.trackerList.push_back(Wide(host));
    return chromestate::ShieldJson(v);
}

class BlockHandler : public CefResourceRequestHandler {
public:
    BlockHandler(bool isTracker, std::string host) : isTracker_(isTracker), host_(std::move(host)) {}
    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, CefRefPtr<CefCallback>) override {
        g.blockedCount++;
        if (browser) {
            int bid = browser->GetIdentifier();
            std::lock_guard<std::mutex> lk(g_blockMu);
            auto& st = g_tabBlocks[bid];
            if (isTracker_) {
                st.trackers++;
                if (st.trackerHosts.size() < 40 && std::find(st.trackerHosts.begin(), st.trackerHosts.end(), host_) == st.trackerHosts.end()) {
                    st.trackerHosts.push_back(host_);
                }
            } else {
                st.ads++;
                if (st.adHosts.size() < 40 && std::find(st.adHosts.begin(), st.adHosts.end(), host_) == st.adHosts.end()) {
                    st.adHosts.push_back(host_);
                }
            }
        }
        return RV_CANCEL;
    }
private:
    bool isTracker_;
    std::string host_;
    IMPLEMENT_REFCOUNTING(BlockHandler);
};

class StrictReferrerHandler : public CefResourceRequestHandler {
public:
    explicit StrictReferrerHandler(std::string refOrigin) : refOrigin_(std::move(refOrigin)) {}
    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override {
        request->SetReferrer(refOrigin_, REFERRER_POLICY_ORIGIN);
        CefRequest::HeaderMap hdrs;
        request->GetHeaderMap(hdrs);
        bool changed = false;
        for (auto it = hdrs.begin(); it != hdrs.end(); ++it) {
            std::string k = it->first.ToString();
            for (auto& c : k) c = (char)tolower((unsigned char)c);
            if (k == "referer") {
                it->second = refOrigin_;
                changed = true;
            }
        }
        if (changed) request->SetHeaderMap(hdrs);
        return RV_CONTINUE;
    }
private:
    std::string refOrigin_;
    IMPLEMENT_REFCOUNTING(StrictReferrerHandler);
};

// A request as webrules asks about it, for the length of one call.
class RequestOfBrowser : public webrules::RequestFacts {
public:
    RequestOfBrowser(CefRefPtr<CefBrowser>& browser, CefRefPtr<CefRequest>& request) : browser_(browser), request_(request) {}
    std::string PageAddress() override {
        std::string first = request_->GetFirstPartyForCookies().ToString();
        if (!first.empty()) return first;
        return browser_->GetMainFrame() ? browser_->GetMainFrame()->GetURL().ToString() : "";
    }
    std::string Referrer() override { return request_->GetReferrerURL().ToString(); }
private:
    CefRefPtr<CefBrowser>& browser_;
    CefRefPtr<CefRequest>& request_;
};

static void ApplyCookiePrefs() {
    auto apply = [](CefRefPtr<CefRequestContext> ctx) {
        if (!ctx) return;
        CefRefPtr<CefValue> v = CefValue::Create();
        v->SetInt(On(Setting::Block3pCookies) ? 1 : 0);
        CefString err;
        ctx->SetPreference("profile.cookie_controls_mode", v, err);
    };
    apply(CefRequestContext::GetGlobalContext());
    if (g.reqCtx) apply(g.reqCtx);
}

static void ApplyCookie3pException(const std::string& site, bool allow) {
    if (site.empty()) return;
    auto setFor = [&](CefRefPtr<CefRequestContext> ctx) {
        if (!ctx) return;
        cef_content_setting_values_t val = allow ? CEF_CONTENT_SETTING_VALUE_ALLOW : CEF_CONTENT_SETTING_VALUE_DEFAULT;
        const std::string host = site.find(':') != std::string::npos ? "[" + site + "]" : site;   // IPv6
        ctx->SetContentSetting(CefString(), "https://" + host + "/", CEF_CONTENT_SETTING_TYPE_COOKIES, val);
        ctx->SetContentSetting(CefString(), "http://" + host + "/", CEF_CONTENT_SETTING_TYPE_COOKIES, val);
    };
    setFor(CefRequestContext::GetGlobalContext());
    if (g.reqCtx) setFor(g.reqCtx);
}

// Loads an address in a tab, from a task (not from inside the browser's own callback).
class NavTask : public CefTask {
public:
    NavTask(int tabId, std::wstring url) : id_(tabId), url_(std::move(url)) {}
    void Execute() override {
        Tab* t = FindTab(id_);
        if (t && t->browser) t->browser->GetMainFrame()->LoadURL(url_);
    }
private:
    int id_; std::wstring url_;
    IMPLEMENT_REFCOUNTING(NavTask);
};

static void CopyTextToClipboard(const std::wstring& text) {
    if (!OpenClipboard(g.hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(h)) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
        }
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
}

static void ShowNotice(const std::wstring& text);

static void CopyCleanUrlToClipboard(const std::wstring& url) {
    const auto [cleaned, removed] = webrules::StripTrackingParams(url);
    if (removed > 0) g.strippedCount += removed;
    CopyTextToClipboard(cleaned);
    ShowNotice(removed > 0
        ? (L"COPIED CLEAN LINK (-" + std::to_wstring(removed) + L" TRACKER" + (removed == 1 ? L"" : L"S") + L")")
        : L"COPIED LINK (ALREADY CLEAN)");
}

// NeonNet's context menu ids, in the module's terms (the enum near the top keeps the numbers).
static int MenuIdFor(ctxmenu::Id id) {
    switch (id) {
    case ctxmenu::Id::OpenLinkTab: return MENU_OPEN_LINK_TAB;
    case ctxmenu::Id::OpenLinkOtherPane: return MENU_OPEN_LINK_OTHER_PANE;
    case ctxmenu::Id::Inspect: return MENU_INSPECT;
    case ctxmenu::Id::OpenPlayer: return MENU_OPEN_PLAYER;
    case ctxmenu::Id::ViewSource: return MENU_VIEW_SOURCE;
    case ctxmenu::Id::OpenImageTab: return MENU_OPEN_IMAGE_TAB;
    case ctxmenu::Id::OpenLinkIncognito: return MENU_OPEN_LINK_INCOGNITO;
    case ctxmenu::Id::SearchSelection: return MENU_SEARCH_SELECTION;
    case ctxmenu::Id::CopyCleanLink: return MENU_COPY_CLEAN_LINK;
    case ctxmenu::Id::None: return 0;
    }
    return 0;
}

static ctxmenu::Id MenuIdOf(int command) {
    switch (command) {
    case MENU_OPEN_LINK_TAB: return ctxmenu::Id::OpenLinkTab;
    case MENU_OPEN_LINK_OTHER_PANE: return ctxmenu::Id::OpenLinkOtherPane;
    case MENU_INSPECT: return ctxmenu::Id::Inspect;
    case MENU_OPEN_PLAYER: return ctxmenu::Id::OpenPlayer;
    case MENU_VIEW_SOURCE: return ctxmenu::Id::ViewSource;
    case MENU_OPEN_IMAGE_TAB: return ctxmenu::Id::OpenImageTab;
    case MENU_OPEN_LINK_INCOGNITO: return ctxmenu::Id::OpenLinkIncognito;
    case MENU_SEARCH_SELECTION: return ctxmenu::Id::SearchSelection;
    case MENU_COPY_CLEAN_LINK: return ctxmenu::Id::CopyCleanLink;
    default: return ctxmenu::Id::None;
    }
}

// What the module reads from the context menu parameters and the window.
static ctxmenu::Facts MenuFacts(CefRefPtr<CefContextMenuParams> params) {
    ctxmenu::Facts facts;
    const int flags = params->GetTypeFlags();
    facts.page = (flags & CM_TYPEFLAG_PAGE) != 0;
    facts.link = (flags & CM_TYPEFLAG_LINK) != 0;
    facts.media = (flags & CM_TYPEFLAG_MEDIA) != 0;
    facts.selection = (flags & CM_TYPEFLAG_SELECTION) != 0;
    facts.editable = (flags & CM_TYPEFLAG_EDITABLE) != 0;
    facts.linkUrl = params->GetLinkUrl().ToWString();
    facts.sourceUrl = params->GetSourceUrl().ToWString();
    switch (params->GetMediaType()) {
    case CM_MEDIATYPE_IMAGE: facts.mediaKind = ctxmenu::Media::Image; break;
    case CM_MEDIATYPE_VIDEO: facts.mediaKind = ctxmenu::Media::Video; break;
    case CM_MEDIATYPE_AUDIO: facts.mediaKind = ctxmenu::Media::Audio; break;
    default: break;
    }
    facts.selectionText = params->GetSelectionText().ToWString();
    facts.incognitoWindow = g.incognito;
    facts.splitActive = (g.strip.SplitView() ? true : false);
    facts.engineName = engines::Current().name;
    const std::wstring frameUrl = params->GetFrameUrl().ToWString();
    facts.fromOwnPage = IsOwnPageAddress(params->GetPageUrl().ToWString()) && (frameUrl.empty() || IsOwnPageAddress(frameUrl));
    facts.linkIsOwnPage = IsOwnPageAddress(facts.linkUrl);
    facts.sourceIsOwnPage = IsOwnPageAddress(facts.sourceUrl);
    return facts;
}

// The window as pwcapture sees it: the saved logins, the setting and the clock.
struct PwHost final : pwcapture::Host {
    std::vector<std::wstring> Users(const std::wstring& origin) override { return passwords::Users(origin); }
    bool Find(const std::wstring& origin, const std::wstring& user, std::wstring& pass) override {
        return passwords::Find(origin, user, pass);
    }
    bool Never(const std::wstring& origin) override { return passwords::Never(origin); }
    bool Same(const std::wstring& origin, const std::wstring& user, const std::wstring& pass) override {
        return passwords::Same(origin, user, pass);
    }
    bool SavePasswordsOn() override { return On(Setting::SavePasswords); }
    unsigned long long NowMs() override { return GetTickCount64(); }
};

class Client : public CefClient, public CefLifeSpanHandler, public CefDisplayHandler, public CefLoadHandler,
               public CefKeyboardHandler, public CefDownloadHandler, public CefContextMenuHandler,
               public CefRequestHandler, public CefFindHandler, public CefJSDialogHandler, public CefPermissionHandler,
               public CefFocusHandler {
public:
    CefRefPtr<CefFindHandler> GetFindHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefKeyboardHandler> GetKeyboardHandler() override { return this; }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return this; }
    CefRefPtr<CefPermissionHandler> GetPermissionHandler() override { return this; }
    CefRefPtr<CefFocusHandler> GetFocusHandler() override { return this; }

    void OnGotFocus(CefRefPtr<CefBrowser> browser) override {
        if (g.extPopup && !g.openingExtPopup && !IsExtPopup(browser)) ExtPopupEvent(extpopup::Event::ClickOutside);
        if (!IsChrome(browser) && g.chromeOverlay.DropdownOpen()) {
            g.chromeOverlay.ClearDropdown();
            UpdateChromeRegion();
            RunInChrome(L"window.__nn&&window.__nn(" + chromestate::Plain(L"closeDrops") + L")");
        }
        if (!IsUiBrowser(browser)) {
            if (Tab* t = TabOf(browser)) {
                if (g.strip.FocusPane(t->id())) {
                    HideFind(Active());
                    SyncSplitOverlays();
                    if (g.chrome && !g.fullscreen) {
                        if (HWND cw = g.chrome->GetHost()->GetWindowHandle()) {
                            SetWindowPos(cw, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                        }
                    }
                    if (g.scrimOn) ScrimSync();
                    SendState();
                    InvalidateRect(g.hwnd, nullptr, FALSE);
                }
            }
        }
    }

    // --- dialogs, permission prompts and sign-in: shown by ShowDlgReq() in the NeonNet theme ---
    static bool QueueDialog(DlgReq* r) {
        if (!g.hwnd || g.closing || !PostMessageW(g.hwnd, WM_APP_DIALOG, 0, (LPARAM)r)) { delete r; return false; }
        return true;
    }
    bool OnJSDialog(CefRefPtr<CefBrowser> browser, const CefString& origin_url, JSDialogType type, const CefString& message_text,
                    const CefString& default_prompt_text, CefRefPtr<CefJSDialogCallback> callback, bool& suppress_message) override {
        if (IsUiBrowser(browser)) return false;
        auto* r = new DlgReq;
        r->kind = type == JSDIALOGTYPE_ALERT ? asks::Kind::Alert : type == JSDIALOGTYPE_CONFIRM ? asks::Kind::Confirm : asks::Kind::Prompt;
        if (Tab* t = TabOf(browser)) r->tabId = t->id();
        r->origin = origin_url.ToWString(); r->message = message_text.ToWString(); r->defText = default_prompt_text.ToWString();
        r->js = callback;
        if (!QueueDialog(r)) callback->Continue(false, CefString());
        return true;
    }
    bool OnBeforeUnloadDialog(CefRefPtr<CefBrowser> browser, const CefString&, bool is_reload, CefRefPtr<CefJSDialogCallback> callback) override {
        if (IsUiBrowser(browser)) return false;
        auto* r = new DlgReq;
        r->kind = asks::Kind::Unload; r->isReload = is_reload; r->js = callback;
        if (Tab* t = TabOf(browser)) { r->tabId = t->id(); r->origin = t->url; }
        if (!QueueDialog(r)) callback->Continue(true, CefString());
        return true;
    }
    bool OnShowPermissionPrompt(CefRefPtr<CefBrowser> browser, uint64_t, const CefString& requesting_origin, uint32_t requested_permissions,
                                CefRefPtr<CefPermissionPromptCallback> callback) override {
        // NeonNet's own pages never ask: the toolbar loading a site's icon from a local address would
        // otherwise bring up Chromium's "access other apps on this device" bubble
        if (IsUiBrowser(browser)) { callback->Continue(CEF_PERMISSION_RESULT_DENY); return true; }
        auto* r = new DlgReq;
        r->kind = asks::Kind::Perm; r->origin = requesting_origin.ToWString(); r->perms = requested_permissions; r->perm = callback;
        r->topUrl = TopUrlOf(browser);
        if (Tab* t = TabOf(browser)) r->tabId = t->id();
        if (!QueueDialog(r)) callback->Continue(CEF_PERMISSION_RESULT_DISMISS);
        return true;
    }
    bool OnRequestMediaAccessPermission(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>, const CefString& requesting_origin,
                                        uint32_t requested_permissions, CefRefPtr<CefMediaAccessCallback> callback) override {
        if (IsUiBrowser(browser)) { callback->Cancel(); return true; }
        auto* r = new DlgReq;
        r->kind = asks::Kind::Media; r->origin = requesting_origin.ToWString(); r->perms = requested_permissions; r->media = callback;
        r->topUrl = TopUrlOf(browser);
        if (Tab* t = TabOf(browser)) r->tabId = t->id();
        if (!QueueDialog(r)) callback->Cancel();
        return true;
    }

    // --- life span ---
    bool OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int, const CefString& target_url,
                       const CefString&, CefLifeSpanHandler::WindowOpenDisposition disp, bool, const CefPopupFeatures&,
                       CefWindowInfo& windowInfo, CefRefPtr<CefClient>& client, CefBrowserSettings& settings,
                       CefRefPtr<CefDictionaryValue>&, bool*) override {
        popups::Facts facts;
        facts.fromUi = IsUiBrowser(browser);
        facts.closing = g.closing;
        facts.ownOpener = frame && IsOwnPageAddress(frame->GetURL().ToWString());
        facts.targetUrl = target_url.ToWString();
        facts.targetIsOwnPage = IsOwnPageAddress(facts.targetUrl);
        facts.openerIsWaPanel = IsWaPanel(browser);
        facts.offTheRecord = disp == CEF_WOD_OFF_THE_RECORD;
        facts.thisWindowIncognito = g.incognito;
        if (browser && browser->GetMainFrame()) {
            const std::wstring openerOrigin = OriginOf(browser->GetMainFrame()->GetURL().ToWString());
            if (!openerOrigin.empty()) {
                facts.openerPopupsBlocked = permissions::Get(openerOrigin, L"popups") == permissions::BLOCK;
                facts.openerHost = sites::HostOf(openerOrigin);
                for (auto& c : facts.openerHost) c = (wchar_t)towupper(c);
            }
        }
        const popups::Popup popup = popups::ForPopup(facts);
        switch (popup.decision) {
        case popups::Decision::Refuse: return true;
        case popups::Decision::OpenTab: CreateTab(popup.url, true, -1); return true;
        case popups::Decision::LaunchIncognito: LaunchIncognito(popup.url); return true;
        case popups::Decision::RefuseWithNotice: ShowNotice(popup.notice); return true;
        case popups::Decision::HostAsTab: break;
        }
        // Keep the popup (so window.opener works for logins) but host it as a new tab.
        auto tab = std::make_unique<Tab>();
        tab->url = popup.url;
        tab->webOpened = popup.webOpened;
        HideFind(Active());
        g.pendingPopups.push_back(g.strip.Open(std::move(tab), true));
        windowInfo = ChildInfo(ContentRect());
        client = this;
        settings = BrowserSettings(true);
        SendState();
        return false;
    }

    void OnBeforePopupAborted(CefRefPtr<CefBrowser>, int) override {
        if (g.pendingPopups.empty()) return;
        int id = g.pendingPopups.back();
        g.pendingPopups.pop_back();
        const tabs::Change c = g.strip.Withdraw(id);
        if (c.next == tabs::Next::Show) ShowActiveTab(c.previous, true);
    }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override {
        g_all.push_back(browser);
        ApplyEffects(browser, pageeffects::OnBrowserCreated(PageEffectsNow()));
        DarkenBrowserWindow(browser->GetHost()->GetWindowHandle());
        if (g.creatingChrome) { g.chrome = browser; g.kinds.Bind(browserkinds::Kind::Toolbar, browser->GetIdentifier()); return; }
        if (g.creatingExtPopup) { g.extPopup = browser; g.kinds.Bind(browserkinds::Kind::ExtPopup, browser->GetIdentifier()); return; }
        if (g.creatingExtCtl) { g.extCtl = browser; g.kinds.Bind(browserkinds::Kind::ExtCtl, browser->GetIdentifier()); return; }
        if (g.creatingPanel) {
            g.panel = browser; g.kinds.Bind(browserkinds::Kind::Panel, browser->GetIdentifier());
            if (HWND pw = browser->GetHost()->GetWindowHandle()) {
                SetWindowRgn(pw, CreateRectRgn(0, 0, 0, 0), FALSE);
            }
            return;
        }
        if (g.dockCreating >= 0 && g.dockCreating < 3) {
            int idx = g.dockCreating;
            g.dockBrowsers[idx] = browser;
            g.kinds.Bind(browserkinds::Kind::Dock, browser->GetIdentifier(), idx);
            if (g.dockState.muted[idx]) browser->GetHost()->SetAudioMuted(true);
            Layout();
            return;
        }
        Tab* t = nullptr;
        if (g.creatingTab) t = FindTab(g.creatingTab);
        else if (!g.pendingPopups.empty()) { t = FindTab(g.pendingPopups.front()); g.pendingPopups.pop_front(); }
        if (t) { t->browser = browser; t->netEnabled = false; t->netLimitKB = -1; if (t->muted) browser->GetHost()->SetAudioMuted(true); ApplyNetworkLimit(); ApplyEffects(browser, pageeffects::OnTabCreated(PageOf(t, MainUrl(browser)), PageEffectsNow())); }
        else browser->GetHost()->CloseBrowser(true);   // unknown window: refuse it
        Layout();
        SendState();
        if (t && t->id() == g.strip.Active()) FocusPage();
    }

    bool DoClose(CefRefPtr<CefBrowser>) override { return true; }   // we manage our own top-level window

    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override {
        int bid = browser->GetIdentifier();
        { std::lock_guard<std::mutex> lk(g_blockMu); g_tabBlocks.erase(bid); }
        g_all.erase(std::remove_if(g_all.begin(), g_all.end(),
            [bid](const CefRefPtr<CefBrowser>& b) { return b->GetIdentifier() == bid; }), g_all.end());
        if (IsChrome(browser)) { g.chrome = nullptr; g.kinds.Unbind(browserkinds::Kind::Toolbar); }
        else if (IsPanel(browser)) { g.panel = nullptr; g.kinds.Unbind(browserkinds::Kind::Panel); }
        else if (IsExtCtl(browser)) { g.extCtl = nullptr; g.kinds.Unbind(browserkinds::Kind::ExtCtl); g.extCtlReg = nullptr; g.extSwitch.Closed(); }
        else if (IsExtPopup(browser)) { g.extPopup = nullptr; g.kinds.Unbind(browserkinds::Kind::ExtPopup); g.extSession.Closed(); }   // the page closed itself
        else if (int di = DockIndexOf(browser); di >= 0) { g.dockBrowsers[di] = nullptr; g.kinds.Unbind(browserkinds::Kind::Dock, di); g.dockPids[di] = 0; dock::SetUnread(g.dockState, di, 0); }
        else if (Tab* t = TabOf(browser)) {
            t->browser = nullptr;
            if (t->discarding) {
                // unloaded on purpose (UnloadTab): the tab stays, without a browser, until it is selected
                t->discarding = false; t->discarded = true; t->pid = 0; t->loading = false; t->memBytes = 0; t->cpu = 0; t->netEnabled = false; t->netLimitKB = -1;
                if (!g.closing) SendState();
            } else if (!g.closing) {
                CloseTab(t->id());   // closed from inside the page (window.close())
            }
        }
        MaybeFinishClose();
    }

    // --- find ---
    void OnFindResult(CefRefPtr<CefBrowser> browser, int, int count, const CefRect&, int activeMatchOrdinal, bool) override {
        Tab* t = TabOf(browser);
        if (t && t->id() == g.strip.Active() && g.findOpen) FindResult(count, std::max(0, activeMatchOrdinal));
    }

    // --- display ---
    // ui/reader.js says so when the reader is closed from inside the page (ESC or its EXIT button),
    // so that the toolbar and the next Ctrl+Alt+R do not go on believing it is open. Any page can
    // print that line; the only effect is that its own tab stops being marked as in reader mode.
    bool OnConsoleMessage(CefRefPtr<CefBrowser> browser, cef_log_severity_t, const CefString& message,
                          const CefString&, int) override {
        if (message != "__nn_reader_closed__") return false;
        if (Tab* t = TabOf(browser); t && t->readerMode) {
            t->readerMode = false;
            SendState();
        }
        return true;
    }
    void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) override {
        if (int di = DockIndexOf(browser); di >= 0) {
            const int n = dock::UnreadFromTitle(title.ToWString());
            if (dock::SetUnread(g.dockState, di, n)) SendState();
            return;
        }
        if (Tab* t = TabOf(browser)) {
            t->title = title.ToWString();
            if (t->title.rfind(L"data:text/html", 0) == 0) t->title = L"SIGNAL LOST";
            if (t->histId) { store::SetTitle(t->histId, t->title); ScheduleSave(); }
            SendState();
        }
    }
    // The page's own icon. Only plain http(s) addresses are passed on to the tab strip.
    void OnFaviconURLChange(CefRefPtr<CefBrowser> browser, const std::vector<CefString>& icon_urls) override {
        Tab* t = TabOf(browser);
        if (!t) return;
        std::wstring icon;
        for (const auto& u : icon_urls) {
            std::wstring w = u.ToWString();
            if (w.size() < 2000 && (w.rfind(L"https://", 0) == 0 || w.rfind(L"http://", 0) == 0)) { icon = w; break; }
        }
        if (icon != t->icon) { t->icon = icon; if (On(Setting::Favicons)) SendState(); }
    }
    void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString& url) override {
        if (!frame->IsMain()) return;
        Tab* t = TabOf(browser);
        if (!t) return;
        const std::wstring to = url.ToWString();
        const webrules::AddressVisit v = webrules::AddressChanged(t->url, to, t->errorPending, t->errorUrl);
        if (v.clearIcon) t->icon.clear();
        t->url = to;
        t->readerMode = false;
        t->errorPending = v.errorPending;
        t->errorUrl = v.errorUrl;
        if (v.recordVisit) {
            t->histId = store::Visit(t->histId, t->url);
            if (t->histId) ScheduleSave();
        }
        SendState();
    }
    void OnStatusMessage(CefRefPtr<CefBrowser> browser, const CefString& value) override {
        Tab* t = TabOf(browser);
        if (t && t->id() == g.strip.Active()) { g.hoverText = value.ToWString(); InvalidateStatus(); }
    }
    void OnFullscreenModeChange(CefRefPtr<CefBrowser> browser, bool fullscreen) override {
        Tab* t = TabOf(browser);
        if (!t || t->id() != g.strip.Active()) return;
        g.fsElement = fullscreen;
        UpdateFullscreen();
    }

    // --- load ---
    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool isLoading, bool canGoBack, bool canGoForward) override {
        DarkenBrowserWindow(browser->GetHost()->GetWindowHandle());
        if (Tab* t = TabOf(browser)) {
            t->loading = isLoading;
            t->canBack = canGoBack;
            t->canFwd = canGoForward;
            if (!isLoading) ApplyEffects(browser, pageeffects::OnLoadFinished(PageOf(t, MainUrl(browser)), PageEffectsNow()));
            SendState();
            if (t->id() == g.strip.Active()) InvalidateStatus();
        } else if (IsChrome(browser) && !isLoading) {
            SendState();
        } else if (IsPanel(browser) && !isLoading) {
            if (!g.panelReady) {
                g.panelReady = true;
                if (HWND pw = browser->GetHost()->GetWindowHandle()) SetWindowRgn(pw, nullptr, FALSE);
            }
            PushPerf();
        }
    }
    void OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, TransitionType) override {
        if (frame->IsMain()) {
            if (browser) { std::lock_guard<std::mutex> lk(g_blockMu); g_tabBlocks.erase(browser->GetIdentifier()); }
            if (Tab* t = TabOf(browser)) {
                t->dirty = false;
                t->readerMode = false;
                const std::wstring url = frame->GetURL().ToWString();
                ApplyEffects(browser, pageeffects::OnLoadStart(PageOf(t, url.empty() ? MainUrl(browser) : url), PageEffectsNow()));
                RunUserscripts(browser, frame, userscripts::RUN_START);
            }
        }   // a new page: nothing typed yet
    }
static void MaybeRunYtAdSkip(CefRefPtr<CefFrame> frame) {
    if (!frame || !On(Setting::BlockAds)) return;
    std::wstring url = frame->GetURL().ToWString();
    if (url.rfind(L"https://www.youtube.com/", 0) != 0 && url.rfind(L"https://m.youtube.com/", 0) != 0) return;
    if (sites::Excepted(sites::List::Ads, "youtube.com")) return;
    static std::wstring ytJs;
    if (ytJs.empty()) {
        std::string raw;
        if (LoadUi(IDR_YT_ADSKIP, raw)) ytJs = Wide(raw);
    }
    if (!ytJs.empty()) frame->ExecuteJavaScript(ytJs, url, 0);
}

    void OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int httpStatusCode) override {
        if (!frame->IsMain() || httpStatusCode == 0) return;
        if (TabOf(browser)) {
            MaybeRunYtAdSkip(frame);
            RunUserscripts(browser, frame, userscripts::RUN_END);
            RunUserscripts(browser, frame, userscripts::RUN_IDLE);
        }
    }
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode,
                     const CefString&, const CefString& failedUrl) override {
        if (!frame->IsMain() || errorCode == ERR_ABORTED) return;
        Tab* t = TabOf(browser);
        if (!t) return;
        std::wstring url = failedUrl.ToWString();
        if (url.rfind(UI_HOST, 0) == 0 || url.rfind(L"data:", 0) == 0) return;
        const webrules::LoadFailure failure = webrules::OnLoadFailure(t->upgrade, url, IsCertError((int)errorCode));
        if (!failure.warnedKey.empty()) g.warned.insert(failure.warnedKey);
        t->errorUrl = failure.shown;
        t->errorPending = true;
        store::Forget(t->histId, failure.shown);   // failed loads stay out of the history
        t->histId = 0;
        if (failure.kind == webrules::LoadFailure::Error) frame->LoadURL(ErrorPageUrl(failure.shown, (int)errorCode));
        else frame->LoadURL(WarningPageUrl(failure.kind == webrules::LoadFailure::CertWarning ? L"cert" : L"https",
                                           failure.shown, (int)errorCode));
    }

    // --- certificates and HTTPS-only mode ---
    bool GetAuthCredentials(CefRefPtr<CefBrowser>, const CefString&, bool isProxy, const CefString& host, int port,
                            const CefString&, const CefString&, CefRefPtr<CefAuthCallback> callback) override {
        if (!isProxy || !callback) return false;
        std::wstring user, pass;
        if (!Proxy().AuthLookup(host.ToWString(), port, user, pass)) return false;
        callback->Continue(user, pass);
        if (!pass.empty()) SecureZeroMemory(&pass[0], pass.size() * sizeof(wchar_t));
        return true;
    }
    bool OnCertificateError(CefRefPtr<CefBrowser> browser, cef_errorcode_t, const CefString& request_url, CefRefPtr<CefSSLInfo>,
                            CefRefPtr<CefCallback> callback) override {
        // Not allowed: the load is cancelled and OnLoadError() shows the warning page. Allowed: the user
        // chose "proceed" for this host earlier in this run.
        if (IsUiBrowser(browser) || !callback) return false;
        if (g.certAllow.count(HostPortKey(request_url.ToWString()))) { callback->Continue(); return true; }
        return false;
    }
    // Runs on the IO thread: only the atomics and what webrules.h allows on any thread are used here.
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>, CefRefPtr<CefRequest> request,
                                                                   bool is_navigation, bool, const CefString&, bool&) override {
        if (!browser) return nullptr;
        int bid = browser->GetIdentifier();
        switch (g.kinds.Of(bid)) {   // NeonNet's own pages are not filtered
        case browserkinds::Kind::Toolbar: case browserkinds::Kind::Panel:
        case browserkinds::Kind::ExtPopup: case browserkinds::Kind::ExtCtl: return nullptr;
        default: break;
        }
        const webrules::Protections on{ On(Setting::BlockAds), On(Setting::BlockTrackers), On(Setting::StrictReferrer) };
        RequestOfBrowser facts(browser, request);
        webrules::Verdict v = webrules::CheckRequest(request->GetURL().ToString(), is_navigation, on, facts);
        if (v.action == webrules::Verdict::Block) return new BlockHandler(v.tracker, std::move(v.host));
        if (v.action == webrules::Verdict::TrimReferrer) return new StrictReferrerHandler(std::move(v.referrer));
        return nullptr;
    }
    bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, bool, bool is_redirect) override {
        std::wstring url = request->GetURL().ToWString();
        if (IsUiBrowser(browser)) {
            // The toolbar and the panel stay on their own page: a link dropped on them, or a page
            // that got in, cannot take them anywhere. They have no frames of their own.
            if (frame->IsMain()) return !requests::ShowsOwnPage(IsChrome(browser) ? requests::Browser::Toolbar : requests::Browser::Panel, url);
            return !(url.empty() || url == L"about:blank");
        }
        if (!frame->IsMain()) return false;
        Tab* t = TabOf(browser);
        // A web page may not take a window to NeonNet's own pages. What NeonNet loads itself, and
        // going back or forward, may.
        popups::Browse browse;
        browse.targetIsOwnPage = IsOwnPageAddress(url);
        browse.fromUrl = frame->GetURL().ToWString();
        browse.openerIsOwnPage = IsOwnPageAddress(browse.fromUrl);
        browse.directOrHistory = (request->GetTransitionType() & (TT_DIRECT_LOAD_FLAG | TT_FORWARD_BACK_FLAG)) != 0;
        browse.webOpened = t && t->webOpened;
        browse.redirect = is_redirect;
        if (popups::RefuseBrowse(browse)) return true;
        if (!t) return false;
        const webrules::Navigation nav{ url, request->GetMethod() == "GET", On(Setting::StripTracking), On(Setting::HttpsOnly) };
        const webrules::Redirect redirect = webrules::CheckNavigation(nav, g.httpAllow, t->upgrade);
        if (redirect.address.empty()) return false;
        g.strippedCount += redirect.removed;
        CefPostTask(TID_UI, new NavTask(t->id(), redirect.address));
        return true;
    }

    bool OnOpenURLFromTab(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString& target_url,
                          CefRequestHandler::WindowOpenDisposition target_disposition, bool) override {
        // A web page may not open one of NeonNet's own pages in a window of its own.
        if (frame) {
            const bool openerIsOwnPage = IsOwnPageAddress(frame->GetURL().ToWString());
            if (popups::RefuseOpenFromWeb(openerIsOwnPage, IsOwnPageAddress(target_url.ToWString()))) return true;
        }
        return HandleOpenDisposition(target_url, target_disposition, IsUiBrowser(browser));
    }

    // --- request ---
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus status, int error_code, const CefString&) override {
        crash::LogSubprocess(L"renderer", (int)status, error_code);
        if (Tab* t = TabOf(browser)) {
            std::wstring url = DisplayUrl(t);
            t->errorUrl = url;
            t->errorPending = true;
            browser->GetMainFrame()->LoadURL(ErrorPageUrl(url, error_code ? error_code : -1, true));
        }
    }

    // --- keyboard ---
    bool OnPreKeyEvent(CefRefPtr<CefBrowser> browser, const CefKeyEvent& e, CefEventHandle, bool*) override {
        if (e.type != KEYEVENT_RAWKEYDOWN) return false;
        // Escape closes an open extension popup first, whichever browser has the keyboard
        if (e.windows_key_code == VK_ESCAPE && g.extPopup) { ExtPopupEvent(extpopup::Event::Escape); FocusPage(); return true; }
        if (g_kbCapturing && browser) {
            std::wstring curUrl = browser->GetMainFrame() ? browser->GetMainFrame()->GetURL().ToWString() : L"";
            if (curUrl.rfind(SETTINGS_PAGE, 0) == 0) return false;
            g_kbCapturing = false;
        }
        bool ctrl = (e.modifiers & EVENTFLAG_CONTROL_DOWN) != 0, shift = (e.modifiers & EVENTFLAG_SHIFT_DOWN) != 0;
        bool alt = (e.modifiers & EVENTFLAG_ALT_DOWN) != 0, repeat = (e.modifiers & EVENTFLAG_IS_REPEAT) != 0;
        // Ctrl+K is the palette, except on the list pages (history, downloads ...), where it goes to their search box;
        // Ctrl+Shift+K still opens the palette there
        if (ctrl && !shift && !alt && e.windows_key_code == 'K' && browser && browser->GetMainFrame()) {
            const std::wstring u = browser->GetMainFrame()->GetURL().ToWString();
            for (const wchar_t* page : { HISTORY_PAGE, BOOKMARKS_PAGE, DOWNLOADS_PAGE, PASSWORDS_PAGE, SETTINGS_PAGE, EXTENSIONS_PAGE,
                                         L"https://neonnet.ui/permissions.html" })
                if (u.rfind(page, 0) == 0) return false;
        }
        return HandleShortcutKey(ctrl, shift, alt, repeat, e.windows_key_code);
    }

    // --- downloads ---
    class BeforeCbAdapter : public dljobs::BeforeCallback {
    public:
        explicit BeforeCbAdapter(CefRefPtr<CefBeforeDownloadCallback> cb) : cb_(std::move(cb)) {}
        void Continue(const std::wstring& path, bool showDialog) override {
            if (cb_) cb_->Continue(path, showDialog);
        }
    private:
        CefRefPtr<CefBeforeDownloadCallback> cb_;
    };
    class ItemCbAdapter : public dljobs::ItemCallback {
    public:
        explicit ItemCbAdapter(CefRefPtr<CefDownloadItemCallback> cb) : cb_(std::move(cb)) {}
        void Cancel() override { if (cb_) cb_->Cancel(); }
        void Resume() override { if (cb_) cb_->Resume(); }
    private:
        CefRefPtr<CefDownloadItemCallback> cb_;
    };

    bool OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item, const CefString& suggested_name,
                          CefRefPtr<CefBeforeDownloadCallback> callback) override {
        dljobs::BeforeDownload req;
        req.cefId = item->GetId();
        req.url = item->GetURL().ToWString();
        req.origUrl = item->GetOriginalUrl().ToWString();
        req.suggestedName = suggested_name.ToWString();
        req.mime = item->GetMimeType().ToWString();
        req.contentDisposition = item->GetContentDisposition().ToWString();
        req.knownTotal = item->GetTotalBytes();
        req.closing = g.closing;
        if (callback) req.callback = std::make_unique<BeforeCbAdapter>(std::move(callback));
        DlJobs().OnBeforeDownload(std::move(req));
        return true;
    }
    void OnDownloadUpdated(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> cb) override {
        dljobs::DownloadUpdate upd;
        upd.cefId = item->GetId();
        upd.url = item->GetURL().ToWString();
        upd.fullPath = item->GetFullPath().ToWString();
        upd.totalBytes = item->GetTotalBytes();
        upd.receivedBytes = item->GetReceivedBytes();
        upd.currentSpeed = item->GetCurrentSpeed();
        upd.percentComplete = item->GetPercentComplete();
        upd.inProgress = item->IsInProgress();
        upd.complete = item->IsComplete();
        upd.canceled = item->IsCanceled();
        upd.interrupted = item->IsInterrupted();
        std::unique_ptr<dljobs::ItemCallback> cbAdapter;
        if (cb) cbAdapter = std::make_unique<ItemCbAdapter>(std::move(cb));
        DlJobs().OnDownloadUpdated(upd, std::move(cbAdapter));
    }

    // --- context menu ---
    void OnBeforeContextMenu(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams> params,
                             CefRefPtr<CefMenuModel> model) override {
        if (IsUiBrowser(browser)) {
            if (!(params->GetTypeFlags() & CM_TYPEFLAG_EDITABLE)) model->Clear();
            return;
        }
        // ctxmenu decides the items; the model only receives them. Chromium's own items for these
        // actions are hidden when the menu is shown (ReplacedByNeonNet), because they would open
        // stray windows.
        const ctxmenu::Plan plan = ctxmenu::For(MenuFacts(params));
        int at = 0;
        for (const ctxmenu::Item& item : plan.top) {
            if (item.separator) model->InsertSeparatorAt(at++);
            else model->InsertItemAt(at++, MenuIdFor(item.id), item.label);
        }
        if (plan.separatorWhenNotEmpty && model->GetCount() > 0) model->AddSeparator();
        for (const ctxmenu::Item& item : plan.bottom) {
            if (item.separator) model->AddSeparator();
            else model->AddItem(MenuIdFor(item.id), item.label);
        }
    }
    // Show the right-click menu in the NeonNet theme instead of Chromium's native menu. The rows are
    // copied now (the model must not be kept); the menu itself runs from the window procedure.
    bool RunContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams>,
                        CefRefPtr<CefMenuModel> model, CefRefPtr<CefRunContextMenuCallback> callback) override {
        if (g.closing || !g.hwnd) return false;
        auto* m = new CtxMenu;
        m->callback = callback;
        AppendMenuModel(model, m->items, 0);
        if (m->items.empty()) { delete m; callback->Cancel(); return true; }   // e.g. the toolbar outside a text box
        GetCursorPos(&m->at);
        if (!PostMessageW(g.hwnd, WM_APP_CTXMENU, 0, (LPARAM)m)) { delete m; return false; }
        return true;
    }
    // Password manager messages from a page (see PW_HOOK_JS). The browser process decides everything from
    // what it knows itself: the address of the frame, never what the page says its address is.
    void OnPw(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefListValue> a) {
        const requests::Sender from = PageSender(browser, frame);
        if (!frame || !requests::MayUsePasswords(from, g.incognito)) return;
        Tab* t = TabOf(browser);   // there is one: only a tab may use passwords
        const std::wstring origin = OriginOf(from.url);
        if (origin.empty()) return;
        const std::wstring kind = a->GetString(0).ToWString();
        std::wstring arg1, arg2;
        if (kind == L"get") {
            arg1 = a->GetString(1).ToWString();
        } else if (kind == L"submit") {
            if (!pwcapture::DecodeSubmit(a->GetString(1).ToString(), arg1, arg2)) return;
        } else if (kind == L"page") {
            arg1 = a->GetString(1).ToWString();
        }
        PwHost host;
        pwcapture::Result r = pwcapture::Handle(host, origin, kind, arg1, arg2, t->pw);
        if (r.reply.kind == L"list") {
            CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("nn.pw");
            CefRefPtr<CefListValue> l = m->GetArgumentList();
            l->SetString(0, "list"); l->SetString(1, r.reply.text); l->SetString(2, std::wstring());
            frame->SendProcessMessage(PID_RENDERER, m);
        } else if (r.reply.kind == L"fill") {
            CefRefPtr<CefProcessMessage> m = CefProcessMessage::Create("nn.pw");
            CefRefPtr<CefListValue> l = m->GetArgumentList();
            l->SetString(0, "fill"); l->SetString(1, r.reply.user); l->SetString(2, r.reply.pass);
            frame->SendProcessMessage(PID_RENDERER, m);
        }
        if (!r.reply.pass.empty()) SecureZeroMemory(&r.reply.pass[0], r.reply.pass.size() * sizeof(wchar_t));
        if (!r.ask.origin.empty()) {
            auto* req = new DlgReq;
            req->kind = asks::Kind::PwSave; req->tabId = t->id(); req->origin = r.ask.origin;
            req->defText = r.ask.user; req->secret = r.ask.pass;
            if (!QueueDialog(req)) {}   // QueueDialog deletes req when it fails
        }
        if (!r.ask.pass.empty()) SecureZeroMemory(&r.ask.pass[0], r.ask.pass.size() * sizeof(wchar_t));
    }
    // The renderer reports videos this build cannot play and sites that ask for DRM.
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId,
                                  CefRefPtr<CefProcessMessage> message) override {
    if (message->GetName() == "nn.pid") {
        const DWORD rpid = (DWORD)message->GetArgumentList()->GetInt(0);
        DWORD* known = nullptr;
        bool limited = false;   // the background limiter looks after this browser's process
        if (Tab* pt = TabOf(browser)) { known = &pt->pid; limited = true; }
        else if (IsChrome(browser)) known = &g.chromePid;
        else if (IsPanel(browser)) known = &g.panelPid;
        else if (int di = DockIndexOf(browser); di >= 0) { known = &g.dockPids[di]; limited = true; }
        // The performance panel measures this process and the limiter slows it down, so a renderer is
        // believed only when it names a process NeonNet started (looked up when the number changes).
        if (known && (*known == rpid || perf::Started(rpid))) {
            *known = rpid;
            if (limited) ApplyBackgroundLimit();
        }
        if (frame && frame->IsMain()) {   // a new page: tell it the smooth scrolling settings
            const pageeffects::Effects fx = pageeffects::OnRendererStart(PageEffectsNow());
            if (fx.smooth) SendSmooth(frame, *fx.smooth);
        }
        return true;
    }
        if (message->GetName() == "nn.extpopup.size") {
            if (IsExtPopup(browser)) {
                CefRefPtr<CefListValue> a = message->GetArgumentList();
                // the page measures in CSS pixels, the rules work in device pixels
                RunExtPopupPlan(g.extSession.Resize(MulDiv(a->GetInt(0), (int)g.dpi, 96), MulDiv(a->GetInt(1), (int)g.dpi, 96), ExtBounds(), (int)g.dpi), L"");
            }
            return true;
        }
        if (message->GetName() == "nn.pw") { OnPw(browser, frame, message->GetArgumentList()); return true; }
        if (message->GetName() != "nn.media") return false;
        const std::wstring kind = message->GetArgumentList()->GetString(0);
        Tab* t = TabOf(browser);
        if (!requests::MayReportMedia(PageSender(browser, frame), kind, t && t->id() == g.strip.Active())) return true;
        if (kind == L"audio") {   // a media element in the page is playing sound; repeated every second while it does
            t->audioUntil = GetTickCount64() + 3500;
            return true;
        }
        if (kind == L"dirty") {   // a text field holds typed text (or no longer does): see MEDIA_HOOK_JS in renderer.cpp
            t->dirty = message->GetArgumentList()->GetString(1) == "1";
            return true;
        }
        if (g.closing) return true;
        if (kind == L"openplayer") {
            // the user clicked play on a video that failed: make a temporary copy for the system player
            std::wstring url = message->GetArgumentList()->GetString(1).ToWString();
            // A copy of a file from the page's own site is made at once. Anything else is another site's
            // address picked by the page, fetched with this browser's cookies: the user is asked first.
            if (!sites::SameSite(url, frame->GetURL().ToWString())) {
                if (url.rfind(L"http://", 0) != 0 && url.rfind(L"https://", 0) != 0) return true;
                std::wstring name = url.substr(0, url.find_first_of(L"?#"));
                name = listtext::PercentDecode(name.substr(name.find_last_of(L'/') + 1));
                auto* ask = new MediaAsk{ nullptr, 0, url, name, L"", browser, sites::HostOf(url), true };
                if (!PostMessageW(g.hwnd, WM_APP_MEDIA, 0, (LPARAM)ask)) delete ask;
                return true;
            }
            if (DlJobs().RequestPlayerCopy(url))
                browser->GetHost()->StartDownload(url);
            return true;
        }
        if (kind == L"mediadoc") {
            // the whole page is a video that failed to play: offer the system player right away
            std::wstring url = frame->GetURL().ToWString();
            std::wstring name = url.substr(0, url.find_first_of(L"?#"));
            name = listtext::PercentDecode(name.substr(name.find_last_of(L'/') + 1));
            auto* ask = new MediaAsk{ nullptr, 0, url, name, message->GetArgumentList()->GetString(1).ToWString(), browser };
            if (!PostMessageW(g.hwnd, WM_APP_MEDIA, 0, (LPARAM)ask)) delete ask;
            return true;
        }
        if (kind == L"drm")
            ShowAlert(L"THIS SITE NEEDS DRM (WIDEVINE) - NEONNET CANNOT PLAY PROTECTED VIDEO");
        else if (kind == L"media" && g.alert.find(L"DRM") == std::wstring::npos)   // the DRM message already explains it
            ShowAlert(L"VIDEO FORMAT NOT SUPPORTED - CLICK PLAY TO OPEN IT IN YOUR MEDIA PLAYER");
        return true;
    }
    bool OnContextMenuCommand(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame>, CefRefPtr<CefContextMenuParams> params,
                              int command_id, EventFlags) override {
        ctxmenu::Facts facts = MenuFacts(params);
        if (CefRefPtr<CefFrame> main = browser->GetMainFrame()) facts.pageUrl = main->GetURL().ToWString();
        const ctxmenu::Action action = ctxmenu::Command(MenuIdOf(command_id), facts);
        if (!action.handled) return false;
        switch (action.action) {
        case ctxmenu::Id::OpenLinkTab:
            if (!action.url.empty()) CreateTab(action.url, false);
            break;
        case ctxmenu::Id::OpenLinkOtherPane:
            if (!action.url.empty()) {
                if (const tabs::Panes split = g.strip.SplitView()) {
                    const int otherId = (g.strip.Active() == split.left) ? split.right : split.left;
                    if (Tab* other = FindTab(otherId)) {
                        if (other->discarded) RestoreTab(other);
                        if (other->browser) {
                            if (CefRefPtr<CefFrame> f = other->browser->GetMainFrame())
                                f->LoadURL(action.url);
                        }
                    }
                }
            }
            break;
        case ctxmenu::Id::ViewSource:
            if (!action.url.empty()) CreateTab(action.url, true);
            break;
        case ctxmenu::Id::OpenImageTab:
            if (!action.url.empty()) CreateTab(action.url, false);
            break;
        case ctxmenu::Id::OpenLinkIncognito:
            if (!action.url.empty()) LaunchIncognito(action.url);
            break;
        case ctxmenu::Id::CopyCleanLink:
            if (!action.url.empty()) CopyCleanUrlToClipboard(action.url);
            break;
        case ctxmenu::Id::SearchSelection:
            if (!action.url.empty()) CreateTab(SearchUrlFor(action.url), false);
            break;
        case ctxmenu::Id::OpenPlayer:
            // Download a temporary copy (marked by its URL, see OnBeforeDownload) and hand it to the system player.
            DlJobs().ExpectPlayerCopy(action.url);
            browser->GetHost()->StartDownload(CefString(action.url));
            break;
        case ctxmenu::Id::Inspect:
            if (Tab* t = TabOf(browser)) OpenDevTools(t, CefPoint(params->GetXCoord(), params->GetYCoord()));
            break;
        case ctxmenu::Id::None:
            break;
        }
        return true;
    }

    IMPLEMENT_REFCOUNTING(Client);
};

// Chromium opens a browser window of its own after an extension is installed (see straywin.h). It is
// no CefBrowser, so it is caught as a window of this process that is shown or renamed, when the rule says stray.
static HWINEVENTHOOK g_strayHook = nullptr;

static void CALLBACK StrayWindowEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD) {
    if (!hwnd || idObject != OBJID_WINDOW || idChild != CHILDID_SELF) return;
    if (event != EVENT_OBJECT_SHOW && event != EVENT_OBJECT_NAMECHANGE) return;
    if (hwnd == g.hwnd) return;
    straywin::Facts f;
    wchar_t buf[256];
    f.className.assign(buf, GetClassNameW(hwnd, buf, 256));
    f.title.assign(buf, GetWindowTextW(hwnd, buf, 256));
    f.topLevel = GetAncestor(hwnd, GA_PARENT) == GetDesktopWindow();
    f.hasOwner = GetWindow(hwnd, GW_OWNER) != nullptr;
    f.visible = IsWindowVisible(hwnd) != FALSE;
    f.captioned = (GetWindowLongW(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
    if (!straywin::IsStray(f)) return;
    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    // Chromium's own "... has been added" bubble went with that window, so say it here. The window is
    // shown and then renamed, so the same one is reported twice: tell the user once.
    static HWND told = nullptr;
    if (told != hwnd) {
        told = hwnd;
        ShowAlert(L"EXTENSION ADDED - SEE IT IN THE EXTENSIONS PAGE");
    }
}
static CefRefPtr<Client> g_client;
static CefRefPtr<CefClient> MainClient() { return g_client.get(); }

// ---------------------------------------------------------------------------
// https://neonnet.ui/* : embedded pages + command channel for the chrome UI

class StringResource : public CefResourceHandler {
public:
    StringResource(std::string data, std::string mime, int status) : data_(std::move(data)), mime_(std::move(mime)), status_(status) {}
    bool Open(CefRefPtr<CefRequest>, bool& handle_request, CefRefPtr<CefCallback>) override { handle_request = true; return true; }
    void GetResponseHeaders(CefRefPtr<CefResponse> response, int64_t& length, CefString&) override {
        response->SetStatus(status_);
        response->SetStatusText(status_ == 200 ? "OK" : status_ == 204 ? "No Content" : status_ == 403 ? "Forbidden" :
                                status_ == 400 ? "Bad Request" : "Not Found");
        response->SetMimeType(mime_);
        response->SetCharset("utf-8");
        CefResponse::HeaderMap h;
        h.insert(std::make_pair("Cache-Control", "no-store"));
        h.insert(std::make_pair("X-Frame-Options", "DENY"));   // NeonNet pages never load inside other sites
        h.insert(std::make_pair("X-Content-Type-Options", "nosniff"));
        response->SetHeaderMap(h);
        length = (int64_t)data_.size();
    }
    bool Read(void* out, int want, int& got, CefRefPtr<CefResourceReadCallback>) override {
        got = 0;
        if (pos_ >= data_.size()) return false;
        got = (int)std::min<size_t>(want, data_.size() - pos_);
        memcpy(out, data_.data() + pos_, got);
        pos_ += got;
        return true;
    }
    void Cancel() override {}
protected:
    std::string data_;
    std::string mime_;
    int status_;
private:
    size_t pos_ = 0;
    IMPLEMENT_REFCOUNTING(StringResource);
};

// A JSON answer that has to wait for something slow (a network connect). The work runs on a
// CEF thread that may block, so the IO thread stays free for every other request.
class SlowJsonResource : public StringResource {
public:
    explicit SlowJsonResource(std::function<std::string()> work) : StringResource("", "application/json", 200), work_(std::move(work)) {}
    bool Open(CefRefPtr<CefRequest>, bool& handle_request, CefRefPtr<CefCallback> callback) override {
        handle_request = false;
        CefPostTask(TID_FILE_USER_BLOCKING, new Work(this, callback));
        return true;
    }
private:
    class Work : public CefTask {
    public:
        Work(CefRefPtr<SlowJsonResource> res, CefRefPtr<CefCallback> cb) : res_(res), cb_(cb) {}
        void Execute() override {
            res_->data_ = res_->work_();
            cb_->Continue();
        }
    private:
        CefRefPtr<SlowJsonResource> res_;
        CefRefPtr<CefCallback> cb_;
        IMPLEMENT_REFCOUNTING(Work);
    };
    std::function<std::string()> work_;
};

// An /api answer made on the window thread (requests::Thread::Window). The work is sent there by a window
// message as soon as the request arrives, not when the answer is first asked for: a page that sends a change
// while it closes (the new tab page's note) may be gone by then, and the change has to happen all the same.
class WindowResource : public StringResource {
public:
    static CefRefPtr<WindowResource> Start(std::function<api::Answer()> work) {
        CefRefPtr<WindowResource> self(new WindowResource());
        auto* job = new std::function<void()>([self, work = std::move(work)] { self->Finish(work()); });
        if (!PostMessageW(g.hwnd, WM_APP_API, 0, (LPARAM)job)) { delete job; self->lost_ = true; }   // NeonNet is closing
        return self;
    }
    bool Open(CefRefPtr<CefRequest>, bool& handle_request, CefRefPtr<CefCallback> callback) override {
        std::lock_guard<std::mutex> lk(mu_);
        handle_request = done_ || lost_;
        if (!handle_request) waiting_ = callback;
        return !lost_;   // false cancels the request
    }
    void Cancel() override {
        std::lock_guard<std::mutex> lk(mu_);
        waiting_ = nullptr;
    }
private:
    WindowResource() : StringResource("", "application/json", 200) {}
    void Finish(api::Answer a) {   // window thread
        std::lock_guard<std::mutex> lk(mu_);
        data_ = std::move(a.body); mime_ = a.mime; status_ = a.status;
        done_ = true;
        if (waiting_) { waiting_->Continue(); waiting_ = nullptr; }
    }
    std::mutex mu_;
    bool done_ = false, lost_ = false;
    CefRefPtr<CefCallback> waiting_;
};

static std::wstring RegGetString(const wchar_t* name);
static bool AutoUpdateEnabled();
static bool IsInstalledCopy();

static std::string ProxyJsonList() {
    const proxyconn::State s = Proxy().Snapshot();
    auto b = [](bool v) { return v ? "true" : "false"; };
    return std::string("{\"enabled\":") + b(s.enabled) +
           ",\"checking\":" + b(s.checking) +
           ",\"error\":" + JsonUtf8(s.error) +
           ",\"activeId\":" + std::to_string(s.activeId) +
           ",\"noWebRtcLeak\":" + b(s.noWebRtcLeak) +
           ",\"incognito\":" + b(g.incognito) + ",\"profiles\":" + proxies::SettingsJson() + "}";
}

// The settings page's profile: one to change (by its "id") or to add.
static bool ProxySaveFromJson(const std::string& body, std::string& errOut, int& savedIdOut) {
    proxies::Profile wanted;
    std::wstring pass;
    bool keepPass = false;
    if (!proxies::DecodeProfile(body, wanted, pass, keepPass, errOut)) return false;
    return Proxy().SaveProfile(wanted, pass, keepPass, errOut, savedIdOut);
}

static bool ProxyDelete(int id) { return Proxy().RemoveProfile(id); }

// The folder that holds Chromium's profile (the one passed to CEF as root_cache_path).
static std::wstring ProfileDir() { return KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME + L"\\Profile"; }

// Settings, and what else the settings page shows. Runs on the IO thread.
static std::string SettingsJson() {
    const engines::Engine chosen = engines::Current();
    settingspage::View v;
    v.searchUrl = chosen.url;
    v.searchId = chosen.id;
    v.enginesJson = engines::Json(true);
    v.chromium = std::to_wstring(cef_version_info(4)) + L"." + std::to_wstring(cef_version_info(5)) + L"." +
                 std::to_wstring(cef_version_info(6)) + L"." + std::to_wstring(cef_version_info(7));
    userscripts::Counts(v.scriptTotal, v.scriptEnabled);
    if (!g.incognito) {
        std::vector<extlist::Entry> list = extscan::Installed(ProfileDir());
        { std::lock_guard<std::mutex> lk(g_extEnabledMu); extlist::Overlay(list, g_extEnabled); }
        v.extTotal = list.size();
        for (const auto& e : list) if (e.enabled) v.extEnabled++;
    }
    { std::lock_guard<std::mutex> lk(g_updMu); v.upd = g_updSnap; }
    v.incognito = g.incognito;
    v.installed = IsInstalledCopy();
    v.defaultBrowser = browserreg::IsDefault();
    v.strippedCount = g.strippedCount.load();
    v.passwordCount = (int)passwords::Count();
    v.blockedCount = g.blockedCount.load();
    v.downloadDir = DownloadBaseDir(false);
    settings::AppendJson(v.settingsFragment);
    v.settingsFragment += ",";
    settings::AppendDefaultsJson(v.settingsFragment);   // the reset buttons on the settings page
    v.adsExempt = sites::Entries(sites::List::Ads);
    v.trackersExempt = sites::Entries(sites::List::Trackers);
    v.cookie3pExempt = sites::Entries(sites::List::ThirdPartyCookies);
    v.darkExempt = sites::Entries(sites::List::ForceDark);
    v.version = APP_VERSION;
    return settingspage::Build(v);
}

static void ApplySetting(const std::wstring& key, const std::wstring& val);

// History, bookmarks or the downloads list were changed by one of NeonNet's pages.
static void OnStoreChanged() {
    g.bmBarDirty = true;
    ScheduleSave();
    SendState();
}

static void OnProxyChanged() {
    ApplyProxyPrefs();
    SendState();
}


// What the /api answers need from the window, filled once. The switch itself is in src/api.cpp.
static const api::Hooks& ApiHooks() {
    static const api::Hooks hooks = [] {
        api::Hooks h;
        h.onStoreChanged = OnStoreChanged;
        h.onProxyChanged = OnProxyChanged;
        h.sendState = SendState;
        h.applySetting = ApplySetting;
        h.settingsJson = SettingsJson;
        h.proxyJsonList = ProxyJsonList;
        h.proxySetEnabled = [](int mode) { return Proxy().SetEnabled(mode); };
        h.proxySelect = [](int id) { return Proxy().Select(id); };
        h.proxySetWebRtc = [](bool on) { Proxy().SetWebRtc(on); };
        h.proxySave = ProxySaveFromJson;
        h.proxyDelete = ProxyDelete;
        h.downloadAction = [](requests::Api kind, long long id) {
            const WPARAM act = kind == requests::Api::DownloadCancel ? DLA_CANCEL :
                               kind == requests::Api::DownloadOpen   ? DLA_OPEN :
                               kind == requests::Api::DownloadShow   ? DLA_SHOW :
                               kind == requests::Api::DownloadRetry  ? DLA_RETRY : DLA_ROOT_FOLDER;
            PostMessageW(g.hwnd, WM_APP_DOWNLOAD, act, (LPARAM)id);
        };
        h.bumpDownloadSeq = [] { DlJobs().BumpSeq(); };
        h.clearStart = [](const clearing::Request& req) { return ClearRun().Start(req); };
        h.clearStatusJson = [] { return ClearRun().StatusJson(); };
        h.setKeyCapture = [](bool on) { g_kbCapturing = on; };
        // Only what is installed is listed, and the page names an extension and a kind of page, never an
        // address: extlist::PageUrl() builds it from a listed extension. An incognito window has none.
        h.extensionsJson = [] {
            if (g.incognito) return std::string("[]");
            std::vector<extlist::Entry> list = extscan::Installed(ProfileDir());
            { std::lock_guard<std::mutex> lk(g_extEnabledMu); extlist::Overlay(list, g_extEnabled); }
            return extlist::ToJson(list);
        };
        // Starts the switch; the page asks the list until the new state shows.
        h.extensionEnable = [](const std::wstring& id, bool on) {
            bool listed = false;
            if (extctl::ValidId(id)) for (const auto& e : extscan::Installed(ProfileDir())) listed = listed || e.id == id;
            if (!listed) return false;
            SetExtensionEnabled(id, on);
            return true;
        };
        h.extensionOpen = [](const std::wstring& id, const std::wstring& page) {
            const std::wstring url = extlist::PageUrl(extscan::Installed(ProfileDir()), id, page);
            if (url.empty()) return false;
            CreateTab(url, true);
            return true;
        };
        h.extensionStore = [] { CreateTab(extlist::StoreUrl(), true); };
        return h;
    }();
    return hooks;
}

// Whether the proxy server of a saved profile can be reached: it changes nothing, but waits for the network.
static CefRefPtr<CefResourceHandler> ProxyTestResource(int id) {
    proxies::Profile profile;
    if (!proxies::Find(id, profile)) return new StringResource("{\"ok\":false,\"error\":\"Profile not found\"}", "application/json", 404);
    return new SlowJsonResource([host = profile.host, port = profile.port]() -> std::string {
        ULONGLONG t0 = GetTickCount64();
        bool ok = ProxyTcpReachable(host, port, 1200);
        ULONGLONG dt = GetTickCount64() - t0;
        if (ok) return "{\"ok\":true,\"ms\":" + std::to_string(dt) + "}";
        std::wstring msg = L"Cannot reach " + host + L":" + std::to_wstring(port);
        return "{\"ok\":false,\"error\":" + JsonUtf8(msg) + "}";
    });
}

// https://neonnet.ui/api/* : history, bookmarks, downloads and settings for NeonNet's own pages. Only
// requests that requests::Check() accepted get here: with ApiKey(), from a main frame that shows a
// NeonNet page, so websites can neither read nor change anything. Runs on the IO thread.
static CefRefPtr<CefResourceHandler> ServeApi(const requests::Decision& what, const std::wstring& query, std::string body) {
    if (what.api == requests::Api::ProxyTest) return ProxyTestResource((int)_wtoi64(listtext::QueryParam(query, L"id").c_str()));
    std::function<api::Answer()> run = [kind = what.api, query, body = std::move(body)] { return api::Run(ApiHooks(), kind, query, body); };
    if (what.thread == requests::Thread::Window) return WindowResource::Start(std::move(run));
    api::Answer a = run();
    return new StringResource(std::move(a.body), a.mime, a.status);
}

// A secret of this run that only NeonNet's own pages are given. What a tab shows does not say who
// sent a request: a website could send one into a window that shows a NeonNet page, or while it was
// leaving for one. Empty if Windows could not supply random numbers, and then nothing is accepted.
static const std::string& ApiKey() {
    static const std::string key = [] {
        unsigned char bytes[32] = {};
        if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return std::string();
        std::string hex;
        for (unsigned char b : bytes) { hex += "0123456789abcdef"[b >> 4]; hex += "0123456789abcdef"[b & 15]; }
        return hex;
    }();
    return key;
}

// Goes first into every NeonNet page: its fetch() calls to the API carry the key.
static std::string ApiKeyTag() {
    return "<script>(function(){var f=window.fetch,k='" + ApiKey() + "';window.fetch=function(u,o){"
           "var a=new URL(u,location.href);"
           "if(a.origin===location.origin&&a.pathname.indexOf('/api/')===0){"
           "o=Object.assign({},o);var h=new Headers(o.headers);h.set('X-NeonNet-Key',k);o.headers=h;}"
           "return f.call(window,u,o);};})();</script>";
}

class UiSchemeFactory : public CefSchemeHandlerFactory {
public:
    // Runs on the IO thread.
    CefRefPtr<CefResourceHandler> Create(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString&,
                                         CefRefPtr<CefRequest> request) override {
        std::wstring url = request->GetURL().ToWString();
        std::wstring path = url.substr(url.rfind(CHROME_UI_HOST, 0) == 0 ? wcslen(CHROME_UI_HOST) : wcslen(UI_HOST));
        std::wstring query;
        size_t q = path.find(L'?');
        if (q != std::wstring::npos) { query = path.substr(q + 1); path.resize(q); }
        size_t hash = path.find(L'#');
        if (hash != std::wstring::npos) path.resize(hash);

        if (path == L"cmd") {
            if (query.rfind(L"m=", 0) == 0) {
                const std::wstring message = listtext::PercentDecode(query.substr(2));   // the command's name, then its arguments on lines of their own
                if (requests::MayCommand(SenderOf(browser, frame), std::wstring_view(message).substr(0, message.find(L'\n')))) {
                    auto* msg = new std::wstring(message);
                    if (!PostMessageW(g.hwnd, WM_APP_CMD, 0, (LPARAM)msg)) delete msg;
                }
            }
            return new StringResource("", "text/plain", 204);
        }
        if (path == L"suggest" || path == L"bookmarks") {
            // address bar suggestions, and the contents of a bookmarks bar folder
            if (!requests::MayReadToolbarData(SenderOf(browser, frame))) return new StringResource("", "text/plain", 403);
            return new StringResource(path == L"suggest" ? store::SuggestJson(listtext::QueryParam(query, L"q"), 8)
                                                         : store::BookmarksBarJson(listtext::QueryParam(query, L"parent")), "application/json", 200);
        }
        if (path.rfind(L"api/", 0) == 0) {
            const bool keyMatches = !ApiKey().empty() && request->GetHeaderByName("X-NeonNet-Key").ToString() == ApiKey();
            const requests::Decision decision = requests::Check(path, SenderOf(browser, frame), keyMatches, g.incognito);
            if (decision.status != 200)
                return new StringResource(decision.error, decision.error[0] == '{' ? "application/json" : "text/plain", decision.status);
            std::string body;
            if (CefRefPtr<CefPostData> pd = request->GetPostData()) {
                CefPostData::ElementVector els;
                pd->GetElements(els);
                for (auto& el : els) {
                    if (el->GetType() == PDE_TYPE_BYTES && el->GetBytesCount() > 0 && body.size() + el->GetBytesCount() <= 16 * 1024 * 1024) {
                        size_t off = body.size();
                        body.resize(off + el->GetBytesCount());
                        el->GetBytes(el->GetBytesCount(), body.data() + off);
                    }
                }
            }
            return ServeApi(decision, query, std::move(body));
        }
        const int id = uipages::ResourceFor(path);
        std::string body;
        if (id && LoadUi(id, body)) {
            InsertCommonTags(body);
            InsertDownloadScript(body);
            std::string cssTag = ThemeStyleTag();
            size_t hpos = body.find("</head>");
            if (hpos != std::string::npos) body.insert(hpos, cssTag);
            else body = cssTag + body;
            // The design tokens come first, so a page's own style can still refine a value.
            size_t hopen = body.find("<head>");
            if (hopen != std::string::npos) body.insert(hopen + 6, ApiKeyTag() + TokensStyleTag() + TipTags());
            return new StringResource(std::move(body), "text/html", 200);
        }
        // Unknown neonnet:// page: a themed page with a proper title (the tab would otherwise
        // be named after the address). Nothing from the request is echoed back.
        static const char NOT_FOUND[] =
            "<!doctype html><html><head><meta charset=\"utf-8\"><title>NOT FOUND</title><style>"
            "html,body{margin:0;height:100%;background:var(--surface,#12062c);color:var(--text,#e8d8ff);font:14px Consolas,'Courier New',monospace}"
            "main{max-width:640px;margin:0 auto;padding:12vh 20px}"
            "h1{margin:0;font:italic 900 56px Impact,'Arial Black',sans-serif;letter-spacing:3px;color:var(--accent-secondary,#00e5ff);text-shadow:3px 3px 0 var(--accent-primary,#ff2e97)}"
            "p{color:var(--text-muted,#8a6fc0);letter-spacing:1px}a{color:var(--highlight,#ffd600);text-decoration:none}a:hover{text-decoration:underline}"
            "</style></head><body><main><h1>404</h1><p>&gt; NO SUCH PAGE ON THIS NODE</p>"
            "<p><a href=\"https://neonnet.ui/newtab.html\">&gt; BACK TO THE GRID</a></p></main></body></html>";
        std::string nf = NOT_FOUND;
        size_t nh = nf.find("</head>");
        if (nh != std::string::npos) nf.insert(nh, TokensStyleTag() + ThemeStyleTag());
        return new StringResource(std::move(nf), "text/html", 404);
    }
    IMPLEMENT_REFCOUNTING(UiSchemeFactory);
};

// ---------------------------------------------------------------------------
// Auto update
//
// The installed copy checks the latest GitHub release of UPDATE_REPO at most once a day.
// A newer NeonNet-Setup.exe is downloaded in the background, verified against the
// release's NeonNet-Setup.exe.sha256, and run with --silent after NeonNet closes.
// A copy running from anywhere else (for example build\app) only reports new versions.

static std::wstring UpdatesDir() { return KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME + L"\\Updates"; }

// The folder the installer registered for this user ("InstallLocation" of the Uninstall entry in HKCU,
// or HKLM for an install for all users), empty when there is none.
static std::wstring RegisteredInstallDir(HKEY root) {
    wchar_t buf[MAX_PATH] = {}; DWORD sz = sizeof(buf);
    if (RegGetValueW(root, UNINSTALL_KEY, L"InstallLocation", RRF_RT_REG_SZ, nullptr, buf, &sz) != ERROR_SUCCESS) return L"";
    return buf;
}
static std::wstring SelfDir() {
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH);
    PathRemoveFileSpecW(self);
    return self;
}
static bool SameDir(const std::wstring& a, const std::wstring& b) {
    if (a.empty() || b.empty()) return false;
    std::wstring x = a, y = b;
    while (x.size() > 3 && x.back() == L'\\') x.pop_back();
    while (y.size() > 3 && y.back() == L'\\') y.pop_back();
    return _wcsicmp(x.c_str(), y.c_str()) == 0;
}
// This copy was installed for this user only (in the folder the installer was told to use). Only such a copy
// updates itself: an install for all users lives where the user cannot write, so it only reports new versions.
static bool IsInstalledCopy() {
    std::wstring self = SelfDir();
    return SameDir(self, RegisteredInstallDir(HKEY_CURRENT_USER)) ||
           SameDir(self, KnownFolder(FOLDERID_LocalAppData) + L"\\Programs\\" + APP_DIR_NAME);
}
static bool IsMachineInstall() { return SameDir(SelfDir(), RegisteredInstallDir(HKEY_LOCAL_MACHINE)); }

static bool AutoUpdateEnabled() { return On(Setting::AutoUpdate); }

static ULONGLONG NowMs() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000;
}

static ULONGLONG RegGetQword(const wchar_t* name) {
    ULONGLONG v = 0; DWORD sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, name, RRF_RT_REG_QWORD, nullptr, &v, &sz) != ERROR_SUCCESS) return 0;
    return v;
}

// Of any length: the lists of per-site exceptions grow with every site added.
static std::wstring RegGetString(const wchar_t* name) {
    DWORD sz = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, name, RRF_RT_REG_SZ, nullptr, nullptr, &sz) != ERROR_SUCCESS || !sz || sz > 4 * 1024 * 1024) return {};
    std::wstring s(sz / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, name, RRF_RT_REG_SZ, nullptr, s.data(), &sz) != ERROR_SUCCESS) return {};
    s.resize(wcsnlen(s.c_str(), s.size()));
    return s;
}

// Home button and start-up page: the page chosen in the settings, else the new tab page.
static std::wstring HomeUrl() {
    std::wstring h = settings::Text(Setting::HomePage);
    return h.empty() ? std::wstring(NEWTAB) : h;
}

// ---------------------------------------------------------------------------
// Tabs of the last session
//
// NeonNet writes the open tabs to %LOCALAPPDATA%\NeonNet\session.txt itself (Chromium's own
// session restore needs persistent session cookies, which stay off, see ARCHITECTURE.md). What the
// file says, and which saved tabs come back at start-up, is decided in session.h; reading and writing
// the file is sessionfiles.h, and this part creates the tabs. Restored tabs start asleep (no page loaded), so thirty tabs
// do not mean thirty pages loading at once. An incognito window neither writes nor reads the file.

// The open tabs, in strip order, as session.txt keeps them.
static std::vector<session::SavedTab> OpenTabsForFile() {
    std::vector<session::SavedTab> tabs;
    for (Tab* t : AllTabs()) tabs.push_back({ DisplayUrl(t), t->title, t->pinned(), t->id() == g.strip.Active(), t->workspace() });
    return tabs;
}

// Writes session.txt now.
static void SaveSession() {
    g.sessionPending = false;
    if (g.hwnd) KillTimer(g.hwnd, TIMER_SESSION);
    if (g.strip.All().empty()) return;
    SessionFiles().SaveSession(OpenTabsForFile());
}

// The first tabs of a new window: the saved ones that come back, then (or instead) the address
// NeonNet was started with, or the home page.
static void OpenStartTabs() {
    const session::WorkspaceList ws = LoadWorkspaces();
    const std::vector<session::SavedTab> saved = SessionFiles().LoadSession();   // none in an incognito window
    const bool all = !g.incognito && On(Setting::RestoreSession);
    const session::StartPlan plan = session::PlanStart(ws, saved, all, !g.startUrl.empty(), NEWTAB);
    std::vector<int> ids;   // the id of each restored tab, in the order of plan.restore
    for (const session::SavedTab& s : plan.restore) {
        auto tab = std::make_unique<Tab>();
        tab->url = requests::IsScriptAddress(s.url) ? std::wstring(NEWTAB) : s.url;   // session.txt can be edited
        if (!s.title.empty()) tab->title = s.title;
        tab->discarded = true;   // asleep until selected, see RestoreTab
        tab->loading = false;
        tab->lastActive = GetTickCount64();
        ids.push_back(g.strip.Restore(std::move(tab), s.workspace, s.pinned));
    }
    if (plan.openNew) CreateTab(g.startUrl.empty() ? HomeUrl() : g.startUrl, true);
    else Follow(g.strip.Resume(plan.active >= 0 ? ids[plan.active] : 0));
}

static void PostUpdate(const updwin::Msg& m) {
    auto* p = new updwin::Msg(m);
    if (!PostMessageW(g.hwnd, WM_APP_UPDATE, 0, (LPARAM)p)) delete p;
}

// What one update check takes from the app (updwin::Env). The check's WinHTTP/file host and its
// thread are in updwin.cpp; what to do with each answer is decided in updfetch::Run().
static updwin::Env UpdEnv() {
    updwin::Env e;
    e.repo = UPDATE_REPO;
    e.currentVersion = APP_VERSION;
    e.updatesDir = UpdatesDir();
    e.cancel = &g.updCancel;
    e.checked = [](unsigned long long nowMs) { RegSetBin(L"LastUpdateCheck", REG_QWORD, &nowMs, sizeof(nowMs)); };
    e.nowMs = [] { return NowMs(); };
    e.report = [](const updwin::Msg& m) { PostUpdate(m); };
    return e;
}

static void ShowToast(const std::wstring& text) { winui::ShowToast(UiEnv(), text); }

static void ShowNotice(const std::wstring& text) {
    g.notice = text;
    SetTimer(g.hwnd, TIMER_NOTICE, 8000, nullptr);
    InvalidateStatus();
    ShowToast(text);
}

// Carries out what the update state machine asks of the window: the copy the settings page reads,
// and the status bar notice. Runs on the window thread.
static void ApplyUpdate(const updstate::Effects& e) {
    if (e.publish) {
        const updstate::Snapshot snap = g.upd.Snap();
        std::lock_guard<std::mutex> lk(g_updMu);
        g_updSnap = snap;
    }
    switch (e.notice) {
    case updstate::Notice::Keep: break;
    case updstate::Notice::Clear: g.notice.clear(); break;
    case updstate::Notice::Checking: g.notice = e.text; KillTimer(g.hwnd, TIMER_NOTICE); break;
    case updstate::Notice::Show: ShowNotice(e.text); break;
    }
    if (e.publish || e.notice != updstate::Notice::Keep) InvalidateStatus();
}

static void StartUpdateCheck(bool manual) {
    const updstate::Effects started = g.upd.StartCheck(manual, g.closing, g.incognito);
    ApplyUpdate(started);
    if (!started.startWorker) return;
    if (g.updThread) { WaitForSingleObject(g.updThread, 0); CloseHandle(g.updThread); g.updThread = nullptr; }
    // the installed copy downloads the update; any other copy only reports it
    g.updThread = updwin::Start(UpdEnv(), IsInstalledCopy());
    if (!g.updThread) ApplyUpdate(g.upd.StartFailed(L"Could not start update check."));
}

static std::wstring Upper(std::wstring s) { for (auto& c : s) c = towupper(c); return s; }

// A saved file that cannot be read is left as it is (files.h). The user is told, because what they
// change in that list now is gone after a restart.
static void WarnAboutUnreadableFiles() {
    const std::vector<std::wstring> names = files::Unreadable();
    if (names.empty()) return;
    std::wstring what = Upper(names.front());
    if (names.size() > 1) what += L" AND " + std::to_wstring(names.size() - 1) + L" MORE";
    ShowAlert(L"CANNOT READ " + what + L" - CHANGES THERE ARE NOT SAVED UNTIL RESTART");
}

static void OnUpdateMsg(const updwin::Msg& m) {
    switch (m.event) {
    case updwin::Event::Progress: ApplyUpdate(g.upd.OnProgress(m.percent, m.version)); break;
    case updwin::Event::Ready: g.updSha = m.sha; ApplyUpdate(g.upd.OnReady(m.version, m.path)); break;
    case updwin::Event::Available: ApplyUpdate(g.upd.OnAvailable(m.version, m.page)); break;
    case updwin::Event::UpToDate: ApplyUpdate(g.upd.OnUpToDate()); break;
    case updwin::Event::Failed: ApplyUpdate(g.upd.OnFailed(m.error)); break;
    }
}

// Hourly timer: starts a background check when automatic updates are on and the last successful
// check is a day old (the rule is updstate::AutoCheckDue).
static void MaybeAutoCheck() {
    SetTimer(g.hwnd, TIMER_UPDATE, 60 * 60 * 1000, nullptr);
    if (!updstate::AutoCheckDue(IsInstalledCopy(), AutoUpdateEnabled(), NowMs(), RegGetQword(L"LastUpdateCheck"))) return;
    StartUpdateCheck(false);
}

// At startup: remove installers left from earlier updates and report the last update.
static void UpdateStartup() {
    if (g.incognito) return;   // the normal window cleans up and reports updates
    WIN32_FIND_DATAW fd;
    std::wstring dir = UpdatesDir();
    HANDLE f = FindFirstFileW((dir + L"\\NeonNet-Setup-*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do { DeleteFileW((dir + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    std::wstring failed = RegGetString(L"UpdateResult");
    std::wstring last = RegGetString(L"LastRunVersion");
    if (!failed.empty()) {
        ShowNotice(L"UPDATE FAILED: " + Upper(failed));
        HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_KEY, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) { RegDeleteValueW(k, L"UpdateResult"); RegCloseKey(k); }
    } else if (!last.empty() && upd::CompareVersions(APP_VERSION, last) > 0) {
        ShowNotice(L"UPDATED TO NEONNET " APP_VERSION);
    }
    std::wstring cur = APP_VERSION;
    RegSetBin(L"LastRunVersion", REG_SZ, cur.c_str(), (DWORD)((cur.size() + 1) * sizeof(wchar_t)));
    SetTimer(g.hwnd, TIMER_UPDATE, 10 * 1000, nullptr);   // first check shortly after start
}

// After CEF has shut down: run a downloaded installer, which waits for this process to exit.
static void UpdateShutdown() {
    g.updCancel = true;
    if (g.updThread) { WaitForSingleObject(g.updThread, 5000); CloseHandle(g.updThread); g.updThread = nullptr; }
    if (g.upd.state() != updstate::State::Ready || g.upd.path().empty()) return;
    // The installer waited in a folder other programs of this account can write to, perhaps for hours:
    // run it only when it is still the file that was verified.
    std::string now;
    if (g.updSha.empty() || !upd::Sha256File(g.upd.path(), now) || now != g.updSha) { DeleteFileW(g.upd.path().c_str()); return; }
    std::wstring cmd = L"\"" + g.upd.path() + L"\" --silent --wait-pid=" + std::to_wstring(GetCurrentProcessId());
    if (g.updRelaunch) cmd += L" --relaunch";
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(g.upd.path().c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

// ---------------------------------------------------------------------------
// Commands

static void ShowAbout() {
    std::wstring v = L"NEON//NET  v" APP_VERSION L"\n\n"
        L"Chromium " + std::to_wstring(cef_version_info(4)) + L"." + std::to_wstring(cef_version_info(5)) + L"." +
        std::to_wstring(cef_version_info(6)) + L"." + std::to_wstring(cef_version_info(7)) +
        L" (bundled, via the Chromium Embedded Framework).\nThird-party licenses: CREDITS.html in the install folder.\n\n"
        L"Shortcuts";
    // the user's own shortcuts; what has none is left out. `fixed` is a key that cannot be changed.
    auto line = [&](std::initializer_list<Cmd> cmds, const wchar_t* what, const wchar_t* fixed = L"") {
        std::wstring keys;
        auto add = [&](const std::wstring& k) { if (!k.empty()) keys += (keys.empty() ? L"" : L" / ") + k; };
        for (Cmd cmd : cmds) add(commands::Shortcut(cmd));
        add(fixed);
        if (!keys.empty()) v += L"\n  " + keys + L"    " + what;
    };
    line({ Cmd::NewTab }, L"new tab");
    line({ Cmd::CloseTab }, L"close tab");
    line({ Cmd::Reopen }, L"reopen closed tab");
    line({ Cmd::NextTab }, L"next tab");
    line({ Cmd::FocusAddress }, L"address bar");
    line({ Cmd::Reload }, L"reload", L"F5");
    line({ Cmd::Back, Cmd::Forward }, L"back / forward");
    line({ Cmd::Find }, L"find in page");
    line({ Cmd::FindNext }, L"find next");
    line({ Cmd::Bookmark }, L"bookmark page");
    line({ Cmd::Bookmarks }, L"bookmarks");
    line({ Cmd::History }, L"history");
    line({ Cmd::Extensions }, L"extensions");
    line({ Cmd::ZoomIn, Cmd::ZoomOut, Cmd::ZoomReset }, L"zoom in / out / reset");
    line({ Cmd::Print }, L"print");
    line({ Cmd::Fullscreen }, L"fullscreen");
    line({ Cmd::DevTools }, L"developer tools");
    line({ Cmd::Help }, L"user guide");
    MessageBoxW(g.hwnd, v.c_str(), L"About NeonNet", MB_OK | MB_ICONINFORMATION);
}

static void ToggleBookmark() {
    Tab* a = Active();
    if (!a) return;
    std::wstring u = DisplayUrl(a);
    if (!store::Recordable(u)) { ShowNotice(L"THIS PAGE CANNOT BE BOOKMARKED"); return; }
    if (long long id = store::FindBookmark(u)) { store::DeleteBookmark(id); ShowNotice(L"BOOKMARK REMOVED"); }
    else { store::AddBookmark(u, a->title); ShowNotice(L"BOOKMARKED: " + Upper(a->title.empty() ? u : a->title)); }
    g.bmBarDirty = true;
    ScheduleSave();
    SendState();
}

// Shows one of NeonNet's own pages: reuses a tab that already has it, or the active
// tab when it is an empty new tab, otherwise opens a new tab.
static void OpenPage(const std::wstring& page) {
    for (Tab* t : AllTabs()) {
        if (t->url.rfind(page, 0) == 0 && t->browser) { SelectTab(t->id(), true); t->browser->Reload(); return; }
    }
    Tab* a = Active();
    if (a && a->browser && a->url.rfind(NEWTAB, 0) == 0) { a->browser->GetMainFrame()->LoadURL(page); FocusPage(); return; }
    CreateTab(page, true);
}

// An incognito window is a second NeonNet process with its own in-memory profile (like Chrome's
// separate incognito window, but isolated by process). Starting it again while it is open
// does not start a third one: CEF hands the request to the running one, which opens a new tab.
static void LaunchIncognito(const std::wstring& url) {
    wchar_t exe[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::wstring args = launchargs::INCOGNITO;
    // the address last, after --single-argument: nothing in it can become a switch
    if (url.rfind(L"http", 0) == 0) args += std::wstring(L" ") + launchargs::SINGLE_ARGUMENT + L" " + url;
    ShellExecuteW(nullptr, L"open", exe, args.c_str(), nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
// Performance panel: memory and CPU per tab, cleaning, and two optional limiters.
//
// Every renderer reports its process id (message nn.pid, see renderer.cpp), so a tab's memory and
// CPU are those of its renderer process. Tabs that share a process show the same figures.
// Cleaning asks each page to collect garbage and then trims the working sets of all processes.
// A tab can be unloaded (its browser is closed, the tab stays and reloads when selected). The RAM
// limiter unloads the longest-unused background tab while all processes use more than the limit,
// and the background limiter runs the processes of background tabs at low priority. The rules for
// which tabs sleep and which processes run low are in sleep.h.

// On when it is switched on, or in auto mode while unplugged at a low charge (see sleep.h).
static bool IsBatterySaverActive() {
    sleeppolicy::Battery battery;
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps)) {
        battery.onBattery = sps.ACLineStatus == 0;
        battery.hasLevel = sps.BatteryLifePercent <= 100 && (sps.BatteryFlag & 128) == 0;   // 255: charge unknown, flag 128: no battery
        battery.percent = sps.BatteryLifePercent;
    }
    return sleeppolicy::BatterySaverActive(On(Setting::BatterySaver), On(Setting::BatteryAuto), battery);
}

static void UpdatePerfTimer() {
    if (!g.hwnd) return;
    if (g.panelOpen || settings::Number(Setting::RamLimitMB) || On(Setting::BgLimit) || On(Setting::BatterySaver) || On(Setting::BatteryAuto)) {
        SetTimer(g.hwnd, TIMER_PERF, g.panelOpen ? 2000 : 10000, nullptr);
    } else {
        KillTimer(g.hwnd, TIMER_PERF);
    }
}

// Applies one sample: the figures the panel and the two limiters use are written on this thread
// only, never by the thread that took them.
static void ApplyPerfSnapshot(perf::Snapshot&& snap) {
    g.perfSnap = std::move(snap);
    g.perfTotal = g.perfSnap.totalBytes;
    g.perfCpu = g.perfSnap.totalCpu;
    auto self = g.perfSnap.byPid.find(GetCurrentProcessId());
    g.perfBrowser = self != g.perfSnap.byPid.end() ? self->second.bytes : 0;
    for (Tab* t : AllTabs()) {
        auto p = t->pid ? g.perfSnap.byPid.find(t->pid) : g.perfSnap.byPid.end();
        t->memBytes = p != g.perfSnap.byPid.end() ? p->second.bytes : 0;
        t->cpu = p != g.perfSnap.byPid.end() ? p->second.cpu : 0;
    }
}

// A sample reads the whole process list, about 13 ms on a quiet machine and 46-68 ms at times, so
// it runs on a thread of its own and the window applies the result when it arrives. Only one
// runs at a time: perf::Sample() keeps the previous CPU times in its module, and two at once would
// measure each other's interval. A request made while one runs waits for it and then takes its
// own, so the caller's follow-up sees figures from after whatever it was following.
static std::atomic<bool> s_perfBusy{ false };
static std::thread s_perfThread;                          // the sample in flight, joined before the next
static std::vector<std::function<void()>> s_perfWaiting;  // follow-ups of the requests that waited, this thread

static void RequestPerfSample(std::function<void()> then = {});

static void OnPerfSampled(perf::Snapshot snap, std::function<void()> then) {
    if (g.closing) return;
    ApplyPerfSnapshot(std::move(snap));
    s_perfBusy = false;
    if (then) then();
    if (!s_perfWaiting.empty()) {
        std::vector<std::function<void()>> waiting = std::move(s_perfWaiting);
        s_perfWaiting.clear();
        RequestPerfSample([waiting = std::move(waiting)] { for (const auto& f : waiting) if (f) f(); });
    }
}

static void RequestPerfSample(std::function<void()> then) {
    if (g.closing || !g.hwnd) return;
    if (s_perfBusy.exchange(true)) { s_perfWaiting.push_back(std::move(then)); return; }
    if (s_perfThread.joinable()) s_perfThread.join();   // it has posted its result already
    const HWND hwnd = g.hwnd;
    s_perfThread = std::thread([hwnd, then = std::move(then)]() mutable {
        perf::Snapshot snap = perf::Sample();
        auto* job = new std::function<void()>([snap = std::move(snap), then = std::move(then)]() mutable {
            OnPerfSampled(std::move(snap), std::move(then));
        });
        if (!PostMessageW(hwnd, WM_APP_PERF, 0, (LPARAM)job)) delete job;   // the window is gone
    });
}

// Trimming asks Windows to empty the working set of every process this one started: about 1 ms
// each, 28 ms for 21 and 65 ms for 61, so it runs on a thread of its own too. It keeps no state,
// so it may run next to a sample, but never two at once: a request made while one runs is
// dropped, as the button was pressed twice. The count comes back to the window, which then takes
// a fresh sample, so the figures are the ones from after the trim.
static std::atomic<bool> s_trimBusy{ false };
static std::thread s_trimThread;   // the trim in flight, joined before the next

static void OnTrimmed(int trimmed) {
    g.lastTrimCount = trimmed;
    s_trimBusy = false;
    RequestPerfSample([] { PushPerf(); InvalidateStatus(); });
}

static void RequestTrim() {
    if (g.closing || !g.hwnd) return;
    if (s_trimBusy.exchange(true)) return;
    if (s_trimThread.joinable()) s_trimThread.join();   // it has posted its result already
    const HWND hwnd = g.hwnd;
    s_trimThread = std::thread([hwnd] {
        const int trimmed = perf::TrimWorkingSets();
        auto* job = new std::function<void()>([trimmed] { OnTrimmed(trimmed); });
        if (!PostMessageW(hwnd, WM_APP_PERF, 0, (LPARAM)job)) delete job;   // the window is gone
    });
}

static void PushPerf() {
    if (!g.panel || !g.panelOpen) return;
    auto mb = [](unsigned long long b) { return std::to_wstring((long long)(b / (1024 * 1024))); };
    perfpanel::Inputs in;
    in.total = g.perfTotal;
    in.browserProcess = g.perfBrowser;
    for (const auto& p : g.perfSnap.byPid) in.bytesByPid[static_cast<std::uint32_t>(p.first)] = p.second.bytes;
    for (Tab* t : AllTabs()) in.tabPids.push_back(static_cast<std::uint32_t>(t->pid));
    for (int i = 0; i < 3; i++) in.dockPids[i] = static_cast<std::uint32_t>(g.dockPids[i]);
    in.chromePid = static_cast<std::uint32_t>(g.chromePid);
    in.panelPid = static_cast<std::uint32_t>(g.panelPid);
    const perfpanel::Breakdown b = perfpanel::Measure(in);
    wchar_t cpu[32]; swprintf_s(cpu, L"%.1f", g.perfCpu);
    SYSTEM_POWER_STATUS sps{};
    int batPct = -1; bool batAc = true;
    if (GetSystemPowerStatus(&sps)) {
        batAc = (sps.ACLineStatus == 1);
        if (sps.BatteryLifePercent <= 100 && (sps.BatteryFlag & 128) == 0) batPct = (int)sps.BatteryLifePercent;
    }
    bool batOn = IsBatterySaverActive();
    std::wstring j = L"{\"total\":" + mb(g.perfTotal) + L",\"browser\":" + mb(b.browser) + L",\"engine\":" + mb(b.engine) +
                     L",\"cpu\":" + cpu + L",\"limit\":" + std::to_wstring(settings::Number(Setting::RamLimitMB)) +
                     L",\"bg\":" + (On(Setting::BgLimit) ? L"true" : L"false") +
                     L",\"bat\":" + (batOn ? L"true" : L"false") +
                     L",\"batManual\":" + (On(Setting::BatterySaver) ? L"true" : L"false") +
                     L",\"batAuto\":" + (On(Setting::BatteryAuto) ? L"true" : L"false") +
                     L",\"batPct\":" + std::to_wstring(batPct) +
                     L",\"batAc\":" + (batAc ? L"true" : L"false") +
                     L",\"net\":" + std::to_wstring(settings::Number(Setting::NetLimitKB)) + L",\"netAll\":" + (On(Setting::NetLimitAll) ? L"true" : L"false") +
                     L",\"auto\":" + std::to_wstring(g.autoUnloaded) +
                     L",\"trimmed\":" + std::to_wstring(g.lastTrimCount) + L",\"tabs\":[";
    const std::vector<Tab*> all = AllTabs();
    for (size_t i = 0; i < all.size(); i++) {
        Tab* t = all[i];
        wchar_t c[32]; swprintf_s(c, L"%.1f", t->cpu);
        const auto use = b.users.find(static_cast<std::uint32_t>(t->pid));
        const bool shared = t->pid && use != b.users.end() && use->second > 1;
        if (i) j += L",";
        j += L"{\"id\":" + std::to_wstring(t->id()) + L",\"title\":" + JsonStr(t->title.empty() ? DisplayUrl(t) : t->title) +
             L",\"mem\":" + mb(t->memBytes) + L",\"cpu\":" + c + L",\"active\":" + (t->id() == g.strip.Active() ? L"true" : L"false") +
             L",\"discarded\":" + (t->discarded ? L"true" : L"false") +
             L",\"shared\":" + (shared ? L"true" : L"false") +
             L",\"audible\":" + (t->audible ? L"true" : L"false") + L",\"muted\":" + (t->muted ? L"true" : L"false") +
             L",\"form\":" + (t->dirty ? L"true" : L"false") +
             L",\"kept\":" + (sites::Excepted(sites::List::KeepAwake, WebHost(DisplayUrl(t))) ? L"true" : L"false") +
             L",\"site\":" + JsonStr(KeptName(t)) + L"}";
    }
    j += L"],\"blocked\":" + std::to_wstring(g.sleepBlocked) + L",\"keep\":[";
    bool firstKeep = true;
    for (const auto& h : sites::Entries(sites::List::KeepAwake)) { if (!firstKeep) j += L","; firstKeep = false; j += JsonStr(h); }
    j += L"]}";
    CefRefPtr<CefFrame> panelFrame = g.panel->GetMainFrame();
    if (panelFrame && requests::ShowsOwnPage(requests::Browser::Panel, panelFrame->GetURL().ToWString()))
        panelFrame->ExecuteJavaScript(L"window.nnPerf&&window.nnPerf(" + j + L")", PANEL_UI, 0);
}

// What the sleep policy (sleep.h) needs to know about every tab, in strip order.
static std::vector<sleeppolicy::TabFacts> SleepFacts() {
    std::vector<sleeppolicy::TabFacts> facts;
    for (Tab* t : AllTabs()) {
        sleeppolicy::TabFacts f;
        f.id = t->id();
        f.active = t->id() == g.strip.Active();
        f.inUse = g.strip.InUse(t->id());
        f.hasBrowser = static_cast<bool>(t->browser);
        f.discarded = t->discarded;
        f.loading = t->loading;
        f.typedText = t->dirty;
        f.keptAwake = sites::Excepted(sites::List::KeepAwake, WebHost(DisplayUrl(t)));
        f.audioUntilMs = t->audioUntil;
        f.lastActiveMs = t->lastActive;
        f.pid = t->pid;
        facts.push_back(f);
    }
    return facts;
}

// Priority of the renderer processes: low for background tabs while a limiter is on, and for the
// hidden dock apps (they run in EcoQoS background mode). What was set is remembered per process.
static void ApplyBackgroundLimit() {
    static sleeppolicy::Priorities applied;
    sleeppolicy::DockFacts dock;
    for (int i = 0; i < sleeppolicy::DOCK_APPS; i++) dock.pids[i] = g.dockPids[i];
    dock.active = g.dockState.active;
    dock.panelOpen = g.dockState.open;
    const sleeppolicy::PriorityPlan plan = sleeppolicy::PlanPriorities(SleepFacts(), dock, On(Setting::BgLimit), IsBatterySaverActive(), applied);
    for (const sleeppolicy::PriorityChange& c : plan.changes) {
        if (perf::SetBackground(c.pid, c.low)) applied[c.pid] = c.low;
    }
    for (std::uint32_t pid : plan.gone) applied.erase(pid);
}

// Download speed cap per tab through DevTools network conditions (all tabs or background tabs only).
static void ApplyNetworkLimit() {
    if (g.closing) return;
    for (Tab* t : AllTabs()) {
        if (!t->browser || t->discarded) continue;
        const int want = sleeppolicy::WantedNetLimitKB(static_cast<int>(settings::Number(Setting::NetLimitKB)),
                                                       On(Setting::NetLimitAll), g.strip.InUse(t->id()));
        if (t->netLimitKB == want) continue;
        if (!t->netEnabled) {
            if (want < 0) continue;
            t->browser->GetHost()->ExecuteDevToolsMethod(0, "Network.enable", CefDictionaryValue::Create());
            t->netEnabled = true;
        }
        CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
        p->SetBool("offline", false);
        p->SetDouble("latency", 0.0);
        p->SetDouble("downloadThroughput", want > 0 ? (double)want * 1024.0 : -1.0);
        p->SetDouble("uploadThroughput", -1.0);
        t->browser->GetHost()->ExecuteDevToolsMethod(0, "Network.emulateNetworkConditions", p);
        t->netLimitKB = want;
    }
}

static bool UnloadTab(int id) {
    Tab* t = FindTab(id);
    if (!t || !t->browser || t->discarded || g.strip.InUse(id)) return false;
    t->discarding = true;
    HWND w = t->browser->GetHost()->GetWindowHandle();
    if (w) ShowWindow(w, SW_HIDE);
    t->browser->GetHost()->CloseBrowser(true);
    return true;
}

// The name a tab's site goes by in the keep-awake list; empty when it cannot be on it.
static std::wstring KeptName(Tab* t) { return Wide(sites::EntryFor(sites::List::KeepAwake, WebHost(DisplayUrl(t)))); }

static void ToggleKeepAwake(int id) {
    if (Tab* t = FindTab(id)) sites::Toggle(sites::List::KeepAwake, WebHost(DisplayUrl(t)));
}

static void ToggleDarkExemptForActive() {
    Tab* a = Active();
    if (!a) return;
    const std::string host = WebHost(DisplayUrl(a));
    if (host.empty()) { ShowNotice(L"FORCE DARK EXCEPTION IS FOR WEB SITES ONLY"); return; }
    const bool added = sites::Toggle(sites::List::ForceDark, host);
    const std::wstring name = Upper(Wide(sites::EntryFor(sites::List::ForceDark, host)));
    ShowNotice(added ? (L"FORCE DARK: EXCLUDED " + name) : (L"FORCE DARK: ENABLED FOR " + name));
}

static void ToggleMute(int id) {
    Tab* t = FindTab(id);
    if (!t) return;
    t->muted = !t->muted;
    if (t->browser) t->browser->GetHost()->SetAudioMuted(t->muted);
    SendState();
}

// The two automatic sleeps (the rules are in sleep.h): the battery saver puts one idle background tab
// to sleep, and the RAM limit the background tab used longest ago while the total is over the limit.
// Each waits SLEEP_COOLDOWN_MS after the last sleep, so the figures can catch up.
static void ApplyRamLimit() {
    if (g.closing) return;
    const ULONGLONG now = GetTickCount64();
    const int idleTab = sleeppolicy::BatterySleepPick(SleepFacts(), IsBatterySaverActive(), g.lastLimitAct, now);
    if (idleTab && UnloadTab(idleTab)) {
        g.autoUnloaded++;
        g.lastLimitAct = now;
    }
    const int limitMb = settings::Number(Setting::RamLimitMB);
    if (!limitMb) return;
    const sleeppolicy::RamPick pick = sleeppolicy::RamSleepPick(SleepFacts(), limitMb, g.perfTotal, g.lastLimitAct, now);
    g.sleepBlocked = pick.blocked;
    if (!pick.tab) return;
    Tab* oldest = FindTab(pick.tab);
    std::wstring name = oldest->title.empty() ? DisplayUrl(oldest) : oldest->title;
    if (UnloadTab(pick.tab)) {
        g.autoUnloaded++;
        g.lastLimitAct = GetTickCount64();
        ShowNotice(L"RAM LIMIT: PUT TO SLEEP " + Upper(name.substr(0, 40)));
    }
}

// Once a second: which tabs make sound. The tab strip and the panel show it; a change is sent to both.
static void OnAudioTimer() {
    if (g.closing) return;
    bool changed = false;
    for (Tab* t : AllTabs()) {
        bool a = t->browser && !t->muted && GetTickCount64() < t->audioUntil;   // a muted tab makes no sound, but is still "playing" (see sleeppolicy::ProtectionOf)
        if (a != t->audible) { t->audible = a; changed = true; }
    }
    if (changed) { SendState(); PushPerf(); }
}

static void OnPerfTimer() {
    if (g.closing) return;
    if (Tab* a = Active()) a->lastActive = GetTickCount64();
    // The rest waits for the sample: the limiters and the panel want the figures from just now.
    RequestPerfSample([] { ApplyBackgroundLimit(); ApplyRamLimit(); PushPerf(); });
}

// First every page collects its garbage (the DevTools command), then, a moment later, the
// working sets are trimmed (TIMER_TRIM) and the figures are taken again.
static void CleanMemory() {
    auto gc = [](CefRefPtr<CefBrowser> b) {
        if (b) b->GetHost()->ExecuteDevToolsMethod(0, "HeapProfiler.collectGarbage", CefDictionaryValue::Create());
    };
    gc(g.chrome);
    gc(g.panel);
    gc(g.extPopup);
    for (int i = 0; i < 3; i++) gc(g.dockBrowsers[i]);
    for (Tab* t : AllTabs()) gc(t->browser);
    if (g.hwnd) SetTimer(g.hwnd, TIMER_TRIM, 900, nullptr);
}

// The dock and the performance panel slide open instead of appearing at once (not when the Reduced motion
// setting is on). Closing stays immediate. Every screen refresh lays the window out again with a bigger share
// of the width, worked out from the clock, so a slow frame skips ahead and does not stretch the slide.
// A thread waits for the refresh (DwmFlush) and posts WM_APP_ANIM: a WM_TIMER comes about every 16-31 ms
// and behind other messages, which makes the slide stutter.
static std::atomic<int> s_animGen{ 0 };
static std::atomic<bool> s_animPending{ false };
static const double ANIM_MS = 230.0;

static void StartAnimPump() {
    const int id = ++s_animGen;
    HWND hwnd = g.hwnd;
    std::thread([id, hwnd] {
        while (s_animGen.load() == id) {
            if (FAILED(DwmFlush())) Sleep(8);   // no composition: fall back to a steady beat
            if (s_animGen.load() != id) break;
            if (!s_animPending.exchange(true)) PostMessageW(hwnd, WM_APP_ANIM, 0, 0);
        }
    }).detach();
}

static void StartOpenAnim(bool dock) {
    if (On(Setting::ReducedMotion) || g.fullscreen || !g.hwnd || IsIconic(g.hwnd)) return;
    // not from zero: a browser is created at this size, and an empty rect is no place for one
    (dock ? g.dockShown : g.panelShown) = 0.08;
    (dock ? g.dockAnimAt : g.panelAnimAt) = GetTickCount64();
    if (!(dock ? g.panelAnimAt : g.dockAnimAt)) StartAnimPump();   // the other slide already has the pump running
}

static void StopOpenAnim(bool dock) {
    (dock ? g.dockShown : g.panelShown) = 1.0;
    (dock ? g.dockAnimAt : g.panelAnimAt) = 0;
}

static void AnimTick() {
    s_animPending = false;
    const ULONGLONG now = GetTickCount64();
    bool any = false;
    auto step = [&](double& shown, ULONGLONG& at) {
        if (!at) return;
        const double t = std::min(1.0, (double)(now - at) / ANIM_MS);
        const double u = 1.0 - t;
        shown = t >= 1.0 ? 1.0 : std::max(0.08, 1.0 - u * u * u * u);   // ease out, a gentle stop
        if (t >= 1.0) at = 0; else any = true;
    };
    step(g.panelShown, g.panelAnimAt);
    step(g.dockShown, g.dockAnimAt);
    if (!any) ++s_animGen;   // ends the thread
    Layout();
}

static void SetPanelOpen(bool open) {
    if (open == g.panelOpen) return;
    if (open) StartOpenAnim(false); else StopOpenAnim(false);
    g.panelOpen = open;
    if (open) {
        g.panelReady = false;
        Layout();
        if (!g.panel) {
            g.creatingPanel = true;
            CefBrowserHost::CreateBrowserSync(ChildInfo(PanelRect()), g_client.get(), PANEL_UI, BrowserSettings(), nullptr, nullptr);
            g.creatingPanel = false;
        }
        RequestPerfSample([] { PushPerf(); });
    } else if (g.panel) {
        g.panelReady = false;
        // closed for good, so the panel itself holds no memory while it is hidden
        CefRefPtr<CefBrowser> p = g.panel;
        g.panel = nullptr;
        p->GetHost()->CloseBrowser(true);
    }
    Layout();
    UpdatePerfTimer();
    SendState();
    if (!open) FocusPage();
}

// ---- the extension popup: extpopup::Session decides, these carry it out ----

static extpopup::Rect ExtBounds() {
    const RECT r = ContentRect();
    return { r.left, r.top, r.right, r.bottom };
}

static void CloseExtPopup() {
    if (!g.extPopup) return;
    CefRefPtr<CefBrowser> b = g.extPopup;
    g.extPopup = nullptr; g.kinds.Unbind(browserkinds::Kind::ExtPopup);   // OnBeforeClose of this browser then finds nothing to do
    b->GetHost()->CloseBrowser(true);
}

static void RunExtPopupPlan(const extpopup::Plan& p, const std::wstring& url) {
    const RECT r{ p.rect.left, p.rect.top, p.rect.right, p.rect.bottom };
    if (p.close) CloseExtPopup();
    if (p.open && !g.extPopup) {
        // Tagged for the render process (see NeonApp::OnBrowserCreated), in the profile's own context, where the
        // extensions are installed. It starts empty: extpopup::PopupScript() has to be registered as a "new
        // document" script before the extension's page is loaded, because chrome.tabs is there only after that.
        CefRefPtr<CefDictionaryValue> extra = CefDictionaryValue::Create();
        extra->SetBool("nnExtPopup", true);
        g.creatingExtPopup = true;
        CefBrowserHost::CreateBrowserSync(ChildInfo(r), g_client.get(), L"about:blank", BrowserSettings(), extra, g.reqCtx);
        g.creatingExtPopup = false;
        if (CefRefPtr<CefBrowser> pop = g.extPopup) {
            g.openingExtPopup = true;
            CefRefPtr<CefDictionaryValue> script = CefDictionaryValue::Create();
            std::string pageUrl;
            if (Tab* a = Active()) if (a->browser && a->browser->GetMainFrame()) pageUrl = a->browser->GetMainFrame()->GetURL().ToString();
            script->SetString("source", extpopup::PopupScriptFor(pageUrl));
            pop->GetHost()->ExecuteDevToolsMethod(0, "Page.enable", nullptr);
            pop->GetHost()->ExecuteDevToolsMethod(0, "Page.addScriptToEvaluateOnNewDocument", script);
            FocusPage();   // a new browser counts as the last active window: the page goes back to being it, before the script asks
            pop->GetMainFrame()->LoadURL(url);
            g.openingExtPopup = false;
            if (g.extPopup == pop) Place(pop, r, true, true);
        } else g.extSession.Closed();
    } else if (p.move && g.extPopup) {
        Place(g.extPopup, r, true, true);
    }
}

static void ExtPopupEvent(extpopup::Event e) {
    RunExtPopupPlan(g.extSession.On(e, ExtBounds(), (int)g.dpi), L"");
}

// ---- turning an extension on or off ----
// CEF 158 has no extension API, so a hidden browser shows chrome://extensions and extctl's script runs in it
// through the DevTools protocol (chrome.management is there). It has no window of its own to see: it is
// 0x0 and hidden, and out of the tab, focus and request-blocking logic like the popup panel.

static void ExtCtlEnsure();

// The window's side of extctl::Switcher (the sequencing itself is in src/extctl.cpp): the hidden page,
// its Runtime.evaluate calls, the retry timer and the state the list page reads. Runs on the window thread.
class ExtCtlHost : public extctl::Host {
public:
    bool EnsurePage() override { ExtCtlEnsure(); return g.extCtl != nullptr; }
    bool PageReady() override {
        if (!g.extCtl) return false;
        CefRefPtr<CefFrame> frame = g.extCtl->GetMainFrame();
        return frame && frame->GetURL().ToString().rfind("chrome://extensions", 0) == 0;
    }
    int Evaluate(const std::string& script) override {
        CefRefPtr<CefDictionaryValue> params = CefDictionaryValue::Create();
        params->SetString("expression", script);
        params->SetBool("returnByValue", true);
        params->SetBool("awaitPromise", true);
        return g.extCtl->GetHost()->ExecuteDevToolsMethod(0, "Runtime.evaluate", params);
    }
    void Retry(unsigned ms) override { SetTimer(g.hwnd, TIMER_EXTCTL, ms, nullptr); }
    void Publish(const std::wstring& id, bool enabled) override {
        std::lock_guard<std::mutex> lk(g_extEnabledMu);
        g_extEnabled[id] = enabled;
    }
};
static ExtCtlHost g_extHost;

// The answer of Runtime.evaluate comes back here, on the window thread.
class ExtCtlObserver : public CefDevToolsMessageObserver {
public:
    void OnDevToolsMethodResult(CefRefPtr<CefBrowser>, int messageId, bool success, const void* result, size_t size) override {
        const std::string text = (result && size) ? std::string(static_cast<const char*>(result), size) : std::string();
        g.extSwitch.Answer(g_extHost, messageId, success, text);
    }
    IMPLEMENT_REFCOUNTING(ExtCtlObserver);
};

// Makes the hidden browser on first use; the observer above hears its DevTools answers.
static void ExtCtlEnsure() {
    if (g.extCtl) return;
    CefRefPtr<CefDictionaryValue> extra = CefDictionaryValue::Create();
    extra->SetBool("nnExtCtl", true);
    g.creatingExtCtl = true;
    CefRefPtr<CefBrowser> b = CefBrowserHost::CreateBrowserSync(ChildInfo(RECT{ 0, 0, 0, 0 }), g_client.get(), L"chrome://extensions/",
                                                                BrowserSettings(), extra, g.reqCtx);
    g.creatingExtCtl = false;
    if (!b) return;
    if (HWND w = b->GetHost()->GetWindowHandle()) {
        SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(w, SW_HIDE);
    }
    g.extCtlReg = b->GetHost()->AddDevToolsMessageObserver(new ExtCtlObserver());
}

// Queues the switch; it runs once the page shows the extensions page (right after it is made it may still be
// about:blank): until then the timer asks again, for 15 seconds (extctl::Switcher::MAX_TRIES).
static void SetExtensionEnabled(const std::wstring& id, bool on) {
    if (g.incognito || g.closing) return;
    g.extSwitch.Request(g_extHost, id, on);
}

// A request from the toolbar. What is opened is built from an extension that is listed, never from an address
// the toolbar names.
static void OpenExtPopup(const std::wstring& id, int anchorRightCss) {
    if (g.incognito || g.closing) return;
    const std::wstring url = extlist::PageUrl(extscan::Installed(ProfileDir()), id, L"popup");
    if (url.empty()) return;
    const int anchor = MulDiv(std::max(0, anchorRightCss), (int)g.dpi, 96);
    RunExtPopupPlan(g.extSession.Request(id, anchor, ExtBounds(), (int)g.dpi), url);
}

static void EnsureWaHeader();

static void EnsureDockBrowser(int idx) {
    if (idx < 0 || idx >= 3 || g.dockBrowsers[idx]) return;
    g.dockCreating = idx;
    CefBrowserHost::CreateBrowserSync(ChildInfo(WaBrowserRect()), g_client.get(), DOCK_APPS[idx].url, BrowserSettings(), nullptr, g.reqCtx);
    g.dockCreating = -1;
}

// Carries out a plan from dock::SetOpen or dock::Select in the one order the plan lists.
static void RunDockPlan(const dock::Plan& plan) {
    if (plan.ensureHeader) EnsureWaHeader();
    if (plan.ensureBrowser >= 0) EnsureDockBrowser(plan.ensureBrowser);
    if (plan.collectGarbage) {
        for (int i = 0; i < dock::APPS; i++) {
            if (g.dockBrowsers[i]) g.dockBrowsers[i]->GetHost()->ExecuteDevToolsMethod(0, "HeapProfiler.collectGarbage", CefDictionaryValue::Create());
        }
    }
    if (plan.layout) Layout();
    if (plan.backgroundLimit) ApplyBackgroundLimit();
    if (plan.focusApp >= 0 && g.dockBrowsers[plan.focusApp]) {
        if (HWND ww = g.dockBrowsers[plan.focusApp]->GetHost()->GetWindowHandle()) ::SetFocus(ww);
        g.dockBrowsers[plan.focusApp]->GetHost()->SetFocus(true);
    }
    if (plan.focusPage) FocusPage();
    if (plan.invalidateHeader && g.waHeader) InvalidateRect(g.waHeader, nullptr, FALSE);
    if (plan.sendState) SendState();
}

static void SelectDockApp(int idx) {
    RunDockPlan(dock::Select(g.dockState, idx));
}

static void SetWaOpen(bool open) {
    if (open && !g.dockState.open) StartOpenAnim(true);
    else if (!open) StopOpenAnim(true);
    RunDockPlan(dock::SetOpen(g.dockState, open));
}

// Commands from the panel page (see OnChromeCommand).
static void OnPerfCommand(const std::wstring& cmd, const std::wstring& arg) {
    int id = _wtoi(arg.c_str());
    if (cmd == L"perf.clean") CleanMemory();
    else if (cmd == L"perf.unload") { UnloadTab(id); }
    else if (cmd == L"perf.close") { if (FindTab(id)) CloseTab(id); }
    else if (cmd == L"perf.unloadbg") {
        // all background tabs except those that must stay awake (sound, typed text, kept-awake sites)
        const sleeppolicy::BackgroundUnload plan = sleeppolicy::PlanUnloadBackground(SleepFacts(), GetTickCount64());
        for (int i : plan.tabs) UnloadTab(i);
        if (plan.kept) ShowNotice(std::to_wstring(plan.kept) + L" TAB" + (plan.kept == 1 ? L"" : L"S") + L" KEPT AWAKE (SOUND, TYPED TEXT OR KEEP-AWAKE SITE)");
    }
    else if (cmd == L"perf.mute") ToggleMute(id);
    else if (cmd == L"perf.keep") ToggleKeepAwake(id);
    else if (cmd == L"perf.unkeep") sites::Remove(sites::List::KeepAwake, arg);
    else if (cmd == L"perf.ram") settings::Set(Setting::RamLimitMB, arg);
    else if (cmd == L"perf.bg") settings::Set(Setting::BgLimit, arg);
    else if (cmd == L"perf.bat") settings::Set(Setting::BatterySaver, arg);
    else if (cmd == L"perf.batauto") settings::Set(Setting::BatteryAuto, arg);
    else if (cmd == L"perf.net") settings::Set(Setting::NetLimitKB, arg);
    else if (cmd == L"perf.netall") settings::Set(Setting::NetLimitAll, arg);
    else if (cmd == L"perf.hide") SetPanelOpen(false);
    RequestPerfSample([] { PushPerf(); });
}

static void ToggleReaderMode() {
    Tab* a = Active();
    if (!a || !a->browser) return;
    std::wstring u = DisplayUrl(a);
    if (!CanReaderUrl(u)) { ShowNotice(L"READER MODE IS FOR WEB PAGES ONLY"); return; }
    a->readerMode = !a->readerMode;
    // The script is ui/reader.js, embedded as a resource; the settings ride in front of it as
    // one line of JSON, since the file on its own cannot know them.
    static std::wstring readerJs;
    if (readerJs.empty()) {
        std::string raw;
        if (LoadUi(IDR_READER_JS, raw)) readerJs = Wide(raw);
    }
    if (!readerJs.empty()) {
        std::wstring rTheme = settings::Text(Setting::ReaderTheme), rFont = settings::Text(Setting::ReaderFont);
        int rSize = settings::Number(Setting::ReaderSize);
        std::wstring js = L"window.__nnReaderDef={theme:" + JsonStr(rTheme) + L",font:" + JsonStr(rFont) +
                          L",size:" + std::to_wstring(rSize) + L"};" + readerJs;
        a->browser->GetMainFrame()->ExecuteJavaScript(js, u, 0);
    }
    SendState();
}

static void OpenPalette(bool splitPartner) {
    if (!g.chrome) return;
    if (g.fullscreen) { g.fsUser = false; g.fsElement = false; UpdateFullscreen(); }
    Tab* a = Active();
    std::wstring curUrl = a ? DisplayUrl(a) : L"";
    bool canStar = !g.incognito && a && store::Recordable(curUrl);
    bool starred = canStar && store::FindBookmark(curUrl);

    chromestate::PaletteView p;
    p.splitPartner = splitPartner;
    const std::vector<Tab*> all = AllTabs();
    const tabs::Panes split = g.strip.Held();
    for (Tab* t : all) {
        const tabs::Workspace* w = g.strip.FindWorkspace(t->workspace());
        chromestate::PaletteTab pt;
        pt.id = t->id();
        pt.title = t->title;
        pt.url = DisplayUrl(t);
        pt.workspace = t->workspace();
        pt.hasWorkspace = w != nullptr;
        if (w) { pt.wsName = w->name; pt.wsColor = w->color; }
        pt.pinned = t->pinned();
        pt.muted = t->muted;
        pt.audible = t->audible;
        pt.discarded = t->discarded;
        pt.inSplit = split.Has(t->id());
        pt.splitLeft = t->id() == split.left;
        pt.active = t->id() == g.strip.Active();
        p.tabs.push_back(std::move(pt));
    }
    {
        const proxyconn::State s = Proxy().Snapshot();
        p.proxyOn = s.enabled;
        proxies::Profile used;
        if (proxies::Find(s.activeId, used)) p.proxyName = used.name;
    }
    p.activePinned = a && a->pinned();
    p.activeMuted = a && a->muted;
    p.hasActive = a != nullptr;
    p.canReopen = !g.closed.empty();
    p.canStar = canStar;
    p.starred = starred;
    p.forceDark = On(Setting::ForceDark);
    p.darkHost = Wide(sites::EntryFor(sites::List::ForceDark, WebHost(curUrl)));
    p.darkExempt = sites::Excepted(sites::List::ForceDark, WebHost(curUrl));
    p.blockAds = On(Setting::BlockAds);
    p.blockTrackers = On(Setting::BlockTrackers);
    p.scanlines = On(Setting::Scanlines);
    p.bookmarksBar = On(Setting::BookmarksBar);
    p.perfPanel = g.panelOpen;
    p.waOpen = g.dockState.open;
    p.waUnread = dock::TotalUnread(g.dockState);
    p.splitActive = static_cast<bool>(split);
    p.canReader = a && CanReaderUrl(curUrl);
    p.readerMode = a && a->readerMode;
    p.incognito = g.incognito;
    p.keysJson = commands::KeysJson();     // the badges show the user's own shortcuts
    p.themeJson = ThemeStateJson();

    FocusChrome();
    RunInChrome(L"window.__nn&&window.__nn(" + chromestate::BuildPalette(p) + L")");
}

static void ToggleCaretBrowsing();

static void Toggle(Setting id) { settings::SetNumber(id, settings::Flag(id) ? 0 : 1); }

static void ExecCmd(Cmd cmd) {
    Tab* a = Active();
    CefRefPtr<CefBrowser> b = a ? a->browser : nullptr;
    switch (cmd) {
    case Cmd::NewTab: CreateTab(NEWTAB, true); break;
    case Cmd::Palette: OpenPalette(false); break;
    case Cmd::SearchTabs:
        if (!g.chrome) break;
        if (g.fullscreen) { g.fsUser = false; g.fsElement = false; UpdateFullscreen(); }
        FocusChrome();
        RunInChrome(L"window.__nn&&window.__nn(" + chromestate::Plain(L"toggleTabList") + L")");
        break;
    case Cmd::PinTab: if (a) SetPinned(a->id(), !a->pinned()); break;
    case Cmd::MuteTab: if (a) ToggleMute(a->id()); break;
    case Cmd::SplitView: ToggleSplitView(); break;
    case Cmd::SplitSwap: SwapSplitPanes(); break;
    case Cmd::SplitRotate: RotateSplitLayout(); break;
    case Cmd::SplitFocusLeft:
        if (const tabs::Panes split = g.strip.Held(); split && split.left) SelectTab(split.left, true);
        break;
    case Cmd::SplitFocusRight:
        if (const tabs::Panes split = g.strip.Held(); split && split.right) SelectTab(split.right, true);
        break;
    case Cmd::ReaderMode: ToggleReaderMode(); break;
    case Cmd::ForceDark: Toggle(Setting::ForceDark); break;
    case Cmd::LightMode: Toggle(Setting::LightMode); break;
    case Cmd::ToggleSideTabs:
        settings::Set(Setting::TabLayout, settings::Text(Setting::TabLayout) == L"side" ? L"top" : L"side");
        break;
    case Cmd::ToggleSideTabsCollapsed: Toggle(Setting::SideTabsCollapsed); break;
    case Cmd::DarkExempt: ToggleDarkExemptForActive(); break;
    case Cmd::ProxyToggle: {
        if (!Proxy().SetEnabled(-1)) {
            ApplyProxyPrefs();
            SendState();
            ShowNotice(L"PROXY TUNNEL OFF");
        }
        break;
    }
    case Cmd::Caret: ToggleCaretBrowsing(); break;
    case Cmd::CopyClean: if (a) CopyCleanUrlToClipboard(DisplayUrl(a)); break;
    case Cmd::Incognito: if (g.incognito) CreateTab(NEWTAB, true); else LaunchIncognito(L""); break;
    case Cmd::Performance: SetPanelOpen(!g.panelOpen); break;
    case Cmd::SocialDock: SetWaOpen(!g.dockState.open); break;
    case Cmd::CloseTab: if (a) CloseTab(a->id()); break;
    case Cmd::Home: if (b) b->GetMainFrame()->LoadURL(HomeUrl()); break;
    case Cmd::Reload:
        if (b) { if (!a->errorUrl.empty()) b->GetMainFrame()->LoadURL(a->errorUrl); else b->Reload(); }
        break;
    case Cmd::Stop: if (b) b->StopLoad(); break;
    case Cmd::Back: if (b && b->CanGoBack()) b->GoBack(); break;
    case Cmd::Forward: if (b && b->CanGoForward()) b->GoForward(); break;
    case Cmd::FocusAddress: FocusUrl(); break;
    case Cmd::Print: if (b) b->GetHost()->Print(); break;
    case Cmd::NextTab: case Cmd::PrevTab:
        if (const int id = g.strip.Neighbour(cmd == Cmd::NextTab ? 1 : -1)) SelectTab(id, true);
        break;
    case Cmd::ZoomIn: if (b) b->GetHost()->Zoom(CEF_ZOOM_COMMAND_IN); break;
    case Cmd::ZoomOut: if (b) b->GetHost()->Zoom(CEF_ZOOM_COMMAND_OUT); break;
    case Cmd::ZoomReset: if (b) b->GetHost()->Zoom(CEF_ZOOM_COMMAND_RESET); break;
    case Cmd::BlockAds: Toggle(Setting::BlockAds); break;
    case Cmd::BlockTrackers: Toggle(Setting::BlockTrackers); break;
    case Cmd::Scanlines: Toggle(Setting::Scanlines); break;
    case Cmd::Fullscreen: g.fsUser = !g.fullscreen; if (!g.fsUser) g.fsElement = false; UpdateFullscreen(); break;
    case Cmd::DevTools:
        if (Tab* t = Active()) {
            if (t->dev) { t->browser->GetHost()->CloseDevTools(); FocusPage(); }   // F12 again closes them
            else OpenDevTools(t, CefPoint());
        }
        break;
    case Cmd::About: ShowAbout(); break;
    case Cmd::Help: CreateTab(DOCS_URL, true); break;
    case Cmd::UpdateCheck: StartUpdateCheck(true); break;
    case Cmd::UpdateAuto: Toggle(Setting::AutoUpdate); break;
    case Cmd::UpdateRestart: g.updRelaunch = true; PostMessageW(g.hwnd, WM_CLOSE, 0, 0); break;
    case Cmd::UpdatePage: if (!g.upd.page().empty()) CreateTab(g.upd.page(), true); break;
    case Cmd::Find: OpenFind(); break;
    case Cmd::FindNext: case Cmd::FindPrev:
        if (!g.findOpen) OpenFind();
        else DoFind(cmd == Cmd::FindNext);
        break;
    case Cmd::Reopen:
        if (!g.closed.empty()) {
            ClosedTab c = g.closed.back();
            g.closed.pop_back();
            if (c.wsId != g.strip.ActiveWorkspace()) SwitchWorkspace(c.wsId);   // nothing, when it is gone
            CreateTab(c.url, true, c.index);
            if (c.pinned) SetPinned(g.strip.Active(), true);
        }
        break;
    case Cmd::Bookmark: ToggleBookmark(); break;
    case Cmd::Bookmarks: OpenPage(BOOKMARKS_PAGE); break;
    case Cmd::BookmarksBar: Toggle(Setting::BookmarksBar); break;
    case Cmd::History: OpenPage(HISTORY_PAGE); break;
    case Cmd::Downloads: OpenPage(DOWNLOADS_PAGE); break;
    case Cmd::Extensions: OpenPage(EXTENSIONS_PAGE); break;
    case Cmd::Settings: OpenPage(SETTINGS_PAGE); break;
    }
    // zoom changes are async; refresh the status bar shortly after
    if (cmd == Cmd::ZoomIn || cmd == Cmd::ZoomOut || cmd == Cmd::ZoomReset) SetTimer(g.hwnd, TIMER_ZOOM, 150, nullptr);
}

static bool HandleShortcutKey(bool ctrl, bool shift, bool alt, bool repeat, int vk) {
    using commands::Action;
    const Action a = commands::OnKey(commands::Where::Page, ctrl, shift, alt, repeat, vk);
    switch (a.kind) {
    case Action::None: break;
    case Action::Swallow: return true;
    case Action::Run: ExecCmd(a.id); return true;
    case Action::LeaveFullscreen:
        if (!g.fsUser) break;
        ExecCmd(Cmd::Fullscreen);
        return true;
    case Action::GoToTab: {
        const int id = g.strip.Numbered(a.number);
        if (!id) break;
        SelectTab(id, true);
        return true;
    }
    case Action::GoToWorkspace: {
        const size_t i = (size_t)(a.number - 1);
        if (i >= g.strip.Workspaces().size()) break;
        SwitchWorkspace(g.strip.Workspaces()[i].id);
        return true;
    }
    case Action::CycleFocus: {
        HWND f = GetFocus();
        HWND cw = g.chrome ? g.chrome->GetHost()->GetWindowHandle() : nullptr;
        if (cw && (f == cw || IsChild(cw, f))) {
            RunInChrome(L"window.__nn&&window.__nn(" + chromestate::CycleFocus(shift) + L")");
        } else {
            FocusUrl();
        }
        return true;
    }
    }
    return false;
}

static void ToggleCaretBrowsing() {
    CefRefPtr<CefRequestContext> ctx = g.reqCtx ? g.reqCtx : CefRequestContext::GetGlobalContext();
    CefRefPtr<CefValue> curVal = ctx->GetPreference("settings.a11y.caretbrowsing.enabled");
    bool cur = curVal && curVal->GetType() == VTYPE_BOOL && curVal->GetBool();
    bool next = !cur;
    if (!cur) {
        DlgState st;
        st.title = L"CARET BROWSING (F7)";
        st.message = L"Turn on Caret Browsing?\nYou can navigate web pages and select text with the keyboard cursor.\nPress F7 again at any time to turn it off.";
        st.buttons = { { L"TURN ON", 1 }, { L"CANCEL", 0 } };
        st.defId = 1; st.cancelId = 0;
        if (winui::RunDialog(UiEnv(), st) != 1) return;
    }
    CefRefPtr<CefValue> v = CefValue::Create();
    v->SetBool(next);
    CefString err;
    ctx->SetPreference("settings.a11y.caretbrowsing.enabled", v, err);
    ShowNotice(next ? L"CARET BROWSING ON (F7 TO TURN OFF)" : L"CARET BROWSING OFF");
}

static std::wstring OriginHost(const std::wstring& o) {
    size_t s = o.find(L"://");
    std::wstring h = s == std::wstring::npos ? o : o.substr(s + 3);
    h = h.substr(0, h.find_first_of(L"/?#"));
    for (auto& c : h) c = (wchar_t)towupper(c);
    return h.empty() ? L"THIS PAGE" : h;
}

// What a permission request is for, one line each.
static std::wstring PermissionLines(bool media, uint32_t p) {
    std::wstring o;
    for (const auto& k : PermKeys(media, p))
        if (const permissions::Info* info = permissions::Find(k)) { o += L"  - "; o += info->ask; o += L"\n"; }
    if (!o.empty()) o.pop_back();
    return o;
}

// Shows one request and answers its callback.
static void ShowDlgReq(DlgReq& r) {
    // the window is closing: the request is answered without being shown (asks::UnshownAnswer)
    auto cancelAll = [&] {
        switch (asks::UnshownAnswer(r.kind)) {
        case asks::Unshown::Leave: if (r.js) r.js->Continue(true, CefString()); break;
        case asks::Unshown::Refuse: if (r.js) r.js->Continue(false, CefString()); if (r.media) r.media->Cancel(); break;
        case asks::Unshown::Dismiss: if (r.perm) r.perm->Continue(CEF_PERMISSION_RESULT_DISMISS); break;
        }
    };
    if (g.closing) { cancelAll(); return; }
    std::wstring origin;
    std::vector<std::wstring> keys;
    bool embedded = false;   // Perm/Media asked by a frame whose site is not the page's own
    if (r.kind == asks::Kind::Perm || r.kind == asks::Kind::Media) {
        origin = OriginOf(r.origin);
        keys = PermKeys(r.kind == asks::Kind::Media, r.perms);
        // A frame of another site (an embedded player, an ad) asks on behalf of the page that holds it. What the
        // user chose for that site on its own page is not an answer for this page: a saved block still holds, a
        // saved allow does not, and the answer given here is not remembered.
        embedded = OriginOf(r.topUrl) != origin;
        // a choice made for this site before (in the site panel or by an earlier answer): no second question
        std::vector<int> saved;
        if (!origin.empty()) for (const auto& k : keys) saved.push_back(permissions::Get(origin, k));
        asks::Saved pre = asks::SavedFor(r.kind, !origin.empty(), saved);
        if (embedded && pre == asks::Saved::Allow) pre = asks::Saved::Ask;
        if (pre != asks::Saved::Ask) {
            const bool allow = pre == asks::Saved::Allow;
            if (r.perm) r.perm->Continue(allow ? CEF_PERMISSION_RESULT_ACCEPT : CEF_PERMISSION_RESULT_DENY);
            if (r.media) { if (allow) r.media->Continue(r.perms); else r.media->Cancel(); }
            return;
        }
    }
    if (r.tabId) if (Tab* t = FindTab(r.tabId)) if (t->id() != g.strip.Active()) SelectTab(t->id(), false);   // the page that asks is shown

    DlgState st;
    std::wstring host = OriginHost(r.origin);
    switch (r.kind) {
    case asks::Kind::Alert:
        st.title = host + L" SAYS"; st.message = r.message;
        st.buttons = { { L"OK", 1 } };
        break;
    case asks::Kind::Confirm:
        st.title = host + L" SAYS"; st.message = r.message;
        st.buttons = { { L"OK", 1 }, { L"CANCEL", 0 } };
        break;
    case asks::Kind::Prompt:
        st.title = host + L" SAYS"; st.message = r.message;
        { DlgField f; f.value = r.defText; st.fields.push_back(f); }
        st.buttons = { { L"OK", 1 }, { L"CANCEL", 0 } };
        break;
    case asks::Kind::Unload:
        st.title = host + (r.isReload ? L" - RELOAD?" : L" - LEAVE?");
        st.message = r.isReload ? L"Reload this site?\nChanges you made may not be saved." : L"Leave this site?\nChanges you made may not be saved.";
        st.buttons = { { r.isReload ? L"RELOAD" : L"LEAVE", 1 }, { L"STAY", 0 } };
        break;
    case asks::Kind::PwSave: {
        bool exists = passwords::Has(r.origin, r.defText);
        st.title = host + (exists ? L" - UPDATE PASSWORD?" : L" - SAVE PASSWORD?");
        st.message = (exists ? L"Replace the saved password for " : L"Save the password for ") + (r.defText.empty() ? std::wstring(L"this account") : r.defText) +
                     L" on " + r.origin + L"?" + (r.origin.rfind(L"http://", 0) == 0 ? L"\nThis site is not encrypted (http)." : L"") +
                     L"\nIt is stored encrypted with your Windows account.";
        st.buttons = { { exists ? L"UPDATE" : L"SAVE", 1 }, { L"NEVER FOR THIS SITE", 2 }, { L"NOT NOW", 0 } };
        break;
    }
    case asks::Kind::Perm: case asks::Kind::Media:
        st.title = host + L" WANTS TO";
        st.message = PermissionLines(r.kind == asks::Kind::Media, r.perms) +
                     (embedded ? L"\nThis is a frame inside another site. Your answer is not remembered." :
                      g.incognito ? L"\nYour answer is kept until this window closes." : L"\nYour answer is remembered for this site.") +
                     L"\nChange it any time from the lock icon in the address bar.";
        st.buttons = { { L"ALLOW", 1 }, { L"BLOCK", 2 } };
        break;
    }
    const asks::Layout layout = asks::LayoutOf(r.kind);   // which button Enter and Esc pick
    st.defId = layout.defaultButton; st.cancelId = layout.cancelButton;
    int res = winui::RunDialog(UiEnv(), st);

    switch (r.kind) {
    case asks::Kind::Alert: case asks::Kind::Confirm: case asks::Kind::Unload: r.js->Continue(asks::Accepted(res), CefString()); break;
    case asks::Kind::Prompt: r.js->Continue(asks::Accepted(res), st.fields[0].value); break;
    case asks::Kind::PwSave:
        switch (asks::PasswordReply(res)) {
        case asks::PwReply::Store: passwords::Store(r.origin, r.defText, r.secret); break;
        case asks::PwReply::NeverForSite: passwords::NeverAdd(r.origin); break;
        case asks::PwReply::Nothing: break;
        }
        if (!r.secret.empty()) SecureZeroMemory(&r.secret[0], r.secret.size() * sizeof(wchar_t));
        break;
    case asks::Kind::Perm: {
        const int kept = asks::SiteAnswerFor(res, !origin.empty() && !embedded);
        if (kept != permissions::ASK) for (const auto& k : keys) permissions::Set(origin, k, kept);
        const asks::PermReply reply = asks::PermissionReply(res);
        r.perm->Continue(reply == asks::PermReply::Accept ? CEF_PERMISSION_RESULT_ACCEPT :
                         reply == asks::PermReply::Deny ? CEF_PERMISSION_RESULT_DENY : CEF_PERMISSION_RESULT_DISMISS);
        SendState();
        break;
    }
    case asks::Kind::Media: {
        const int kept = asks::SiteAnswerFor(res, !origin.empty() && !embedded);
        if (kept != permissions::ASK) for (const auto& k : keys) permissions::Set(origin, k, kept);
        if (asks::Accepted(res)) r.media->Continue(r.perms); else r.media->Cancel();
        SendState();
        break;
    }
    }
}

// Dialogs one after the other, in the order they came (asks::Serial): a page that opens several, or two
// tabs asking at once, gets them in turn.
static void OnDialogMsg(std::unique_ptr<DlgReq> r) {
    if (!g.dlgQueue.Push(std::move(r))) return;   // another dialog is on screen: this one follows it
    for (;;) {
        std::unique_ptr<DlgReq> next;
        if (!g.dlgQueue.Pop(next)) break;
        ShowDlgReq(*next);
    }
}

static void ShowMenu(int cssRightGap, int cssY, double ratio) {
    // A click on ≡ while the menu is open first closes it (the menu loses focus);
    // that same click must not open it again.
    if (GetTickCount64() - winui::MenuClosedAt() < 250) return;
    std::vector<MenuItem> m;
    auto add = [&](Cmd cmd, std::wstring text, std::wstring keys = L"", bool disabled = false, bool checked = false) {
        MenuItem it; it.cmd = (int)cmd; it.text = std::move(text); it.keys = std::move(keys); it.disabled = disabled; it.checked = checked;
        m.push_back(std::move(it));
    };
    auto sep = [&] { m.push_back(MenuItem()); };
    // The icon (a Segoe Fluent Icons glyph) of the row just added.
    auto icon = [&](const wchar_t* glyph) { m.back().icon = glyph; };
    // Rows that are not a Cmd: ids after the last one, handled here.
    const int MENU_PASSWORDS = (int)Cmd::Count + 1, MENU_EXIT = (int)Cmd::Count + 2;
    auto addLocal = [&](int id, std::wstring text, const wchar_t* glyph) {
        MenuItem it; it.cmd = id; it.text = std::move(text); it.icon = glyph;
        m.push_back(std::move(it));
    };
    // The update action is listed only when an update is ready (restart) or available (download),
    // at the very top where it is hard to miss.
    const updstate::MenuItem updItem = g.upd.MenuOffer(g.incognito);
    if (updItem.kind == updstate::MenuItem::Kind::Restart) { add(Cmd::UpdateRestart, updItem.label); icon(L"\xE895"); m.back().accent = true; sep(); }
    else if (updItem.kind == updstate::MenuItem::Kind::Download) { add(Cmd::UpdatePage, updItem.label); icon(L"\xE896"); m.back().accent = true; sep(); }
    add(Cmd::NewTab, L"New tab", commands::Shortcut(Cmd::NewTab)); icon(L"\xE710");
    add(Cmd::Incognito, g.incognito ? L"New incognito tab" : L"New incognito window", commands::Shortcut(Cmd::Incognito)); icon(L"\xE727");
    add(Cmd::Reopen, L"Reopen closed tab", commands::Shortcut(Cmd::Reopen), g.closed.empty()); icon(L"\xE7A7");
    add(Cmd::Palette, L"Command palette", commands::Shortcut(Cmd::Palette)); icon(L"\xE756");
    sep();
    addLocal(MENU_PASSWORDS, L"Passwords", L"\xE192");
    add(Cmd::Bookmarks, L"Bookmarks", commands::Shortcut(Cmd::Bookmarks)); icon(L"\xE734");
    add(Cmd::History, g.incognito ? L"History (off in incognito)" : L"History", commands::Shortcut(Cmd::History), g.incognito); icon(L"\xE81C");   // nothing is recorded in an incognito window
    add(Cmd::Downloads, L"Downloads", commands::Shortcut(Cmd::Downloads)); icon(L"\xE896");
    add(Cmd::Extensions, L"Extensions", commands::Shortcut(Cmd::Extensions)); icon(L"\xEA86");
    sep();
    add(Cmd::ZoomIn, L"Zoom in", commands::Shortcut(Cmd::ZoomIn)); icon(L"\xE8A3");
    add(Cmd::ZoomOut, L"Zoom out", commands::Shortcut(Cmd::ZoomOut)); icon(L"\xE71F");
    add(Cmd::ZoomReset, L"Reset zoom", commands::Shortcut(Cmd::ZoomReset)); icon(L"\xE73F");
    sep();
    add(Cmd::Find, L"Find in page", commands::Shortcut(Cmd::Find)); icon(L"\xE721");
    {
        Tab* act = Active();
        bool canR = act && CanReaderUrl(DisplayUrl(act));
        add(Cmd::ReaderMode, canR ? L"Reader mode" : L"Reader mode (not available here)", commands::Shortcut(Cmd::ReaderMode), !canR, act && act->readerMode); icon(L"\xE736");
    }
    add(Cmd::Print, L"Print", commands::Shortcut(Cmd::Print)); icon(L"\xE749");
    sep();
    const bool split = (bool)g.strip.Held();
    add(Cmd::SplitView, L"Split view", commands::Shortcut(Cmd::SplitView), false, split); icon(L"\xE745");
    add(Cmd::Fullscreen, L"Fullscreen", commands::Shortcut(Cmd::Fullscreen), false, g.fullscreen); icon(L"\xE740");
    add(Cmd::Scanlines, L"Scanlines", commands::Shortcut(Cmd::Scanlines), false, On(Setting::Scanlines)); icon(L"\xE7F8");
    sep();
    add(Cmd::DevTools, L"Developer tools", commands::Shortcut(Cmd::DevTools)); icon(L"\xE943");
    add(Cmd::Settings, L"Settings", commands::Shortcut(Cmd::Settings)); icon(L"\xE713");
    add(Cmd::Help, L"User guide", commands::Shortcut(Cmd::Help)); icon(L"\xE897");
    add(Cmd::About, L"About NeonNet"); icon(L"\xE946");
    addLocal(MENU_EXIT, L"Exit", L"\xE7E8");

    RECT c = ChromeRect();
    // Right edge of the ≡ button, measured from the right edge of the UI area, which we know
    // exactly in pixels. Only the small gap and the button's bottom go through the CSS-to-pixel
    // factor (devicePixelRatio, which is what Chromium actually uses), so a wrong factor can
    // only move the menu by a few pixels instead of hundreds.
    auto px = [&](double css) { return (int)lround(css * ratio); };
    POINT p{ c.right - px(cssRightGap), c.top + px(cssY) + px(2) };
    ClientToScreen(g.hwnd, &p);
    int cmd = winui::RunMenu(UiEnv(), std::move(m), p);
    if (cmd == MENU_PASSWORDS) OpenPage(PASSWORDS_PAGE);
    else if (cmd == MENU_EXIT) PostMessageW(g.hwnd, WM_CLOSE, 0, 0);
    else if (cmd) ExecCmd((Cmd)cmd);
}

// Right-click on a tab in the strip. cssX/cssY: the click inside the toolbar page, in CSS pixels.
static void ShowTabMenu(int id, int cssX, int cssY, double ratio) {
    Tab* t = FindTab(id);
    if (!t || GetTickCount64() - winui::MenuClosedAt() < 250) return;
    enum { T_PIN = 1, T_DUP, T_MUTE, T_SPLIT, T_SWAP, T_CLOSE_OTHERS, T_CLOSE, T_NEW_WS, T_MOVE_BASE = 100 };
    std::vector<MenuItem> m;
    auto add = [&](int cmd, std::wstring text, bool disabled = false) {
        MenuItem it; it.cmd = cmd; it.text = std::move(text); it.disabled = disabled;
        m.push_back(std::move(it));
    };
    add(T_PIN, t->pinned() ? L"Unpin tab" : L"Pin tab");
    add(T_DUP, L"Duplicate tab", DisplayUrl(t).empty());
    add(T_MUTE, t->muted ? L"Unmute tab" : L"Mute tab");
    const tabs::Panes split = g.strip.Held();
    if (split.Has(id)) {
        add(T_SWAP, L"Swap split panes");
        add(T_SPLIT, L"Exit split view");
    } else if (id != g.strip.Active()) {
        add(T_SPLIT, L"Split with active tab");
    } else {
        add(T_SPLIT, split ? L"Exit split view" : L"Split view");
    }
    m.push_back(MenuItem());
    std::vector<int> moveTargets;
    for (const auto& w : g.strip.Workspaces()) {
        if (w.id == t->workspace()) continue;
        int cmdId = T_MOVE_BASE + (int)moveTargets.size();
        moveTargets.push_back(w.id);
        add(cmdId, L"Move to " + w.icon + L" " + w.name);
    }
    if (g.strip.CanAddWorkspace()) add(T_NEW_WS, L"Move to new workspace");
    m.push_back(MenuItem());
    add(T_CLOSE_OTHERS, L"Close other tabs", g.strip.Others(id).empty());   // pinned tabs stay
    add(T_CLOSE, L"Close tab");

    RECT c = ChromeRect();
    if (!(ratio >= 0.5 && ratio <= 8)) ratio = g.dpi / 96.0;
    POINT p{ c.left + (int)lround(cssX * ratio), c.top + (int)lround(cssY * ratio) };
    ClientToScreen(g.hwnd, &p);
    int cmd = winui::RunMenu(UiEnv(), std::move(m), p, L"TAB", true);
    if (g.closing || !FindTab(id)) return;
    if (cmd >= T_MOVE_BASE && cmd < T_MOVE_BASE + (int)moveTargets.size()) {
        MoveTabToWorkspace(id, moveTargets[cmd - T_MOVE_BASE]);
        return;
    }
    switch (cmd) {
    case T_PIN: SetPinned(id, !FindTab(id)->pinned()); break;
    case T_DUP: { Tab* s = FindTab(id); CreateTab(DisplayUrl(s), true, g.strip.IndexOf(id) + 1); break; }
    case T_MUTE: ToggleMute(id); break;
    case T_SWAP: SwapSplitPanes(); break;
    case T_SPLIT:
        if (g.strip.Held().Has(id)) ToggleSplitView();
        else if (id != g.strip.Active()) SplitWithTab(id);
        else ToggleSplitView();
        break;
    case T_NEW_WS: CreateWorkspace(L"WS " + std::to_wstring(g.strip.NextWorkspaceId()), L"\u26A1", L"#ff2e97", id); break;
    case T_CLOSE_OTHERS:
        for (int i : g.strip.Others(id)) CloseTab(i);
        SelectTab(id, true);
        break;
    case T_CLOSE: CloseTab(id); break;
    }
}

static void ShowWsMenu(int wsId, int cssX, int cssY, double ratio) {
    const tabs::Workspace* w = g.strip.FindWorkspace(wsId);
    if (!w || GetTickCount64() - winui::MenuClosedAt() < 250) return;
    enum { W_SWITCH = 1, W_EDIT, W_NEW, W_DEL };
    std::vector<MenuItem> m;
    auto add = [&](int cmd, std::wstring text, bool disabled = false) {
        MenuItem it; it.cmd = cmd; it.text = std::move(text); it.disabled = disabled;
        m.push_back(std::move(it));
    };
    if (wsId != g.strip.ActiveWorkspace()) add(W_SWITCH, L"Switch to " + w->name);
    add(W_EDIT, L"Edit workspace...");
    add(W_NEW, L"New workspace...", !g.strip.CanAddWorkspace());
    m.push_back(MenuItem());
    add(W_DEL, L"Delete workspace", g.strip.Workspaces().size() <= 1);

    RECT c = ChromeRect();
    if (!(ratio >= 0.5 && ratio <= 8)) ratio = g.dpi / 96.0;
    POINT p{ c.left + (int)lround(cssX * ratio), c.top + (int)lround(cssY * ratio) };
    ClientToScreen(g.hwnd, &p);
    int cmd = winui::RunMenu(UiEnv(), std::move(m), p, L"WORKSPACE", true);
    if (g.closing) return;
    switch (cmd) {
    case W_SWITCH: SwitchWorkspace(wsId); break;
    case W_EDIT:
        FocusChrome();
        RunInChrome(L"window.__nn&&window.__nn(" + chromestate::WsEdit(wsId) + L")");
        break;
    case W_NEW:
        FocusChrome();
        RunInChrome(L"window.__nn&&window.__nn(" + chromestate::WsEdit(0) + L")");
        break;
    case W_DEL: DeleteWorkspace(wsId); break;
    }
}

// Right-click on a bookmarks bar item (or the bar itself).
static void ShowBookmarkMenu(long long id, bool isFolder, const std::wstring& url, int cssX, int cssY, double ratio) {
    if (GetTickCount64() - winui::MenuClosedAt() < 250) return;
    enum { B_OPEN = 1, B_NEWTAB, B_DEL, B_MGR, B_HIDE };
    std::vector<MenuItem> m;
    auto add = [&](int cmd, std::wstring text, bool disabled = false) {
        MenuItem it; it.cmd = cmd; it.text = std::move(text); it.disabled = disabled;
        m.push_back(std::move(it));
    };
    if (!isFolder && store::Recordable(url)) {
        add(B_OPEN, L"Open");
        add(B_NEWTAB, L"Open in new tab");
        m.push_back(MenuItem());
    }
    if (id > 0) {
        add(B_DEL, isFolder ? L"Delete folder" : L"Delete bookmark", g.incognito);
        m.push_back(MenuItem());
    }
    add(B_MGR, L"Bookmarks manager");
    add(B_HIDE, L"Hide bookmarks bar");

    RECT c = ChromeRect();
    if (!(ratio >= 0.5 && ratio <= 8)) ratio = g.dpi / 96.0;
    POINT p{ c.left + (int)lround(cssX * ratio), c.top + (int)lround(cssY * ratio) };
    ClientToScreen(g.hwnd, &p);
    int cmd = winui::RunMenu(UiEnv(), std::move(m), p, L"BOOKMARK", true);
    if (g.closing) return;
    switch (cmd) {
    case B_OPEN: if (Tab* a = Active()) if (a->browser && store::Recordable(url)) { a->browser->GetMainFrame()->LoadURL(url); FocusPage(); } break;
    case B_NEWTAB: if (store::Recordable(url)) CreateTab(url, true); break;
    case B_DEL: if (!g.incognito && id > 0 && store::DeleteBookmark(id)) { g.bmBarDirty = true; ScheduleSave(); SendState(); } break;
    case B_MGR: OpenPage(BOOKMARKS_PAGE); break;
    case B_HIDE: ExecCmd(Cmd::BookmarksBar); break;
    }
}

// The right-click menu. The chosen command goes back to Chromium, which runs it (or hands it to
// OnContextMenuCommand for NeonNet's own items).
// ---------------------------------------------------------------------------
// Clear browsing data. CEF has no "delete everything since" call, so:
//  - cookies are visited and deleted by their creation time (exact);
//  - site data (local storage, IndexedDB, service workers, cache storage ...) is deleted per
//    origin through the DevTools protocol, for the sites that had a cookie removed and the sites
//    in the history for that period (a best match: the engine keeps no list of sites to ask);
//  - the HTTP cache is always cleared completely, whatever the range (it only holds copies).
// Works on the incognito session when run from an incognito window. The rules and the order of the
// steps are in clearing.h; the code below is the CEF side of its Eraser seam.

// What the cookie visitor leaves for the window: what it removed, and the domains it named.
struct CookieVisit {
    int cookies = 0;
    std::set<std::wstring> hosts;
};

class CookieClearer : public CefCookieVisitor {
public:
    explicit CookieClearer(long long cutoffMs) : cutoffMs_(cutoffMs) {}
    bool Visit(const CefCookie& c, int, int, bool& deleteCookie) override {
        long long createdMs = c.creation.val / 1000 - 11644473600000LL;   // microseconds since 1601
        if (cutoffMs_ && createdMs < cutoffMs_) return true;
        deleteCookie = true;
        cookies_++;
        std::wstring host = CefString(&c.domain).ToWString();
        if (!host.empty() && host[0] == L'.') host.erase(0, 1);
        if (!host.empty()) hosts_.insert(host);
        return true;
    }
    // Released once the visit is over (also when there were no cookies): the window goes on with the
    // site data and then the history (clearing::Run::CookiesDone).
    ~CookieClearer() {
        auto* next = new CookieVisit;
        next->cookies = cookies_;
        next->hosts = std::move(hosts_);
        if (!g.hwnd || !PostMessageW(g.hwnd, WM_APP_CLEARSITES, 0, (LPARAM)next)) delete next;
    }
private:
    long long cutoffMs_ = 0;
    int cookies_ = 0;
    std::set<std::wstring> hosts_;
    IMPLEMENT_REFCOUNTING(CookieClearer);
};

// History from the cut-off on. Open tabs keep their (now missing) entry ids, which the store ignores.
static int ClearHistoryData(long long cutoffMs) {
    int n = store::ClearHistorySince(cutoffMs);
    if (n) { ScheduleSave(); SendState(); }
    return n;
}

// The CEF, DevTools and store side of "clear browsing data"; the order of the steps is in clearing::Run.
class WinEraser : public clearing::Eraser {
public:
    void ClearCache() override {
        // CefRequestContext::ClearHttpCache() crashes libcef in this (Chrome-style) build, in the
        // normal profile and in an incognito one. The DevTools command empties the cache of the
        // context of the tab it is sent to.
        for (Tab* t : AllTabs()) {
            if (!t->browser) continue;
            t->browser->GetHost()->ExecuteDevToolsMethod(0, "Network.clearBrowserCache", CefDictionaryValue::Create());
            break;
        }
    }
    bool ClearCookies(long long cutoffMs) override {
        CefRefPtr<CefRequestContext> ctx = g.reqCtx ? g.reqCtx : CefRequestContext::GetGlobalContext();
        CefRefPtr<CefCookieManager> cm = ctx->GetCookieManager(nullptr);
        if (!cm) return false;
        // the visitor's destructor posts WM_APP_CLEARSITES with what it removed; nothing waits for it here
        return cm->VisitAllCookies(new CookieClearer(cutoffMs));
    }
    int ClearSiteData(long long cutoffMs, const std::set<std::wstring>& hosts) override {
        std::set<std::wstring> origins;
        for (const auto& h : hosts) { origins.insert(L"https://" + h); origins.insert(L"http://" + h); }
        for (const auto& o : store::OriginsSince(cutoffMs, 500)) origins.insert(o);
        // pages open right now (cookies carry no port, history is empty in an incognito window)
        for (Tab* t : AllTabs()) {
            const std::wstring& u = t->url;
            if (u.rfind(L"http://", 0) != 0 && u.rfind(L"https://", 0) != 0) continue;
            if (u.rfind(UI_HOST, 0) == 0) continue;   // NeonNet's own pages hold no site data
            size_t slash = u.find(L'/', u.find(L"://") + 3);
            origins.insert(slash == std::wstring::npos ? u : u.substr(0, slash));
        }
        CefRefPtr<CefBrowser> b;
        for (Tab* t : AllTabs()) if (t->browser) { b = t->browser; break; }
        int n = 0;
        if (b) {
            for (const auto& o : origins) {
                if (n >= 600) break;
                CefRefPtr<CefDictionaryValue> p = CefDictionaryValue::Create();
                p->SetString("origin", o);
                p->SetString("storageTypes", "appcache,file_systems,indexeddb,local_storage,websql,service_workers,cache_storage");
                b->GetHost()->ExecuteDevToolsMethod(0, "Storage.clearDataForOrigin", p);
                n++;
            }
        }
        return n;
    }
    int ClearHistory(long long cutoffMs) override { return ClearHistoryData(cutoffMs); }
};

// One run for the process, driven on the window thread. The eraser is declared first so it outlives it.
static clearing::Run& ClearRun() {
    static WinEraser eraser;
    static clearing::Run run(eraser);
    return run;
}

static void ShowContextMenu(std::unique_ptr<CtxMenu> m) {
    if (g.closing) { m->callback->Cancel(); return; }
    if (GetTickCount64() - winui::MenuClosedAt() < 150) { m->callback->Cancel(); return; }   // the click that closed another menu
    int cmd = winui::RunMenu(UiEnv(), std::move(m->items), m->at, L"CONTEXT", true);
    if (cmd > 0) m->callback->Continue(cmd, EVENTFLAG_NONE);
    else m->callback->Cancel();
}

static void OnChromeCommand(const std::wstring& msg) {
    using toolbarcmd::Kind;
    const toolbarcmd::Request r = toolbarcmd::Parse(msg);   // the argument rules are in toolbarcmd.cpp
    if (!r.valid) return;
    Tab* a = Active();
    switch (r.kind) {
    case Kind::Unknown: break;
    case Kind::Ready: g.lastStateJson.clear(); SendState(); break;
    case Kind::Navigate:
        if (a && a->browser && !requests::IsScriptAddress(r.text)) {
            a->browser->GetMainFrame()->LoadURL(r.text);
            FocusPage();
        }
        break;
    case Kind::Back: ExecCmd(Cmd::Back); break;
    case Kind::Forward: ExecCmd(Cmd::Forward); break;
    case Kind::Reload: ExecCmd(Cmd::Reload); break;
    case Kind::Stop: ExecCmd(Cmd::Stop); break;
    case Kind::NewTab:
        if (!r.text.empty() && store::Recordable(r.text)) CreateTab(r.text, true);
        else ExecCmd(Cmd::NewTab);
        break;
    case Kind::Mute: ToggleMute(r.n[0]); break;
    case Kind::ProxyToggle:
        if (!Proxy().SetEnabled(r.n[0])) {
            ApplyProxyPrefs();
            SendState();
        }
        break;
    case Kind::ProxySelect:
        if (!Proxy().Select(r.n[0])) {
            ApplyProxyPrefs();
            SendState();
        }
        break;
    case Kind::ProxyWebRtc:
        Proxy().SetWebRtc(r.flag);
        ApplyProxyPrefs();
        SendState();
        break;
    case Kind::EngineSelect:
        if (engines::Select(r.text)) SendState();
        break;
    case Kind::Palette: OpenPalette(false); break;
    case Kind::Split: ExecCmd(Cmd::SplitView); break;
    case Kind::SplitSwap: ExecCmd(Cmd::SplitSwap); break;
    case Kind::SplitRotate: ExecCmd(Cmd::SplitRotate); break;
    case Kind::SplitWith: SplitWithTab(r.n[0]); break;
    case Kind::SplitDrag:
        // 2: floating (the card follows the pointer), 1: back inside the strip, 0: the drag is over
        if (r.n[0] == 2) {
            UpdateSplitDropPreview(true);
            UpdateTabDragGhost(r.n[1], r.n[2], r.n[3]);
        } else {
            HideTabDragGhost();
            UpdateSplitDropPreview(r.n[0] == 1);
        }
        break;
    case Kind::SplitDrop: SplitDropTab(r.n[0]); break;
    case Kind::Reader: ExecCmd(Cmd::ReaderMode); break;
    case Kind::Wa: SetWaOpen(!g.dockState.open); break;
    case Kind::DarkExempt: ToggleDarkExemptForActive(); break;
    case Kind::ShieldRefresh: g.lastStateJson.clear(); SendState(); break;
    case Kind::ShieldAds: ExecCmd(Cmd::BlockAds); break;
    case Kind::ShieldTrackers: ExecCmd(Cmd::BlockTrackers); break;
    case Kind::ShieldSiteAds:
    case Kind::ShieldSiteTrackers: {
        std::string site = ActiveShieldSiteUtf8(a);
        if (!site.empty()) {
            sites::Toggle(r.kind == Kind::ShieldSiteAds ? sites::List::Ads : sites::List::Trackers, site);
            if (a->browser) a->browser->Reload();
        }
        break;
    }
    case Kind::Exec:
        if (const Cmd id = commands::FromName(r.text); id != Cmd::None) ExecCmd(id);
        break;
    case Kind::ExtPopup:
        // the toolbar's extensions list: the extension, then the x of its button's right edge (CSS px)
        OpenExtPopup(r.text, r.n[0]);
        break;
    case Kind::Perf: ExecCmd(Cmd::Performance); break;
    case Kind::PerfCommand: OnPerfCommand(r.name, r.text); break;
    case Kind::Home: ExecCmd(Cmd::Home); break;
    case Kind::Dropdown: {
        // address bar suggestions / palette: the toolbar height they need (CSS px, 0 = closed), then
        // optionally x0, x1, y0 and the corner size of a cut-corner popup
        const int n = r.n[0], x0 = r.n[1], x1 = r.n[2], y0 = r.n[3], cut = r.n[4];
        if (g.chromeOverlay.SetDropdown(n, x0, x1, y0, cut)) UpdateChromeRegion();
        break;
    }
    case Kind::Scrim:
        // the command palette is open (1) or closed (0): dim the page behind it
        g.scrimOn = r.flag;
        ScrimSync();
        break;
    case Kind::SitePerm: {
        // "<key>\n<0|1|2>" for the page that is shown (never for an address the toolbar names): 0 ask, 1 allow, 2 block;
        // key "*" forgets everything set for this site
        const std::wstring& key = r.text;
        const std::wstring& val = r.text2;
        std::wstring origin = a ? OriginOf(DisplayUrl(a)) : L"";
        if (permissions::ValidOrigin(origin) && origin != L"https://neonnet.ui") {
            if (key == L"*") permissions::Reset(origin);
            else if (permissions::Find(key) && (val == L"0" || val == L"1" || val == L"2")) permissions::Set(origin, key, _wtoi(val.c_str()));
            SendState();
        }
        break;
    }
    case Kind::OpenTab:
        // NeonNet's own pages only (the site panel links to the permission list)
        if (r.text.rfind(UI_HOST, 0) == 0 && r.text.size() < 200) CreateTab(r.text, true);
        break;
    case Kind::Close: CloseTab(r.n[0]); break;
    case Kind::Pin:
        if (Tab* t = FindTab(r.n[0])) SetPinned(t->id(), !t->pinned());
        break;
    case Kind::Move: MoveTab(r.n[0], r.n[1]); break;
    case Kind::TabMenu: ShowTabMenu(r.n[0], r.n[1], r.n[2], r.ratio); break;
    case Kind::BmMenu: ShowBookmarkMenu(r.id64, r.flag, r.text, r.n[0], r.n[1], r.ratio); break;
    case Kind::WsMenu: ShowWsMenu(r.n[0], r.n[1], r.n[2], r.ratio); break;
    case Kind::WsCreate: CreateWorkspace(r.text, r.text2, r.text3); break;
    case Kind::WsUpdate: UpdateWorkspace(r.n[0], r.text, r.text2, r.text3); break;
    case Kind::WsSwitch: SwitchWorkspace(r.n[0]); break;
    case Kind::WsDelete: DeleteWorkspace(r.n[0]); break;
    case Kind::Select: SelectTab(r.n[0], r.flag); break;   // "<id>\nnofocus": a press that may become a drag
    case Kind::Scan: ExecCmd(Cmd::Scanlines); break;
    case Kind::Bookmark: ExecCmd(Cmd::Bookmark); break;
    case Kind::TabLayout:
        // "top" | "side": the tab strip across the chrome row, or down the left edge below it
        settings::Set(Setting::TabLayout, r.text);
        break;
    case Kind::SideCollapse:
        settings::Set(Setting::SideTabsCollapsed, On(Setting::SideTabsCollapsed) ? L"0" : L"1");
        break;
    case Kind::SideRegion:
        // the strip is opening, closing or being dragged: its current width in CSS px, 0 when it rests
        if (g.chromeOverlay.SetSideReach(r.n[0])) UpdateChromeRegion();
        break;
    case Kind::SideWidth:
        // the strip was dragged: its new full width in DIP, kept between 160 and 400
        settings::SetNumber(Setting::SideTabsWidth, r.n[0]);
        break;
    case Kind::AddrWidth:
        // "full" | "short": the address bar's width in the row beside the window controls
        settings::Set(Setting::AddressBarWidth, r.text);
        break;
    case Kind::Find: g.findText = r.text; DoFind(true); break;
    case Kind::FindNext: DoFind(true); break;
    case Kind::FindPrev: DoFind(false); break;
    case Kind::FindCase: g.findCase = !g.findCase; SendState(); DoFind(true); break;
    case Kind::FindClose: CloseFind(); break;
    case Kind::FocusPage: FocusPage(); break;
    case Kind::Min: ShowWindow(g.hwnd, SW_MINIMIZE); break;
    case Kind::Max: ShowWindow(g.hwnd, IsZoomed(g.hwnd) ? SW_RESTORE : SW_MAXIMIZE); break;
    case Kind::Quit: PostMessageW(g.hwnd, WM_CLOSE, 0, 0); break;
    case Kind::Drag:
        if (GetAsyncKeyState(VK_LBUTTON) < 0 && !g.fullscreen) {
            ReleaseCapture();
            SendMessageW(g.hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        break;
    case Kind::Menu:
        // distance from the button's right edge to the right edge of the UI and the button's bottom
        // (both CSS pixels), and the page's devicePixelRatio (0: use the window's own scale)
        ShowMenu(r.n[0], r.n[1], r.ratio > 0 ? r.ratio : g.dpi / 96.0);
        break;
    }
}

// ---------------------------------------------------------------------------
// Application: browser-process callbacks

static std::wstring NormalizeArgUrl(std::wstring u) {
    // neonnet://settings from the command line: the short form of NeonNet's own pages
    if (_wcsnicmp(u.c_str(), L"neonnet://", 10) == 0) {
        std::wstring name = u.substr(10), tail;
        size_t cut = name.find_first_of(L"/?#");
        if (cut != std::wstring::npos) { tail = name.substr(cut); name.resize(cut); }
        if (!tail.empty() && tail[0] == L'/') tail.erase(0, 1);
        for (auto& c : name) c = towlower(c);
        bool ok = !name.empty();
        for (wchar_t c : name) if (!(iswalnum(c) || c == L'_' || c == L'-')) ok = false;
        return ok ? std::wstring(UI_HOST) + name + L".html" + tail : std::wstring(NEWTAB);
    }
    // a script is no address to open from outside: javascript://x passes for "scheme://" below
    if (requests::IsScriptAddress(u)) return NEWTAB;
    if (u.empty() || u.find(L"://") != std::wstring::npos) return u;
    if (PathFileExistsW(u.c_str())) {
        wchar_t buf[2048]; DWORD n = 2048;
        if (SUCCEEDED(UrlCreateFromPathW(u.c_str(), buf, &n, 0))) return buf;
    }
    return L"https://" + u;
}

// The browser-process half of CefApp. The renderer half (the scripts and their handlers) is in
// renderer.cpp, which never sees this class or `g`, so a renderer process cannot read them by accident.
class NeonApp : public CefApp, public CefBrowserProcessHandler {
public:
    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return renderer::Handler(); }

    void OnBeforeCommandLineProcessing(const CefString& process_type, CefRefPtr<CefCommandLine> cl) override {
        if (!process_type.empty()) return;
        cl->AppendSwitch("hide-crash-restore-bubble");
        // Extensions are on: the ones the user adds from the Chrome Web Store (see extdl.h) and
        // --load-extension. The ones other software registers system-wide are kept out by the
        // profile (profileprefs.h), and the window Chromium opens after an install is closed (straywin.h).
        // Chromium's own component extensions that run a background page, such as "Gemini in Chrome", are not
        // wanted: Google pages may talk to them. The PDF viewer has no background page and stays.
        cl->AppendSwitch("disable-component-extensions-with-background-pages");
        cl->AppendSwitch("no-default-browser-check");
        cl->AppendSwitch("no-first-run");
        // Trim unused Chromium background services (NeonNet has its own updater and ad blocker).
        cl->AppendSwitch("disable-background-networking");
        cl->AppendSwitch("disable-component-update");
        cl->AppendSwitch("disable-domain-reliability");
        cl->AppendSwitch("disable-sync");
        // CEF asks GetAuthCredentials() for a login only with this; otherwise Chromium's own prompt,
        // which NeonNet's browsers do not have, cancels the request.
        cl->AppendSwitch("disable-chrome-login-prompt");
    }

    void OnContextInitialized() override {
        // Never restore the previous session (it would come back as untracked Chrome windows).
        CefRefPtr<CefValue> startup = CefValue::Create();
        startup->SetInt(5);   // SessionStartupPref::kPrefValueNewTab
        CefString err;
        CefRequestContext::GetGlobalContext()->SetPreference("session.restore_on_startup", startup, err);

        // Chromium pops up its own (unthemed) download bubble after every download; the
        // downloads page replaces it. This is the "Don't show when downloads finish" option.
        CefRefPtr<CefValue> noBubble = CefValue::Create();
        noBubble->SetBool(false);
        CefRequestContext::GetGlobalContext()->SetPreference("download_bubble.partial_view_enabled", noBubble, err);

        // Chromium's own password manager and autofill show unthemed bubbles ("Save password?", "Save
        // address?") and would keep a second, unprotected copy of what NeonNet's password manager holds.
        auto noAutofill = [](CefRefPtr<CefRequestContext> ctx) {
            static const char* prefs[] = { "credentials_enable_service", "profile.password_manager_enabled", "credentials_enable_autosignin",
                                           "autofill.credit_card_enabled", "autofill.profile_enabled", "plugins.always_open_pdf_externally" };
            for (const char* p : prefs) {
                CefRefPtr<CefValue> off = CefValue::Create();
                off->SetBool(false);
                CefString e;
                ctx->SetPreference(p, off, e);
            }
        };
        noAutofill(CefRequestContext::GetGlobalContext());
        ApplyDohPrefs();
        ApplyProxyPrefs();
        ApplyCookiePrefs();
        for (const auto& h : sites::Entries(sites::List::ThirdPartyCookies)) ApplyCookie3pException(Utf8(h), true);
        for (const auto& a : permissions::All()) ApplySiteContentSetting(a.origin, a.key, a.value);

        CefRegisterSchemeHandlerFactory("https", "neonnet.ui", new UiSchemeFactory());
        CefRegisterSchemeHandlerFactory("https", "chrome.neonnet.ui", new UiSchemeFactory());
        if (g.incognito) {
            // Empty cache_path: an incognito context. Cookies, cache, local storage and everything
            // else the pages store live in memory and are gone when the window closes. Scheme
            // handlers and preferences are per context, so NeonNet's own pages need them here too.
            CefRequestContextSettings rs;
            g.reqCtx = CefRequestContext::CreateContext(rs, nullptr);
            g.reqCtx->SetPreference("download_bubble.partial_view_enabled", noBubble, err);
            noAutofill(g.reqCtx);
            ApplyProxyPrefs();
            ApplyCookiePrefs();
            for (const auto& h : sites::Entries(sites::List::ThirdPartyCookies)) ApplyCookie3pException(Utf8(h), true);
            g.reqCtx->RegisterSchemeHandlerFactory("https", "neonnet.ui", new UiSchemeFactory());
            g.reqCtx->RegisterSchemeHandlerFactory("https", "chrome.neonnet.ui", new UiSchemeFactory());
        }
        g_client = new Client();
        g.creatingChrome = true;
        CefBrowserHost::CreateBrowserSync(ChildInfo(ChromeHostRect()), g_client.get(), CHROME_UI, BrowserSettings(), nullptr, nullptr);
        g.creatingChrome = false;
        OpenStartTabs();
        Layout();
        if (g.hwnd) InvalidateRect(g.hwnd, nullptr, FALSE);
        if (!g.incognito) WarnAboutUnreadableFiles();   // everything has been read by now
        if (Proxy().Snapshot().enabled) Proxy().BeginEnable(0);
    }

    bool OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> command_line, const CefString&) override {
        CefCommandLine::ArgumentList args;
        command_line->GetArguments(args);
        auto* url = new std::wstring(args.empty() ? std::wstring(NEWTAB) : NormalizeArgUrl(args.front().ToWString()));
        if (!PostMessageW(g.hwnd, WM_APP_OPEN, 0, (LPARAM)url)) delete url;
        return true;
    }

    IMPLEMENT_REFCOUNTING(NeonApp);
};

// ---------------------------------------------------------------------------
// Painting

// ---------------------------------------------------------------------------
// Network speed in the status bar: what all network adapters (Ethernet, Wi-Fi, mobile data) together
// receive and send, measured once a second from the adapters' byte counters. Adapters that are
// virtual (Hyper-V, VMware, VPN tunnels ...) are left out, so traffic is not counted twice. This is the
// speed of the whole computer, not of NeonNet alone.

static void NetSample() {
    static std::vector<BYTE> buf;
    ULONG size = (ULONG)buf.size();
    DWORD err = size ? GetIfTable((MIB_IFTABLE*)buf.data(), &size, FALSE) : ERROR_INSUFFICIENT_BUFFER;
    if (err == ERROR_INSUFFICIENT_BUFFER) {
        if (!size && GetIfTable(nullptr, &size, FALSE) != ERROR_INSUFFICIENT_BUFFER) return;
        if (!size) return;
        buf.resize(size);
        err = GetIfTable((MIB_IFTABLE*)buf.data(), &size, FALSE);
    }
    if (err != NO_ERROR) return;
    auto* t = (MIB_IFTABLE*)buf.data();
    ULONGLONG now = GetTickCount64();
    double dIn = 0, dOut = 0;
    std::map<DWORD, std::pair<DWORD, DWORD>> cur;
    for (DWORD i = 0; i < t->dwNumEntries; i++) {
        const MIB_IFROW& r = t->table[i];
        if (r.dwOperStatus != IF_OPER_STATUS_OPERATIONAL && r.dwOperStatus != IF_OPER_STATUS_CONNECTED) continue;
        if (r.dwType != IF_TYPE_ETHERNET_CSMACD && r.dwType != IF_TYPE_IEEE80211 && r.dwType != IF_TYPE_WWANPP && r.dwType != IF_TYPE_WWANPP2) continue;
        std::string d((const char*)r.bDescr, r.dwDescrLen > 0 && r.dwDescrLen <= MAXLEN_IFDESCR ? r.dwDescrLen : 0);
        for (auto& c : d) c = (char)tolower((unsigned char)c);
        if (d.find("virtual") != std::string::npos || d.find("vmware") != std::string::npos || d.find("hyper-v") != std::string::npos ||
            d.find("loopback") != std::string::npos || d.find("tap-") != std::string::npos || d.find("vpn") != std::string::npos ||
            d.find("bluetooth") != std::string::npos || d.find("wan miniport") != std::string::npos) continue;
        cur[r.dwIndex] = { r.dwInOctets, r.dwOutOctets };
        auto it = g.netPrev.find(r.dwIndex);
        if (it != g.netPrev.end()) {   // 32-bit counters: the difference is right even after a wrap
            dIn += (double)(DWORD)(r.dwInOctets - it->second.first);
            dOut += (double)(DWORD)(r.dwOutOctets - it->second.second);
        }
    }
    double secs = g.netTick ? (now - g.netTick) / 1000.0 : 0;
    g.netPrev = std::move(cur);
    g.netTick = now;
    if (secs > 0.2) { g.netDown = dIn / secs; g.netUp = dOut / secs; }
}

static void OnNetTimer() {
    if (!On(Setting::NetSpeed) || IsIconic(g.hwnd) || g.fullscreen) return;
    NetSample();
    InvalidateStatus();
}

static void SetNetSpeed(bool on) {
    if (!g.hwnd) return;
    g.netPrev.clear(); g.netTick = 0; g.netDown = g.netUp = 0;
    if (on) { NetSample(); SetTimer(g.hwnd, TIMER_NET, 1000, nullptr); }
    else KillTimer(g.hwnd, TIMER_NET);
    InvalidateStatus();
}

static std::wstring Rate(double bps) {
    wchar_t b[32];
    if (bps < 1000) swprintf_s(b, L"%d B/s", (int)bps);
    else if (bps < 1000 * 1000) swprintf_s(b, L"%.1f KB/s", bps / 1000);
    else if (bps < 1000.0 * 1000 * 1000) swprintf_s(b, L"%.2f MB/s", bps / 1e6);
    else swprintf_s(b, L"%.2f GB/s", bps / 1e9);
    return b;
}

static void WaAppBtnRectsLocal(const RECT& h, RECT out[3]) {
    int top = h.top + S(4), btm = h.bottom - S(4), x = h.left + S(6);
    for (int i = 0; i < 3; i++) {
        out[i] = { x, top, x + S(28), btm };
        x += S(32);
    }
}

static void WaBtnRectsLocal(const RECT& h, RECT out[2]) {
    int top = h.top + S(4), btm = h.bottom - S(4), r = h.right - S(6);
    out[1] = { r - S(48), top, r, btm }; r -= S(52);           // MUTE
    out[0] = { r - S(38), top, r, btm };                       // RLD
}

// `a` mixed with `b`: t = 0 is all `a`, t = 100 all `b`.
static COLORREF MixCol(COLORREF a, COLORREF b, int t) {
    auto ch = [&](int x, int y) { return (x * (100 - t) + y * t) / 100; };
    return RGB(ch(GetRValue(a), GetRValue(b)), ch(GetGValue(a), GetGValue(b)), ch(GetBValue(a), GetBValue(b)));
}

static LRESULT CALLBACK WaHeaderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT h; GetClientRect(hwnd, &h);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, std::max(1L, h.right), std::max(1L, h.bottom));
        HGDIOBJ ob = SelectObject(mem, bmp);
        HBRUSH hb = CreateSolidBrush(BgCol());
        FillRect(mem, &h, hb);
        DeleteObject(hb);
        HPEN wpPen = CreatePen(PS_SOLID, 1, Accent());
        HGDIOBJ op = SelectObject(mem, wpPen);
        MoveToEx(mem, 0, h.bottom - 1, nullptr); LineTo(mem, h.right, h.bottom - 1);
        MoveToEx(mem, h.right - 1, 0, nullptr); LineTo(mem, h.right - 1, h.bottom);
        SelectObject(mem, op);
        DeleteObject(wpPen);
        SelectObject(mem, g.font);
        SetBkMode(mem, TRANSPARENT);
        RECT appR[3]; WaAppBtnRectsLocal(h, appR);
        for (int i = 0; i < 3; i++) {
            bool on = (i == g.dockState.active);
            if (on) {
                HBRUSH ab = CreateSolidBrush(MixCol(BgCol(), SecondaryAccent(), 18));
                FillRect(mem, &appR[i], ab);
                DeleteObject(ab);
            }
            COLORREF col = on ? SecondaryAccent() : MutedCol();
            HPEN bp = CreatePen(PS_SOLID, 1, col);
            HGDIOBJ obp = SelectObject(mem, bp);
            HGDIOBJ obr = SelectObject(mem, GetStockObject(NULL_BRUSH));
            Rectangle(mem, appR[i].left, appR[i].top, appR[i].right, appR[i].bottom);
            SelectObject(mem, obr);
            SelectObject(mem, obp);
            DeleteObject(bp);
            dockicons::Draw(mem, i, appR[i], S(5));
            if (g.dockState.unread[i] > 0) {
                RECT dot{ appR[i].right - S(5), appR[i].top + S(2), appR[i].right - S(2), appR[i].top + S(5) };
                HBRUSH db = CreateSolidBrush(Accent());
                FillRect(mem, &dot, db);
                DeleteObject(db);
            }
        }
        RECT br[2]; WaBtnRectsLocal(h, br);
        bool curMuted = g.dockState.muted[g.dockState.active];
        const wchar_t* txt[2] = { L"RLD", curMuted ? L"MUTED" : L"MUTE" };
        bool act[2] = { false, curMuted };
        for (int i = 0; i < 2; i++) {
            HPEN bp = CreatePen(PS_SOLID, 1, act[i] ? Accent() : MutedCol());
            HGDIOBJ obp = SelectObject(mem, bp);
            HGDIOBJ obr = SelectObject(mem, GetStockObject(NULL_BRUSH));
            Rectangle(mem, br[i].left, br[i].top, br[i].right, br[i].bottom);
            SelectObject(mem, obr);
            SelectObject(mem, obp);
            DeleteObject(bp);
            SetTextColor(mem, act[i] ? Accent() : MutedCol());
            DrawTextW(mem, txt[i], -1, &br[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        BitBlt(hdc, 0, 0, h.right, h.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        RECT h; GetClientRect(hwnd, &h);
        RECT appR[3]; WaAppBtnRectsLocal(h, appR);
        for (int i = 0; i < 3; i++) {
            if (PtInRect(&appR[i], pt)) { SelectDockApp(i); return 0; }
        }
        RECT br[2]; WaBtnRectsLocal(h, br);
        if (PtInRect(&br[0], pt)) { if (g.dockBrowsers[g.dockState.active]) g.dockBrowsers[g.dockState.active]->Reload(); }
        else if (PtInRect(&br[1], pt)) {
            int i = g.dockState.active;
            const bool muted = dock::ToggleMuteActive(g.dockState);
            if (g.dockBrowsers[i]) g.dockBrowsers[i]->GetHost()->SetAudioMuted(muted);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK WaGripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT r; GetClientRect(hwnd, &r);
        HBRUSH bg = CreateSolidBrush(BgCol());
        FillRect(hdc, &r, bg);
        DeleteObject(bg);
        HPEN p = CreatePen(PS_SOLID, 1, Accent());
        HGDIOBJ op = SelectObject(hdc, p);
        MoveToEx(hdc, r.right - 1, 0, nullptr); LineTo(hdc, r.right - 1, r.bottom);
        SelectObject(hdc, op);
        DeleteObject(p);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        g.dockState.dragging = true;
        SetCapture(hwnd);
        return 0;
    }
    if (msg == WM_MOUSEMOVE && g.dockState.dragging) {
        POINT pt; GetCursorPos(&pt); ScreenToClient(g.hwnd, &pt);
        RECT c = WaRect();   // the dock's left edge: after the side tab strip, when it stands there
        int rowW = ChromeRect().right - c.left;
        int maxW = std::max(300, (int)std::lround((rowW - S(120)) * 96.0 / std::max(96U, g.dpi)));
        int newDip = (int)std::lround((pt.x - c.left) * 96.0 / std::max(96U, g.dpi));
        newDip = std::max(300, std::min(std::min(900, maxW), newDip));
        if (dock::DragTo(g.dockState, newDip)) Layout();
        return 0;
    }
    if (msg == WM_LBUTTONUP && g.dockState.dragging) {
        g.dockState.dragging = false;
        ReleaseCapture();
        settings::SetNumber(Setting::DockWidth, g.dockState.widthDip);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void EnsureWaHeader() {
    if (!g.hwnd) return;
    if (!g.waHeader) {
        static bool regH = false;
        if (!regH) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = WaHeaderProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = L"NeonNetWaHeader";
            RegisterClassW(&wc);
            regH = true;
        }
        RECT wh = WaHeaderRect();
        g.waHeader = CreateWindowExW(0, L"NeonNetWaHeader", L"", WS_CHILD,
            wh.left, wh.top, wh.right - wh.left, wh.bottom - wh.top, g.hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    }
    if (!g.waGrip) {
        static bool regG = false;
        if (!regG) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = WaGripProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEWE);
            wc.lpszClassName = L"NeonNetWaGrip";
            RegisterClassW(&wc);
            regG = true;
        }
        RECT wg = WaGripRect();
        g.waGrip = CreateWindowExW(0, L"NeonNetWaGrip", L"", WS_CHILD,
            wg.left, wg.top, wg.right - wg.left, wg.bottom - wg.top, g.hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    }
}

static void Paint(HDC hdc) {
    RECT rc; GetClientRect(g.hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    HBRUSH bg = CreateSolidBrush(BgCol()); FillRect(mem, &rc, bg); DeleteObject(bg);

    if (!g.fullscreen) {
        if (const tabs::Panes split = g.strip.SplitView()) {
            RECT leftR{}, rightR{}, divR{};
            SplitRects(ContentRect(), leftR, rightR, divR);
            HPEN dp = CreatePen(PS_SOLID, std::max(1, S(1)), SecondaryAccent());
            HGDIOBJ op = SelectObject(mem, dp);
            if (g.splitStacked) {
                int mid = (divR.top + divR.bottom) / 2;
                MoveToEx(mem, divR.left, mid, nullptr);
                LineTo(mem, divR.right, mid);
            } else {
                int mid = (divR.left + divR.right) / 2;
                MoveToEx(mem, mid, divR.top, nullptr);
                LineTo(mem, mid, divR.bottom);
            }
            SelectObject(mem, op);
            DeleteObject(dp);
            RECT actR = (g.strip.Active() == split.right) ? rightR : leftR;
            RECT barR = { actR.left, actR.top, actR.right, actR.top + std::max(2, S(2)) };
            HBRUSH ab = CreateSolidBrush(Accent());
            FillRect(mem, &barR, ab);
            DeleteObject(ab);
        }
        RECT st = StatusRect();
        HPEN pink = CreatePen(PS_SOLID, 1, Accent());
        HGDIOBJ oldPen = SelectObject(mem, pink);
        MoveToEx(mem, st.left, st.top, nullptr); LineTo(mem, st.right, st.top);
        if (!IsZoomed(g.hwnd)) {
            int c = S(CUT_DIP);
            POINT pts[7] = { {0, 0}, {w - c - 1, 0}, {w - 1, c}, {w - 1, h - 1}, {c, h - 1}, {0, h - c - 1}, {0, 0} };
            Polyline(mem, pts, 7);
        }
        SelectObject(mem, oldPen); DeleteObject(pink);

        SelectObject(mem, g.font);
        SetBkMode(mem, TRANSPARENT);
        RECT tr = st; tr.left += S(12) + (IsZoomed(g.hwnd) ? 0 : S(CUT_DIP) / 2); tr.right -= S(12); tr.top += 1;
        Tab* a = Active();
        std::wstring left; COLORREF lc = MutedCol();
        if (!g.alert.empty()) { left = g.alert; lc = Accent(); }
        else if (!g.hoverText.empty()) { left = g.hoverText; lc = SecondaryAccent(); }
        else if (a && a->loading) { left = L"LOADING..."; lc = YellowCol(); }
        else if (const std::wstring dlText = DlJobs().CurrentStatus().text; !dlText.empty()) { left = dlText; lc = YellowCol(); }
        else if (!g.notice.empty()) { left = g.notice; lc = SecondaryAccent(); }
        else if (const std::wstring updText = g.upd.StatusText(); !updText.empty()) { left = updText; lc = YellowCol(); }
        else if (a && !a->errorUrl.empty()) { left = L"SIGNAL LOST"; lc = Accent(); }
        else if (!g.chrome) { left = L"INITIALIZING..."; lc = YellowCol(); }
        else if (g.incognito) { left = L"INCOGNITO - HISTORY AND COOKIES ARE NOT SAVED"; lc = GreenCol(); }
        else left = L"LINK STABLE";

        SYSTEMTIME t; GetLocalTime(&t);
        int zp = 100;
        if (a && a->browser) zp = (int)std::lround(std::pow(1.2, a->browser->GetHost()->GetZoomLevel()) * 100.0);
        wchar_t right[96];
        swprintf_s(right, L"%s%s%02d:%02d",
                   zp != 100 ? (L"ZOOM " + std::to_wstring(zp) + L"%   ").c_str() : L"",
                   On(Setting::Scanlines) ? L"SCAN ON   " : L"", t.wHour, t.wMinute);
        SIZE rs; GetTextExtentPoint32W(mem, right, (int)wcslen(right), &rs);
        SetTextColor(mem, SecondaryAccent());
        DrawTextW(mem, right, -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT lr = tr; lr.right -= rs.cx + S(16);
        if (On(Setting::NetSpeed)) {
            // download and upload speed, at the far left; a fixed width keeps the status text from jumping
            std::wstring dn = L"\x25BC " + Rate(g.netDown), up = L"\x25B2 " + Rate(g.netUp);
            SIZE col; GetTextExtentPoint32W(mem, L"\x25BC 999.99 MB/s", 16, &col);
            RECT dr = tr; dr.right = dr.left + col.cx;
            SetTextColor(mem, SecondaryAccent());
            DrawTextW(mem, dn.c_str(), -1, &dr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            RECT ur = tr; ur.left += col.cx + S(14); ur.right = ur.left + col.cx;
            SetTextColor(mem, Accent());
            DrawTextW(mem, up.c_str(), -1, &ur, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            lr.left = ur.right + S(22);
        }
        SetTextColor(mem, lc);
        DrawTextW(mem, left.c_str(), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
}

static void MakeFont() {
    if (g.font) DeleteObject(g.font);
    g.font = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
}

// ---------------------------------------------------------------------------
// Window procedure

static void BroadcastThemeAccent() {
    if (g.hwnd) {
        DarkenBrowserWindow(g.hwnd);
        InvalidateRect(g.hwnd, nullptr, TRUE);
    }
    if (g.waHeader) InvalidateRect(g.waHeader, nullptr, FALSE);   // the dock's header and grip paint themselves
    if (g.waGrip) InvalidateRect(g.waGrip, nullptr, FALSE);
    winui::RepaintToast();
    SendState();
    std::wstring js = L"(()=>{document.documentElement.classList.toggle('light'," +
                      std::wstring(On(Setting::LightMode) ? L"true" : L"false") +
                      L");document.documentElement.classList.toggle('hc'," +
                      std::wstring(On(Setting::HighContrast) ? L"true" : L"false") +
                      L");let s=document.getElementById('nn-accent');if(!s){s=document.createElement('style');s.id='nn-accent';document.head.appendChild(s);}s.textContent=" +
                      JsonStr(Wide(ThemeRuleCss())) +
                      L";window.__nnLang=" + JsonStr(Indonesian() ? L"id" : L"en") +
                      L";window.__nnSetLang&&window.__nnSetLang(window.__nnLang);})();";
    auto push = [&](CefRefPtr<CefBrowser> b) {
        if (b && b->GetMainFrame()) b->GetMainFrame()->ExecuteJavaScript(js, "", 0);
    };
    push(g.chrome);
    push(g.panel);
    for (Tab* t : AllTabs()) {
        if (t->browser && !t->discarded && t->url.rfind(UI_HOST, 0) == 0) push(t->browser);
    }
}

// A changed setting, on the tabs and dock apps it reaches (see pageeffects::OnSettingChanged).
static void ApplySettingToTabs(Setting id) {
    const pageeffects::Snapshot now = PageEffectsNow();
    for (Tab* t : AllTabs()) ApplyEffects(t->browser, pageeffects::OnSettingChanged(id, PageOf(t, MainUrl(t->browser)), now));
    for (int i = 0; i < 3; i++) {
        if (!g.dockBrowsers[i]) continue;
        pageeffects::Page dock;
        dock.dock = true;
        dock.hasBrowser = true;
        dock.url = MainUrl(g.dockBrowsers[i]);
        ApplyEffects(g.dockBrowsers[i], pageeffects::OnSettingChanged(id, dock, now));
    }
}

// A changed list of site exceptions, on the tabs it reaches (see pageeffects::OnExceptionsChanged).
static void ApplyExceptionsToTabs(sites::List list) {
    const pageeffects::Snapshot now = PageEffectsNow();
    for (Tab* t : AllTabs()) ApplyEffects(t->browser, pageeffects::OnExceptionsChanged(list, PageOf(t, MainUrl(t->browser)), now));
}

// The accessibility state reaches every browser NeonNet owns: the tabs, the toolbar, the performance panel and the dock apps.
static void ApplyAccessibilityToBrowsers() {
    const pageeffects::Snapshot now = PageEffectsNow();
    pageeffects::Page open;
    open.hasBrowser = true;
    for (auto& b : g_all) ApplyEffects(b, pageeffects::OnSettingChanged(Setting::A11yTree, open, now));
}

// Carries out a plan from reactions::For in the one order every changed setting uses. `id` is the
// setting that changed, which the tab pass needs.
static void RunReactions(const reactions::Plan& plan, Setting id) {
    if (plan.createDownloadDir) DownloadBaseDir(true);
    if (plan.loadBlocklist) LoadBlocklistAsync();   // about 82 000 names: parse on a background thread without stalling UI
    if (plan.themeRefresh) ThemeRefresh();
    if (plan.themeBroadcast) BroadcastThemeAccent();
    if (plan.cookiePrefs) ApplyCookiePrefs();
    if (plan.dohPrefs) ApplyDohPrefs();
    if (plan.a11yBrowsers) ApplyAccessibilityToBrowsers();
    if (plan.backgroundLimit) ApplyBackgroundLimit();
    if (plan.tabs) ApplySettingToTabs(id);
    if (plan.networkLimit) ApplyNetworkLimit();
    if (plan.netSpeed >= 0) SetNetSpeed(plan.netSpeed != 0);
    if (plan.selectDock >= 0) SelectDockApp(plan.selectDock);
    if (plan.dockWidth >= 0) {
        g.dockState.widthDip = plan.dockWidth;
        Layout();
    }
    if (plan.bookmarksBarDirty) g.bmBarDirty = true;
    if (plan.resetSideRegion) g.chromeOverlay.ClearSideReach();
    if (plan.layout) Layout();
    if (plan.state) SendState();
    if (plan.repaintStatus) {
        InvalidateStatus();
        winui::RepaintToast();
    }
    if (plan.perfTimer) UpdatePerfTimer();
    if (!plan.notice.empty()) ShowNotice(plan.notice);
    if (!plan.alert.empty()) ShowAlert(plan.alert);
    if (plan.perfPanel) PushPerf();
}

// What follows from a changed setting, whoever changed it (settings page, menu, shortcut,
// toolbar, performance panel or developer tools). Called by the settings module on the UI thread.
static void OnSettingChanged(Setting id) {
    reactions::Change change;
    change.id = id;
    change.on = settings::Flag(id);
    change.number = settings::Number(id);
    change.text = settings::Text(id);
    change.batterySaverActive = IsBatterySaverActive();
    change.chromeUp = g.chrome != nullptr;
    RunReactions(reactions::For(change), id);
}

static bool SystemHighContrast() {
    HIGHCONTRASTW hc{ sizeof(hc) };
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
}

// What follows from a changed list of site exceptions, whoever changed it.
static void OnSitesChanged(sites::List list, const std::vector<std::string>& entries, bool added) {
    if (list == sites::List::ThirdPartyCookies) for (const auto& e : entries) ApplyCookie3pException(e, added);
    ApplyExceptionsToTabs(list);
    g.lastStateJson.clear();
    SendState();
}

// An entry the settings page removes, or "*" for the whole list.
static void RemoveException(sites::List list, const std::wstring& entry) {
    if (entry == L"*") sites::Clear(list);
    else sites::Remove(list, entry);
}

// Where the settings and the other single choices are kept.
static settings::RegistryStorage& Registry() { static settings::RegistryStorage storage(REG_KEY); return storage; }

static void LoadSettings() {
    settings::RegistryStorage& storage = Registry();
    settings::Setup setup;
    setup.incognito = g.incognito;
    setup.systemReducedMotion = SystemReducedMotion();
    setup.systemHighContrast = SystemHighContrast();
    setup.onChange = OnSettingChanged;
    settings::Load(storage, setup);
    sites::Load(storage, g.incognito, OnSitesChanged);
    ThemeRefresh();
    g.dockState.widthDip = settings::Number(Setting::DockWidth);   // dragging changes it before it is saved
    g.dockState.active = settings::Number(Setting::DockDefault);   // which dock app is shown can change afterwards
}

// A change made on the settings page, already checked by actions::ValidRequest() (see api::Run). Runs on the window thread.
static void ApplySetting(const std::wstring& key, const std::wstring& val) {
    Setting id;
    actions::Kind kind;
    if (settings::Find(key, id)) {
        settings::Set(id, val);
        return;
    }
    if (!actions::Find(key, kind)) return;
    switch (kind) {
    case actions::Kind::Search:
        if (engines::Select(val)) SendState();
        break;
    case actions::Kind::CheckUpdate:
        if (val == L"restart") ExecCmd(Cmd::UpdateRestart);
        else if (val == L"download") ExecCmd(Cmd::UpdatePage);
        else ExecCmd(Cmd::UpdateCheck);
        break;
    case actions::Kind::DefaultBrowser: {
        // Windows does not let a program make itself the default browser: make sure NeonNet is in the list
        // (the installer does this too, this also covers a copy that was not installed) and open the page
        // where the user chooses it.
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (!g.incognito) browserreg::Register(HKEY_CURRENT_USER, exe);
        browserreg::OpenDefaultAppsSettings();
        break;
    }
    case actions::Kind::CookieExemptAdd: sites::Add(sites::List::ThirdPartyCookies, val); break;
    case actions::Kind::CookieExemptDel: RemoveException(sites::List::ThirdPartyCookies, val); break;
    case actions::Kind::AdsExemptDel: RemoveException(sites::List::Ads, val); break;
    case actions::Kind::TrackersExemptDel: RemoveException(sites::List::Trackers, val); break;
    case actions::Kind::DarkExemptDel: RemoveException(sites::List::ForceDark, val); break;
    case actions::Kind::Proceed: {
        // "cert|<url>" or "http|<url>" from the warning page. Only what NeonNet itself warned about
        // counts, so a web page that links to the warning page cannot open an exception.
        bool cert = val.rfind(L"cert|", 0) == 0;
        std::wstring url = val.substr(val.find(L'|') + 1);
        std::wstring key2 = cert ? HostPortKey(url) : sites::HostOf(url);
        if (g.warned.count((cert ? L"cert|" : L"http|") + key2)) {
            if (cert) g.certAllow.insert(key2); else g.httpAllow.insert(key2);
            // the page that sent this stays on screen until it navigates itself
        }
        break;
    }
    case actions::Kind::Count: break;
    }
}

// ---------------------------------------------------------------------------
// Downloads: IDM-style categorized folders ("NeonNet Download\<Category>") and
// multi-connection segmented fast downloads.

static std::wstring DownloadBaseDir(bool create) {
    std::wstring dir = KnownFolder(FOLDERID_Downloads);
    if (dir.empty()) return {};
    if (On(Setting::DlSubfolder)) {
        dir += L"\\NeonNet Download";
        if (create) {
            CreateDirectoryW(dir.c_str(), nullptr);
            if (On(Setting::DlCategories)) {
                static const wchar_t* cats[] = {
                    L"Compressed", L"Documents", L"General", L"Images", L"Music", L"Programs", L"Video"
                };
                for (auto* c : cats) CreateDirectoryW((dir + L"\\" + c).c_str(), nullptr);
            }
        }
    }
    return dir;
}

static std::wstring DownloadCategoryDir(const std::wstring& name, const std::wstring& mime, bool create) {
    std::wstring base = DownloadBaseDir(create);
    if (base.empty()) return {};
    if (On(Setting::DlCategories)) {
        std::wstring cat = downloads::Category(name, mime);
        std::wstring dir = base + L"\\" + cat;
        if (create) CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return base;
}

// Where a download goes: the categorized NeonNet Download subfolder (or Downloads folder),
// with " (1)", " (2)" ... added to the name when a file of that name exists, or a download that
// is still running is going to write it (its file may not be there yet).
static std::wstring DownloadTarget(std::wstring name, const std::wstring& mime) {
    name = downloads::CleanName(std::move(name));
    const std::wstring dir = DownloadCategoryDir(name, mime, true);
    if (dir.empty()) return {};
    return downloads::FreePath(dir, name, [](const std::wstring& path) {
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ||
               GetFileAttributesW((path + L".nnpart").c_str()) != INVALID_FILE_ATTRIBUTES || store::DownloadPathActive(path);
    });
}

static std::wstring PromptSaveDownload(HWND hwnd, const std::wstring& initialDir, const std::wstring& initialName) {
    std::wstring result;
    IFileSaveDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd))) && pfd) {
        DWORD opts = 0;
        if (SUCCEEDED(pfd->GetOptions(&opts)))
            pfd->SetOptions(opts | FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        if (!initialDir.empty()) {
            IShellItem* psiDir = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, IID_PPV_ARGS(&psiDir))) && psiDir) {
                pfd->SetFolder(psiDir);
                psiDir->Release();
            }
        }
        if (!initialName.empty()) pfd->SetFileName(initialName.c_str());
        if (SUCCEEDED(pfd->Show(hwnd))) {
            IShellItem* psiRes = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psiRes)) && psiRes) {
                PWSTR pszPath = nullptr;
                if (SUCCEEDED(psiRes->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                    result = pszPath;
                    CoTaskMemFree(pszPath);
                }
                psiRes->Release();
            }
        }
        pfd->Release();
    }
    return result;
}

// Adapters connecting dljobs::Jobs to CEF, PartFile and the main window live in fastdl.cpp.
// This is what the fast transfer reports back to the running downloads.

class FastDlReporter : public fastdl::Reporter {
public:
    void OnProbeResponse(unsigned cefId, int status, const std::wstring& contentRange,
                         const std::wstring& finalUrl, bool fromComplete) override {
        DlJobs().OnProbeResponse(cefId, status, contentRange, finalUrl, fromComplete);
    }
    void OnPartData(unsigned cefId, int request, int status, const std::wstring& contentRange,
                    const char* data, size_t length) override {
        DlJobs().OnPartData(cefId, request, status, contentRange, data, length);
    }
    void OnPartDone(unsigned cefId, int request) override { DlJobs().OnPartDone(cefId, request); }
};

static FastDlReporter g_dlReporter;

struct SavePromptReq {
    unsigned cefId = 0;
    std::wstring name, mime;
};

static std::wstring MediaDir(bool create);
static std::wstring TempMediaPath(const std::wstring& name, const std::wstring& mime);
static std::wstring ExtTempDir(bool create);
static std::wstring TempExtPath(const std::wstring& name);
static bool OpenTempMedia(const std::wstring& path);

// The app services the host takes (fastdl::Env): the window and settings are read when a
// download runs, never here, so this may run before the window exists.
static fastdl::Env DlEnv() {
    fastdl::Env e;
    e.window = [] { return g.hwnd; };
    e.msgFastDl = WM_APP_FASTDL;
    e.msgMedia = WM_APP_MEDIA;
    e.timerTemp = TIMER_TEMP;
    e.requestContext = [] { return g.reqCtx ? g.reqCtx : CefRequestContext::GetGlobalContext(); };
    e.defaultSavePath = [](const std::wstring& name, const std::wstring& mime) { return DownloadTarget(name, mime); };
    e.tempMediaPath = [](const std::wstring& name, const std::wstring& mime) { return TempMediaPath(name, mime); };
    e.mediaDir = [] { return MediaDir(false); };
    e.tempExtPath = [](const std::wstring& name) { return TempExtPath(name); };
    e.extTempDir = [] { return ExtTempDir(false); };
    e.askMedia = [](unsigned cefId, const std::wstring& url, const std::wstring& name,
                    const std::wstring& mime, std::unique_ptr<dljobs::BeforeCallback>& callback) {
        auto* ask = new MediaAsk{ std::move(callback), cefId, url, name, mime };
        if (g.hwnd && PostMessageW(g.hwnd, WM_APP_MEDIA, 0, (LPARAM)ask)) return true;
        callback = std::move(ask->callback);
        delete ask;
        return false;
    };
    e.askSavePath = [](unsigned cefId, const std::wstring& name, const std::wstring& mime) {
        auto* req = new SavePromptReq{ cefId, name, mime };
        if (g.hwnd && PostMessageW(g.hwnd, WM_APP_FASTDL, 2, (LPARAM)req)) return true;
        delete req;
        return false;
    };
    e.scheduleSave = [] { ScheduleSave(); };
    e.notifyUi = [](bool sendState) { if (sendState) SendState(); InvalidateStatus(); };
    e.openMediaFile = [](const std::wstring& path) { return OpenTempMedia(path); };
    return e;
}

static fastdl::Host g_dlHost(DlEnv(), g_dlReporter);
static dljobs::Jobs g_dlJobs(g_dlHost);
static dljobs::Jobs& DlJobs() { return g_dlJobs; }

static void OnFastDlMsg(WPARAM wp, LPARAM lp) {
    if (wp == 3 || wp == 4) {
        g_dlJobs.OnDiskWritten((unsigned)lp, wp == 3);
        return;
    }
    if (wp == 2) {
        std::unique_ptr<SavePromptReq> req((SavePromptReq*)lp);
        if (!req || g.closing) return;
        std::wstring catDir = DownloadCategoryDir(req->name, req->mime, true);
        std::wstring chosen = PromptSaveDownload(g.hwnd, catDir, req->name);
        g_dlJobs.SavePathChosen(req->cefId, chosen, g.closing);
    }
}

// ---------------------------------------------------------------------------
// Videos NeonNet cannot play: a temporary copy is handed to the system's media player.
//
// The copies live in %LOCALAPPDATA%\NeonNet\Temp\media. Nothing can tell when a player is done
// with a file (many reuse a running instance, so the process we start exits at once), so the
// folder is swept instead: every 20 s while it holds files, at start-up and at exit. A file is
// deleted once it is unlocked, and not before two minutes after it was opened. A player that is
// still showing the video keeps the file open, so Windows refuses the delete until it is closed.

static std::wstring MediaDir(bool create) {
    std::wstring base = KnownFolder(FOLDERID_LocalAppData);
    if (base.empty()) return {};
    base += std::wstring(L"\\") + APP_DIR_NAME + L"\\Temp";
    // an incognito window has its own folder: the normal window's sweep must not delete its copies
    std::wstring dir = base + (g.incognito ? L"\\media-incognito" : L"\\media");
    if (create) { CreateDirectoryW(base.c_str(), nullptr); CreateDirectoryW(dir.c_str(), nullptr); }
    return dir;
}

static void ShowAlert(const std::wstring& text) {
    if (!g.hwnd) return;
    g.alert = text;
    SetTimer(g.hwnd, TIMER_ALERT, 12000, nullptr);
    InvalidateStatus();
    ShowToast(text);
}

// Where a copy of `name` goes, or empty when it cannot be given the extension of a media file
// (downloads::PlayerName): a server cannot make "open in the system player" start a program or script.
static std::wstring TempMediaPath(const std::wstring& name, const std::wstring& mime) {
    const std::wstring file = downloads::PlayerName(name, mime);
    const std::wstring dir = file.empty() ? std::wstring() : MediaDir(true);
    if (dir.empty()) return {};
    wchar_t tag[24]; swprintf_s(tag, L"%llx_", GetTickCount64());
    return dir + L"\\" + tag + file;
}

// A Chrome Web Store extension is downloaded to its own folder, away from the user's files, and
// deleted again once Chromium has installed it (dljobs::Jobs::SweepTemp()). The name comes from
// extdl::TempName(), so it is a plain file name; the folder gets an incognito variant like the
// player copies, so a normal window's sweep never touches this one's file.
static std::wstring ExtTempDir(bool create) {
    std::wstring base = KnownFolder(FOLDERID_LocalAppData);
    if (base.empty()) return {};
    base += std::wstring(L"\\") + APP_DIR_NAME + L"\\Temp";
    std::wstring dir = base + (g.incognito ? L"\\crx-incognito" : L"\\crx");
    if (create) { CreateDirectoryW(base.c_str(), nullptr); CreateDirectoryW(dir.c_str(), nullptr); }
    return dir;
}

static std::wstring TempExtPath(const std::wstring& name) {
    const std::wstring dir = ExtTempDir(true);
    if (dir.empty()) return {};
    return downloads::FreePath(dir, name, [](const std::wstring& p) {
        return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
    });
}

static bool OpenTempMedia(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    HINSTANCE r = ShellExecuteW(g.hwnd, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r > 32) return true;
    // No program is registered for this type: keep the file by moving it to Downloads.
    std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    size_t us = name.find(L'_');
    if (us != std::wstring::npos) name = name.substr(us + 1);   // drop the temp-name tag
    std::wstring dest = DownloadTarget(name);
    if (!dest.empty() && MoveFileExW(path.c_str(), dest.c_str(), 0))
        ShowAlert(L"NO MEDIA PLAYER FOUND - SAVED TO YOUR DOWNLOADS FOLDER INSTEAD");
    else
        ShowAlert(L"NO MEDIA PLAYER FOUND FOR THIS FILE");
    return false;
}

// A direct link to a video NeonNet cannot play: open it in the system player, save it, or drop it.
static void AskMedia(std::unique_ptr<MediaAsk> m) {
    if (g.closing) return;
    std::wstring text = L"NeonNet cannot play this file:\n\n" + (m->name.empty() ? std::wstring(L"(no name)") : m->name) +
        (m->from.empty() ? std::wstring() : L"\nFrom another site: " + m->from) +
        L"\n\nThis build of NeonNet does not support its format.\n\n"
        L"Yes: open it in your media player. A temporary copy is made and deleted afterwards.\n"
        L"No: save it to your computer.\nCancel: do nothing.";
    int r = MessageBoxW(g.hwnd, text.c_str(), L"NeonNet - format not supported", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (g.closing) return;
    const asks::MediaReply reply = asks::MediaAnswer(r == IDYES, r == IDNO);   // Cancel: nothing (asks.h)
    if (!m->callback) {
        // the video is shown as a page: start the download now, the answer is remembered by its URL
        if (!m->browser || reply == asks::MediaReply::Nothing) return;
        if (m->forPlayer) {
            if (reply == asks::MediaReply::Open) {
                if (g_dlJobs.RequestPlayerCopy(m->url)) m->browser->GetHost()->StartDownload(m->url);
            } else {
                g_dlJobs.PrepareMediaDoc(m->url, m->name, m->mime, false);
                m->browser->GetHost()->StartDownload(m->url);
            }
            return;
        }
        g_dlJobs.PrepareMediaDoc(m->url, m->name, m->mime, reply == asks::MediaReply::Open);
        m->browser->GetHost()->StartDownload(m->url);
        return;
    }
    if (reply == asks::MediaReply::Nothing) return;   // Cancel: releasing the callback cancels the download
    g_dlJobs.MediaChoice(m->id, m->url, m->name, m->mime, reply == asks::MediaReply::Open, std::move(m->callback));
}

// Cancel, open, show, retry or open root folder for the downloads page. Only the id comes from the page;
// the file is looked up in the list, and programs and scripts are never opened.
static void DoDownloadAction(int act, long long id) {
    if (act == DLA_ROOT_FOLDER) {
        std::wstring dir = DownloadBaseDir(true);
        if (!dir.empty()) ShellExecuteW(g.hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    std::wstring path, url; int state = 0; unsigned cefId = 0;
    if (!store::DownloadGet(id, path, state, cefId, &url)) return;
    if (act == DLA_CANCEL) {
        if (state == store::DL_ACTIVE) g_dlJobs.Cancel(cefId);
        return;
    }
    if (act == DLA_RETRY) {
        if (state != store::DL_ACTIVE && !url.empty()) {
            store::DownloadRemove(id);
            Tab* t = Active();
            CefRefPtr<CefBrowser> b = (t && t->browser) ? t->browser : g.chrome;
            if (b) b->GetHost()->StartDownload(url);
            g_dlJobs.BumpSeq();
            ScheduleSave();
            SendState();
        }
        return;
    }
    if (state != store::DL_COMPLETE || path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    if (act == DLA_OPEN) {
        size_t dot = path.rfind(L'.');
        bool isPdf = dot != std::wstring::npos && _wcsicmp(path.c_str() + dot, L".pdf") == 0;
        if (isPdf) CreateTab(NormalizeArgUrl(path), true, -1);
        else if (downloads::Openable(path)) ShellExecuteW(g.hwnd, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (act == DLA_SHOW) {
        std::wstring args = L"/select,\"" + path + L"\"";
        ShellExecuteW(g.hwnd, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

static void SavePlacement() {
    if (g.fullscreen || g.incognito) return;   // an incognito window must not move the normal window
    WINDOWPLACEMENT wp{ sizeof(wp) };
    if (GetWindowPlacement(g.hwnd, &wp)) RegSetBin(L"Placement", REG_BINARY, &wp, sizeof(wp));
}

static void BeginClose() {
    if (g.closing) return;
    SavePlacement();
    ShowWindow(g.hwnd, SW_HIDE);   // at once: waiting for a slow disk below must not leave the window hanging
    g_dlJobs.CloseAll();
    store::SaveIfDirty();
    SaveWorkspaces();
    SaveSession();   // before the browsers start closing and take the tabs with them
    g_dlJobs.SweepTemp();
    g.closing = true;
    // A performance sample and a trim walk the process list on threads of their own. Let them
    // finish before the window goes: they never touch the window itself, but a std::thread must
    // not be left joinable, and a result still in the queue is dropped by its handler once
    // g.closing is set.
    if (s_perfThread.joinable()) s_perfThread.join();
    if (s_trimThread.joinable()) s_trimThread.join();
    for (Tab* t : AllTabs()) if (t->browser) t->browser->GetHost()->CloseDevTools();
    std::vector<CefRefPtr<CefBrowser>> all = g_all;
    for (auto& b : all) b->GetHost()->CloseBrowser(true);
    MaybeFinishClose();
}

static void CheckPendingCrash() {
    if (g.closing || g.incognito) return;
    const std::wstring dir = DataFolder();
    const std::wstring pendingPath = crash::PendingPath(dir);
    HANDLE f = CreateFileW(pendingPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[4096]{};
    DWORD rd = 0;
    ReadFile(f, buf, sizeof(buf) - 1, &rd, nullptr);
    CloseHandle(f);
    DeleteFileW(pendingPath.c_str());

    crashreport::Pending p;
    if (!crashreport::ParsePending(std::string(buf, rd), p)) return;

    DlgState st;
    st.title = L"NEONNET CLOSED UNEXPECTEDLY";
    st.message = L"NeonNet closed unexpectedly last time.\n\n"
                 L"Error code: " + Wide(p.code) + L"\n"
                 L"Location: " + Wide(p.where);
    if (!p.time.empty()) st.message += L"\nTime: " + Wide(p.time);
    st.message += L"\n\nDetails were saved to crash.log. Report problem opens a pre-filled GitHub issue without your crash log, paths or visited addresses - open crash.log if you want to paste an entry yourself.";
    st.buttons = { { L"REPORT PROBLEM", 1 }, { L"OPEN CRASH LOG", 2 }, { L"CLOSE", 0 } };
    st.defId = 1;
    st.cancelId = 0;
    const int res = winui::RunDialog(UiEnv(), st);
    if (g.closing) return;
    if (res == 1) {
        const std::string url = crashreport::IssueUrl(Utf8(UPDATE_REPO), Utf8(APP_VERSION), ChromiumVersionString(), WindowsVersionString(), p);
        CreateTab(Wide(url), true);
    } else if (res == 2) {
        ShellExecuteW(g.hwnd, L"open", crash::LogPath(dir).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCCALCSIZE:
        if (wp) {
            if (IsZoomed(hwnd) && !g.fullscreen) {
                auto* p = (NCCALCSIZE_PARAMS*)lp;
                int f = GetSystemMetricsForDpi(SM_CXFRAME, g.dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, g.dpi);
                p->rgrc[0].left += f; p->rgrc[0].top += f; p->rgrc[0].right -= f; p->rgrc[0].bottom -= f;
            }
            return 0;
        }
        break;
    case WM_NCACTIVATE:
        return DefWindowProcW(hwnd, msg, wp, -1);
    case WM_NCHITTEST: {
        POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(hwnd, &p);
        RECT st = StatusRect();
        if (IsZoomed(hwnd) || g.fullscreen) return (!g.fullscreen && PtInRect(&st, p)) ? HTCAPTION : HTCLIENT;
        RECT rc; GetClientRect(hwnd, &rc);
        int b = S(BORDER_DIP), c = S(CUT_DIP);
        bool l = p.x < b, r = p.x >= rc.right - b, t = p.y < b, btm = p.y >= rc.bottom - b;
        if ((t && p.x >= rc.right - c - b) || (r && p.y < c + b)) return HTTOPRIGHT;
        if ((btm && p.x < c + b) || (l && p.y >= rc.bottom - c - b)) return HTBOTTOMLEFT;
        if (t && l) return HTTOPLEFT;
        if (btm && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (btm) return HTBOTTOM;
        if (l) return HTLEFT;
        if (r) return HTRIGHT;
        if (PtInRect(&st, p)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize = { S(640), S(420) }; return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && g.strip.SplitView() && !g.fullscreen) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
            RECT lR{}, rR{}, dR{}; SplitRects(ContentRect(), lR, rR, dR);
            if (g.splitDragging || PtInRect(&dR, pt)) {
                SetCursor(LoadCursorW(nullptr, g.splitStacked ? IDC_SIZENS : IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN:
        if (g.strip.SplitView() && !g.fullscreen) {
            POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
            RECT lR{}, rR{}, dR{}; SplitRects(ContentRect(), lR, rR, dR);
            if (PtInRect(&dR, pt)) {
                g.splitDragging = true;
                SetCapture(hwnd);
                return 0;
            }
        }
        break;
    case WM_MOUSEMOVE:
        if (g.splitDragging && g.strip.SplitView()) {
            POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
            RECT c = ContentRect();
            if (g.splitStacked) {
                int h = std::max(1, (int)(c.bottom - c.top));
                g.splitRatio = geometry::ClampSplitRatio((double)(pt.y - c.top) / (double)h, h, g.dpi, 160);
            } else {
                int w = std::max(1, (int)(c.right - c.left));
                g.splitRatio = geometry::ClampSplitRatio((double)(pt.x - c.left) / (double)w, w, g.dpi);
            }
            Layout();
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (g.splitDragging) {
            g.splitDragging = false;
            ReleaseCapture();
            return 0;
        }
        break;
    case WM_SIZE: {
        Layout();
        bool z = IsZoomed(hwnd) != FALSE;
        if (z != g.lastZoomed) { g.lastZoomed = z; SendState(); }
        return 0;
    }
    case WM_MOVE: case WM_MOVING:
        if (g.chrome) g.chrome->GetHost()->NotifyMoveOrResizeStarted();
        if (Tab* a = Active()) if (a->browser) a->browser->GetHost()->NotifyMoveOrResizeStarted();
        if (winui::ToastShown()) winui::PositionToast(UiEnv());
        break;
    case WM_DPICHANGED: {
        g.dpi = HIWORD(wp); MakeFont();
        RECT* r = (RECT*)lp;
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps); Paint(hdc); EndPaint(hwnd, &ps); return 0; }
    case WM_TIMER:
        if (wp == TIMER_ZOOM) { KillTimer(hwnd, TIMER_ZOOM); InvalidateStatus(); SendState(); }
        else if (wp == TIMER_NOTICE) { KillTimer(hwnd, TIMER_NOTICE); g.notice.clear(); InvalidateStatus(); }
        else if (wp == TIMER_ALERT) { KillTimer(hwnd, TIMER_ALERT); g.alert.clear(); InvalidateStatus(); }
        else if (wp == TIMER_CLOCK) InvalidateStatus();
        else if (wp == TIMER_TEMP) g_dlJobs.SweepTemp();
        else if (wp == TIMER_PERF) OnPerfTimer();
        else if (wp == TIMER_AUDIO) OnAudioTimer();
        else if (wp == TIMER_TRIM) { KillTimer(hwnd, TIMER_TRIM); RequestTrim(); }
        else if (wp == TIMER_NET) OnNetTimer();
        else if (wp == TIMER_EXTCTL) { KillTimer(hwnd, TIMER_EXTCTL); g.extSwitch.Flush(g_extHost); }
        else if (wp == TIMER_UPDATE) MaybeAutoCheck();
        else if (wp == TIMER_SAVE) {
            // Off the UI thread: with a full history the text and the disk take about 13 ms. A save
            // still running means another try in 2 seconds; once closing, the window waits for it.
            KillTimer(hwnd, TIMER_SAVE);
            if (g.closing) store::SaveIfDirty();
            else if (!store::SaveInBackground()) ScheduleSave();
        }
        else if (wp == TIMER_SESSION) { if (!g.closing) SaveSession(); else KillTimer(hwnd, TIMER_SESSION); }
        return 0;
    case WM_APP_ANIM: if (!g.closing) AnimTick(); return 0;
    case WM_APP_UPDATE: { std::unique_ptr<updwin::Msg> m((updwin::Msg*)lp); if (!g.closing) OnUpdateMsg(*m); return 0; }
    case WM_APP_API: { std::unique_ptr<std::function<void()>> job((std::function<void()>*)lp); (*job)(); return 0; }
    case WM_APP_PERF: { std::unique_ptr<std::function<void()>> job((std::function<void()>*)lp); if (!g.closing) (*job)(); return 0; }
    case WM_APP_DOWNLOAD: DoDownloadAction((int)wp, (long long)lp); return 0;
    case WM_APP_FASTDL: OnFastDlMsg(wp, lp); return 0;
    case WM_APP_CRASHREPORT: CheckPendingCrash(); return 0;
    case WM_APP_MEDIA: AskMedia(std::unique_ptr<MediaAsk>((MediaAsk*)lp)); return 0;
    case WM_APP_DIALOG: OnDialogMsg(std::unique_ptr<DlgReq>((DlgReq*)lp)); return 0;
    case WM_APP_DEVOPEN: if (Tab* t = FindTab((int)wp)) if (!t->dev) OpenDevTools(t, CefPoint()); return 0;
    case WM_APP_CTXMENU: ShowContextMenu(std::unique_ptr<CtxMenu>((CtxMenu*)lp)); return 0;
    case WM_APP_CLEARSITES: {
        std::unique_ptr<CookieVisit> v((CookieVisit*)lp);
        ClearRun().CookiesDone(v->cookies, v->hosts);
        return 0;
    }
    case WM_APP_PROXY:
        ApplyProxyPrefs();
        SendState();
        if (wp == 1) ShowNotice(L"PROXY TUNNEL ON");
        else if (wp == 2) ShowNotice(L"PROXY UNREACHABLE");
        return 0;
    case WM_SETFOCUS: FocusPage(); return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) { HideTabDragGhost(); HideSplitPill(); }   // the drag cannot go on in a window that is not active
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool repeat = (lp & (1 << 30)) != 0;
        if (HandleShortcutKey(ctrl, shift, alt, repeat, (int)wp)) return 0;
        break;
    }
    case WM_APP_CMD: { std::unique_ptr<std::wstring> m((std::wstring*)lp); if (!g.closing) OnChromeCommand(*m); return 0; }
    case WM_APP_OPEN: {
        std::unique_ptr<std::wstring> u((std::wstring*)lp);
        if (!g.closing) {
            CreateTab(*u, true);
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        }
        return 0;
    }
    case WM_CLOSE: BeginClose(); return 0;
    case WM_APP_FINISH: DestroyWindow(hwnd); return 0;
    case WM_DESTROY: CefQuitMessageLoop(); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Uninstall (NeonNet.exe --uninstall)

// The removal itself is in uninstall.cpp; this says where this copy is and where it was installed.
static int Uninstall() {
    uninstall::Env e;
    e.machine = IsMachineInstall();
    e.selfDir = SelfDir();
    e.installDir = RegisteredInstallDir(e.machine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER);
    e.localAppData = KnownFolder(FOLDERID_LocalAppData);
    return uninstall::Run(e);
}

static void EnableDarkMenus() {
    if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        using SetMode = int(WINAPI*)(int);
        using Flush = void(WINAPI*)();
        auto set = (SetMode)GetProcAddress(ux, MAKEINTRESOURCEA(135));
        auto flush = (Flush)GetProcAddress(ux, MAKEINTRESOURCEA(136));
        if (set) set(2);
        if (flush) flush();
    }
}

// ---------------------------------------------------------------------------
// Entry point (browser process and all sub-processes)

static std::wstring IncognitoDir() { return KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME + L"\\Incognito"; }

// CefShutdown() may end the process without returning, so an incognito window cannot clean up
// after it. It starts this helper instead: a copy of NeonNet that waits for the window's process
// to exit, deletes the session folder and quits. (A crash leaves the folder behind; the next
// incognito window deletes it at start-up.)
static void StartIncognitoCleanup() {
    wchar_t exe[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --neonnet-purge-incognito=" + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{ sizeof(si) }; PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
}

static void PrefetchCefRuntime() {
    wchar_t exe[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    std::wstring dir(exe, n);
    size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    dir.resize(slash);
    static const wchar_t* files[] = { L"libcef.dll", L"v8_context_snapshot.bin", L"icudtl.dat" };
    std::vector<char> buf(1024 * 1024);
    for (const wchar_t* f : files) {
        HANDLE h = CreateFileW((dir + L"\\" + f).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        DWORD rd = 0;
        while (ReadFile(h, buf.data(), (DWORD)buf.size(), &rd, nullptr) && rd > 0) {}
        CloseHandle(h);
    }
}

// The engine appends to its log file for ever: past `limit` bytes, the old log becomes `prev` (replacing
// the one before it) and a new one starts.
static void RotateLog(const std::wstring& path, const std::wstring& prev, unsigned long long limit) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info)) return;
    const unsigned long long size = ((unsigned long long)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    if (size > limit) MoveFileExW(path.c_str(), prev.c_str(), MOVEFILE_REPLACE_EXISTING);
}

static int RunMain(HINSTANCE hinst, int nShow, void* sandbox_info) {
    // What NeonNet is asked to do (launchargs.h): a link opened from another program arrives after
    // --single-argument, so nothing in it counts as a switch.
    launchargs::Launch launch;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        std::vector<std::wstring> args;
        for (int i = 0; argv && i < argc; i++) args.emplace_back(argv[i]);
        if (argv) LocalFree(argv);
        launch = launchargs::Parse(args, GetCommandLineW());
    }
    {   // helper mode: wait for an incognito window's process to end, then delete its session folder
        if (launch.purgePid) {
            if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)launch.purgePid)) { WaitForSingleObject(h, 60000); CloseHandle(h); }
            for (int i = 0; i < 10; i++) {   // the engine's own processes may need a moment to let go of files
                uninstall::PurgeDir(IncognitoDir());
                if (GetFileAttributesW(IncognitoDir().c_str()) == INVALID_FILE_ATTRIBUTES) break;
                Sleep(1000);
            }
            return 0;
        }
    }
    CefMainArgs main_args(hinst);
    CefRefPtr<NeonApp> app(new NeonApp());   // sub-processes need it too (renderer hooks)
    int code = CefExecuteProcess(main_args, app.get(), sandbox_info);
    if (code >= 0) return code;   // a sub-process finished

    // ---- browser process from here ----
    // The window must be created per-monitor DPI aware (fixed at creation). The CEF bootstrap
    // and Chromium normally do this already; asking again is harmless and does not depend on them.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&RunMain, &g.hmod);
    if (launch.uninstall) return Uninstall();
    g.incognito = launch.incognito;
    g_sessionFiles = std::make_unique<sessionfiles::Files>(DataFolder(), g.incognito);
    if (!launch.address.empty()) g.startUrl = NormalizeArgUrl(launch.address);

    std::wstring crashDir = KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME;
    std::wstring chromiumVer = std::to_wstring(cef_version_info(4)) + L"." + std::to_wstring(cef_version_info(5)) + L"." +
                               std::to_wstring(cef_version_info(6)) + L"." + std::to_wstring(cef_version_info(7));
    crash::Install(crashDir, APP_VERSION, chromiumVer, g.incognito);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HANDLE instMutex = nullptr; bool firstInstance = true;
    if (!g.incognito) {
        instMutex = CreateMutexW(nullptr, FALSE, L"Local\\NeonNetBrowserSession");
        firstInstance = !instMutex || GetLastError() != ERROR_ALREADY_EXISTS;
    }
    HANDLE incogMutex = nullptr; bool incogOwner = false;
    if (g.incognito) {
        incogMutex = CreateMutexW(nullptr, FALSE, L"Local\\NeonNetIncognitoSession");
        incogOwner = incogMutex && GetLastError() != ERROR_ALREADY_EXISTS;
    }
    // the first process of its kind (normal or incognito) owns the profile; a later one hands its URL over and exits
    const bool ownsProfile = g.incognito ? incogOwner : firstInstance;
    if (ownsProfile) {
        std::thread([] { PrefetchCefRuntime(); }).detach();
    }
    if (ownsProfile && !g.incognito) {
        // An earlier version registered the link command with "%1" in quotes; replace it (browserreg.h).
        wchar_t exe[MAX_PATH]; const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (n && n < MAX_PATH) {
            browserreg::UpgradeOpenCommand(HKEY_CURRENT_USER, exe);
            browserreg::UpgradeOpenCommand(HKEY_LOCAL_MACHINE, exe);
        }
    }
    LoadSettings();
    if (g.incognito) {
        std::wstring dataRoot = KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME;
        store::LoadBookmarksReadOnly(dataRoot);
        userscripts::LoadReadOnly(dataRoot);
        // its own taskbar button, not grouped with the normal window
        SetCurrentProcessExplicitAppUserModelID(L"NeonNet.Incognito");
    } else {
        std::wstring dataRoot = KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME;
        store::Load(dataRoot);
        userscripts::Load(dataRoot);
        DownloadBaseDir(true);
    }
    EnableDarkMenus();
    passwords::Load(DataFolder(), g.incognito);
    static commands::FileStorage shortcuts(KeybindsPath());
    commands::Load(shortcuts, g.incognito);
    newtab::Load(DataFolder(), newtab::Decode, g.incognito);
    engines::Load(DataFolder(), Registry(), g.incognito);
    ProxyLoad();
    permissions::Load(DataFolder(), g.incognito, OnSiteAnswer);
    if (On(Setting::BlockAds) || On(Setting::BlockTrackers)) LoadBlocklistAsync();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g.hmod;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(g.hmod, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = (HICON)LoadImageW(g.hmod, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, 0);
    wc.lpszClassName = L"NeonNetWindow";
    RegisterClassExW(&wc);

    g.dpi = GetDpiForSystem();
    g.hwnd = CreateWindowExW(0, wc.lpszClassName, g.incognito ? L"NeonNet (Incognito)" : L"NeonNet", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, S(1280), S(820), nullptr, nullptr, g.hmod, nullptr);
    if (!g.hwnd) return 1;
    g.dpi = GetDpiForWindow(g.hwnd);
    g_strayHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_NAMECHANGE, nullptr, StrayWindowEvent, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    MakeFont();
    DWORD corner = 1;  // DWMWCP_DONOTROUND
    DwmSetWindowAttribute(g.hwnd, 33, &corner, sizeof(corner));
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g.hwnd, 20, &dark, sizeof(dark));

    // CEF settings
    std::wstring data = KnownFolder(FOLDERID_LocalAppData) + L"\\" + APP_DIR_NAME + L"\\Profile";
    CefSettings settings;
    if (!sandbox_info) settings.no_sandbox = true;
    CefString(&settings.root_cache_path) = data;
    CefString(&settings.cache_path) = data + L"\\Default";
    std::wstring incogDir = IncognitoDir();
    if (g.incognito) {
        // No cache_path: Chromium keeps cookies, cache and storage in memory only. root_cache_path
        // still has to be a folder of its own, so that this process does not share the normal
        // profile (and its single-instance lock) but does share one incognito session: a second
        // incognito window is handed to the running one as a new tab.
        CefString(&settings.root_cache_path) = incogDir;
        CefString(&settings.cache_path) = L"";
        if (incogOwner) uninstall::PurgeDir(incogDir);   // left over from a crash
    }
    // Must stay off: with session cookies persisted CEF switches Chromium to "restore last
    // session" and re-opens old tabs as stray Chrome-style windows on every start.
    settings.persist_session_cookies = false;
    settings.background_color = CefBgCol();
    // The engine's own log (warnings and errors) is off unless asked for: with the "Diagnostic log"
    // setting or --neonnet-log. Never in an incognito window: the log holds addresses.
    settings.log_severity = LOGSEVERITY_DISABLE;
    if (!g.incognito && (launch.log || On(Setting::DiagLog))) {
        const std::wstring logPath = crashDir + L"\\debug.log";
        RotateLog(logPath, crashDir + L"\\debug.prev.log", 1024 * 1024);
        settings.log_severity = LOGSEVERITY_WARNING;
        CefString(&settings.log_file) = logPath;
    }

    auto showMainWindow = [&] {
        WINDOWPLACEMENT wp{ sizeof(wp) };
        DWORD sz = sizeof(wp);
        bool restored = false;
        if (!g.incognito && RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Placement", RRF_RT_REG_BINARY, nullptr, &wp, &sz) == ERROR_SUCCESS &&
            sz == sizeof(wp) && wp.length == sizeof(wp)) {
            if (wp.showCmd != SW_SHOWMAXIMIZED) wp.showCmd = SW_SHOWNORMAL;
            SetWindowPlacement(g.hwnd, &wp);
            restored = true;
        }
        SetWindowPos(g.hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        if (!restored) ShowWindow(g.hwnd, nShow == SW_HIDE ? SW_SHOWNORMAL : nShow);
        UpdateWindow(g.hwnd);
    };
    if (ownsProfile) showMainWindow();

    // Other software registers Chrome extensions system-wide (Internet Download Manager among them).
    // Chromium reads this pref while CefInitialize makes the profile, so it has to be in the file by
    // now; set later, the first start of a fresh profile has installed them already.
    if (ownsProfile && !g.incognito) profileprefs::BlockExternalExtensionsIn(data + L"\\Default");
    if (!CefInitialize(main_args, settings, app.get(), sandbox_info)) {
        // another NeonNet already owns the profile; it got our URL via OnAlreadyRunningAppRelaunch
        DestroyWindow(g.hwnd);
        if (incogMutex) CloseHandle(incogMutex);
        if (instMutex) CloseHandle(instMutex);
        return CefGetExitCode();
    }
    crash::Install(crashDir, APP_VERSION, chromiumVer, g.incognito);   // re-assert after Chromium setup

    if (!IsWindowVisible(g.hwnd)) showMainWindow();
    SetTimer(g.hwnd, TIMER_CLOCK, 15000, nullptr);
    UpdateStartup();
    SetTimer(g.hwnd, TIMER_TEMP, 500, nullptr);   // sweep leftover temp copies after startup settles
    UpdatePerfTimer();   // the limiters run without the panel
    SetTimer(g.hwnd, TIMER_AUDIO, 1000, nullptr);
    if (On(Setting::NetSpeed)) { NetSample(); SetTimer(g.hwnd, TIMER_NET, 1000, nullptr); }
    if (ownsProfile && !g.incognito) PostMessageW(g.hwnd, WM_APP_CRASHREPORT, 0, 0);

    CefRunMessageLoop();
    // A window torn down without BeginClose (a Windows session ending, say) can still have a sample
    // or a trim in flight: the worker posts to a window that is gone and its PostMessage fails, so
    // joining here is all that is needed.
    if (s_perfThread.joinable()) s_perfThread.join();
    if (s_trimThread.joinable()) s_trimThread.join();
    g_client = nullptr;
    g.reqCtx = nullptr;
    store::SaveIfDirty();
    // Start the installer before CefShutdown(): it waits for this process to exit, and it must
    // not depend on CefShutdown() returning normally.
    UpdateShutdown();
    if (incogOwner) StartIncognitoCleanup();   // the whole incognito session goes with the window
    if (g_strayHook) UnhookWinEvent(g_strayHook);
    CefShutdown();
    if (incogOwner) uninstall::PurgeDir(incogDir);        // normally never reached, see StartIncognitoCleanup()
    if (incogMutex) CloseHandle(incogMutex);
    if (instMutex) CloseHandle(instMutex);
    if (g.font) DeleteObject(g.font);
    ReleaseTabDragGhost();
    CoUninitialize();
    return 0;
}

CEF_BOOTSTRAP_EXPORT int RunWinMain(HINSTANCE hInstance, LPWSTR, int nCmdShow, void* sandbox_info, cef_version_info_t*) {
    return RunMain(hInstance, nCmdShow, sandbox_info);
}
