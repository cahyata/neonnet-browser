// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The state JSON of chromestate.h, moved out of main.cpp. Behaviour is unchanged: the same keys in
// the same order, the same quoting and the same numbers.
#include "chromestate.h"
#include "listtext.h"

#include <cmath>

namespace chromestate {
namespace {

// main.cpp's JsonStr() for the state message. It is not listtext::Json(): that one writes '<' as
// \u003c, which this message never did, and it does not escape U+2028 and U+2029, which this one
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

}  // namespace chromestate
