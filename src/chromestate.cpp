// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The toolbar messages of chromestate.h, moved out of main.cpp. Behaviour is unchanged: the same keys in
// the same order, the same quoting and the same numbers. The small messages used to be JavaScript
// object literals with single quotes; they are JSON now, which the page reads the same way.
#include "chromestate.h"
#include "listtext.h"

#include <cmath>

namespace chromestate {
namespace {

// main.cpp's JsonStr() for the state message. It is not listtext::Json(): that one writes '<' as
// <, which this message never did, and it does not escape U+2028 and U+2029, which this one
// does. tests/chromestate_test.cpp pins both.
std::wstring JsonStr(const std::wstring& s) {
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

std::wstring Bool(bool b) { return b ? L"true" : L"false"; }

}  // namespace

std::string Build(const View& v) {
    std::wstring j = L"{\"type\":\"state\",\"tabs\":[";
    bool firstTab = true;
    for (const Tab& t : v.tabs) {
        if (!firstTab) j += L",";
        firstTab = false;
        j += L"{\"id\":" + std::to_wstring(t.id) + L",\"title\":" + JsonStr(t.title) +
             L",\"url\":" + JsonStr(t.url) +
             L",\"loading\":" + Bool(t.loading) + L",\"discarded\":" + Bool(t.discarded) +
             L",\"audible\":" + Bool(t.audible) + L",\"muted\":" + Bool(t.muted) +
             L",\"pinned\":" + Bool(t.pinned) +
             (v.favicons && !t.icon.empty() ? L",\"icon\":" + JsonStr(t.icon) : L"") + L"}";
    }
    j += L"],\"active\":" + std::to_wstring(v.active);
    j += L",\"activeWs\":" + std::to_wstring(v.activeWorkspace) + L",\"workspaces\":[";
    for (size_t i = 0; i < v.workspaces.size(); i++) {
        const Workspace& w = v.workspaces[i];
        if (i) j += L",";
        j += L"{\"id\":" + std::to_wstring(w.id) + L",\"name\":" + JsonStr(w.name) +
             L",\"icon\":" + JsonStr(w.icon) + L",\"color\":" + JsonStr(w.color) +
             L",\"count\":" + std::to_wstring(w.count) + L"}";
    }
    j += L"]";
    j += L",\"url\":" + JsonStr(v.url);
    j += L",\"canBack\":" + Bool(v.canBack);
    j += L",\"canFwd\":" + Bool(v.canFwd && !v.errorPage);
    j += L",\"loading\":" + Bool(v.loading);
    j += L",\"scan\":" + Bool(v.scanlines);
    j += L",\"favicons\":" + Bool(v.favicons);
    j += L",\"incognito\":" + Bool(v.incognito);
    j += L",\"perf\":" + Bool(v.perfPanel);
    j += L",\"max\":" + Bool(v.maximized);
    j += L",\"tabLayout\":" + JsonStr(v.tabLayout);
    j += L",\"sideCollapsed\":" + Bool(v.sideCollapsed);
    j += L",\"sideHover\":" + Bool(v.sideHover);
    j += L",\"sideWidth\":" + std::to_wstring(v.sideWidth);
    j += L",\"addrWidth\":" + JsonStr(v.addrWidth);
    j += L",\"canStar\":" + Bool(!v.incognito && v.recordable);
    j += L",\"starred\":" + Bool(v.starred);
    j += L",\"bookmarksBar\":" + Bool(v.bookmarksBar);
    j += L",\"bar\":" + (v.bookmarksBar ? v.bookmarksBarJson : L"[]");
    j += L",\"find\":" + Bool(v.findOpen);
    j += L",\"findCase\":" + Bool(v.findCase);
    j += L",\"findText\":" + JsonStr(v.findText);
    j += L",\"search\":" + JsonStr(v.searchUrl);
    j += L",\"searchId\":" + JsonStr(v.searchId);
    j += L",\"searchName\":" + JsonStr(v.searchName);
    j += L",\"engines\":" + v.enginesJson;
    j += L",\"site\":" + v.siteJson;
    j += L",\"splitActive\":" + Bool(v.splitLeft != 0);
    j += L",\"splitLeft\":" + std::to_wstring(v.splitLeft);
    j += L",\"splitRight\":" + std::to_wstring(v.splitRight);
    j += L",\"canReader\":" + Bool(v.canReader);
    j += L",\"readerMode\":" + Bool(v.readerMode);
    j += L",\"forceDark\":" + Bool(v.forceDark);
    j += L",\"waOpen\":" + Bool(v.waOpen);
    j += L",\"waUnread\":" + std::to_wstring(v.waUnread);
    j += L",\"zoom\":" + std::to_wstring((int)std::lround(std::pow(1.2, v.zoomLevel) * 100.0));
    j += L",\"dlActive\":" + Bool(v.dlActive);
    j += L",\"dlPct\":" + std::to_wstring(v.dlPct);
    j += L",\"dlSeq\":" + std::to_wstring(v.dlSeq);
    j += L",\"shield\":" + v.shieldJson;
    j += L",\"proxy\":" + v.proxyJson;
    j += L",\"theme\":" + v.themeJson;
    j += L",\"keys\":" + v.keysJson;
    j += L"}";
    return listtext::Utf8(j);
}

std::wstring WindowTitle(const std::wstring& title, bool incognito) {
    return (title.empty() ? std::wstring(L"New tab") : title) +
           (incognito ? L" - NeonNet (Incognito)" : L" - NeonNet");
}

std::wstring SiteJson(const SiteView& v) {
    if (!v.shown) return L"null";
    const std::wstring kind = v.internal ? L"internal" : v.https ? L"secure" : L"insecure";
    std::wstring j = L"{\"origin\":" + JsonStr(v.origin) + L",\"host\":" + JsonStr(v.host) +
                     L",\"kind\":" + JsonStr(kind) + L",\"warn\":" + Bool(!v.internal && v.https && v.warn);
    if (!v.internal) {
        j += L",\"perms\":" + v.perms;
        j += L",\"darkHost\":" + JsonStr(v.darkHost);
        j += L",\"darkExempt\":" + Bool(v.darkExempt);
    }
    return j + L"}";
}

std::wstring ShieldJson(const ShieldView& v) {
    std::wstring j = L"{\"adsOn\":" + Bool(v.adsOn) + L",\"trackersOn\":" + Bool(v.trackersOn) +
                     L",\"host\":" + JsonStr(v.host) + L",\"siteAdsOff\":" + Bool(v.siteAdsOff) +
                     L",\"siteTrackersOff\":" + Bool(v.siteTrackersOff) +
                     L",\"ads\":" + std::to_wstring(v.ads) + L",\"trackers\":" + std::to_wstring(v.trackers) +
                     L",\"trackerList\":[";
    for (size_t i = 0; i < v.trackerList.size(); i++) {
        if (i) j += L",";
        j += JsonStr(v.trackerList[i]);
    }
    return j + L"]}";
}

std::wstring ThemeJson(const ThemeView& v) {
    return L"{\"preset\":" + JsonStr(v.preset) + L",\"pink\":" + JsonStr(v.pink) +
           L",\"pink2\":" + JsonStr(v.pink2) + L",\"cyan\":" + JsonStr(v.cyan) +
           L",\"light\":" + Bool(v.light) + L",\"lang\":" + JsonStr(v.lang) + L"}";
}

std::wstring BuildPalette(const PaletteView& p) {
    std::wstring j = L"{\"type\":\"togglePalette\",\"data\":{\"tabs\":[";
    for (size_t i = 0; i < p.tabs.size(); i++) {
        const PaletteTab& t = p.tabs[i];
        if (i) j += L",";
        j += L"{\"id\":" + std::to_wstring(t.id) +
             L",\"title\":" + JsonStr(t.title.empty() ? std::wstring(L"New tab") : t.title) +
             L",\"url\":" + JsonStr(t.url) +
             L",\"wsId\":" + std::to_wstring(t.workspace) +
             L",\"wsName\":" + JsonStr(t.hasWorkspace ? t.wsName : std::wstring()) +
             L",\"wsColor\":" + JsonStr(t.hasWorkspace ? t.wsColor : std::wstring(L"#00e5ff")) +
             L",\"pinned\":" + Bool(t.pinned) +
             L",\"muted\":" + Bool(t.muted) +
             L",\"audible\":" + Bool(t.audible) +
             L",\"discarded\":" + Bool(t.discarded) +
             L",\"split\":" + JsonStr(!t.inSplit ? std::wstring() : std::wstring(t.splitLeft ? L"L" : L"R")) +
             L",\"active\":" + Bool(t.active) + L"}";
    }
    j += L"],\"activePinned\":" + Bool(p.activePinned) +
         L",\"activeMuted\":" + Bool(p.activeMuted) +
         L",\"hasActive\":" + Bool(p.hasActive) +
         L",\"splitPartner\":" + Bool(p.splitPartner) +
         L",\"canReopen\":" + Bool(p.canReopen) +
         L",\"canStar\":" + Bool(p.canStar) +
         L",\"starred\":" + Bool(p.starred) +
         L",\"forceDark\":" + Bool(p.forceDark) +
         L",\"darkHost\":" + JsonStr(p.darkHost) +
         L",\"darkExempt\":" + Bool(p.darkExempt) +
         L",\"blockAds\":" + Bool(p.blockAds) +
         L",\"blockTrackers\":" + Bool(p.blockTrackers) +
         L",\"proxyOn\":" + Bool(p.proxyOn) +
         L",\"proxyName\":" + JsonStr(p.proxyName) +
         L",\"scan\":" + Bool(p.scanlines) +
         L",\"bookmarksBar\":" + Bool(p.bookmarksBar) +
         L",\"perf\":" + Bool(p.perfPanel) +
         L",\"waOpen\":" + Bool(p.waOpen) +
         L",\"waUnread\":" + std::to_wstring(p.waUnread) +
         L",\"splitActive\":" + Bool(p.splitActive) +
         L",\"canReader\":" + Bool(p.canReader) +
         L",\"readerMode\":" + Bool(p.readerMode) +
         L",\"incognito\":" + Bool(p.incognito) +
         L",\"keys\":" + p.keysJson +
         L",\"theme\":" + p.themeJson + L"}}";
    return j;
}

std::wstring FindResult(int count, int active) {
    return L"{\"type\":\"findResult\",\"count\":" + std::to_wstring(count) +
           L",\"active\":" + std::to_wstring(active) + L"}";
}

std::wstring Modal(bool on) { return L"{\"type\":\"modal\",\"on\":" + Bool(on) + L"}"; }

std::wstring WsEdit(int id) { return L"{\"type\":\"wsEdit\",\"id\":" + std::to_wstring(id) + L"}"; }

std::wstring CycleFocus(bool shift) { return L"{\"type\":\"cycleFocus\",\"shift\":" + Bool(shift) + L"}"; }

std::wstring Plain(const wchar_t* type) { return std::wstring(L"{\"type\":\"") + type + L"\"}"; }

}  // namespace chromestate
