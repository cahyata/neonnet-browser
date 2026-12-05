// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the toolbar state JSON (chromestate.h): the exact text of a default view and of one that
// uses every field, the escaping, and the small rules the module keeps. Run with: build.ps1 -Test
#include "chromestate.h"
#include "test.h"
#include <cctype>
#include <cstring>
#include <functional>
#include <string>

namespace {

using namespace chromestate;

void Is(const std::string& got, const std::string& want) {
    if (got != want) printf("got:  %s\nwant: %s\n", got.c_str(), want.c_str());
    CHECK(got == want);
}

bool Has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

// Enough of a JSON reader to say that the text is one value and nothing is left over.
bool ValidJson(const std::string& s) {
    size_t i = 0;
    auto ws = [&] {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
    };
    std::function<bool()> value;
    auto str = [&]() -> bool {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i++];
            if (c == '"') return true;
            if (c == '\\') {
                if (i >= s.size()) return false;
                char e = s[i++];
                if (e == 'u') {
                    for (int k = 0; k < 4; k++) {
                        if (i >= s.size() || !isxdigit((unsigned char)s[i])) return false;
                        i++;
                    }
                } else if (!strchr("\"\\/bfnrt", e)) {
                    return false;
                }
            } else if (c < 0x20) {
                return false;
            }
        }
        return false;
    };
    value = [&]() -> bool {
        ws();
        if (i >= s.size()) return false;
        if (s[i] == '"') return str();
        if (s[i] == '{') {
            i++;
            ws();
            if (i < s.size() && s[i] == '}') { i++; return true; }
            while (true) {
                if (!str()) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return false;
                i++;
                if (!value()) return false;
                ws();
                if (i < s.size() && s[i] == ',') { i++; ws(); continue; }
                if (i < s.size() && s[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (s[i] == '[') {
            i++;
            ws();
            if (i < s.size() && s[i] == ']') { i++; return true; }
            while (true) {
                if (!value()) return false;
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (s.compare(i, 4, "true") == 0) { i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { i += 4; return true; }
        size_t start = i;
        while (i < s.size() && strchr("-+.eE0123456789", s[i])) i++;
        return i > start;
    };
    if (!value()) return false;
    ws();
    return i == s.size();
}

// --- a default view -----------------------------------------------------------------------------

void DefaultText() {
    const View v;
    Is(Build(v),
       "{\"type\":\"state\",\"tabs\":[],\"active\":0,\"activeWs\":1,\"workspaces\":[],"
       "\"url\":\"\",\"canBack\":false,\"canFwd\":false,\"loading\":false,"
       "\"scan\":false,\"favicons\":false,\"incognito\":false,\"perf\":false,\"max\":false,"
       "\"tabLayout\":\"top\",\"sideCollapsed\":false,\"sideHover\":false,\"sideWidth\":240,\"addrWidth\":\"full\","
       "\"canStar\":false,\"starred\":false,\"bookmarksBar\":false,\"bar\":[],"
       "\"find\":false,\"findCase\":false,\"findText\":\"\","
       "\"search\":\"\",\"searchId\":\"\",\"searchName\":\"\",\"engines\":[],\"site\":{},"
       "\"splitActive\":false,\"splitLeft\":0,\"splitRight\":0,"
       "\"canReader\":false,\"readerMode\":false,\"forceDark\":false,\"waOpen\":false,\"waUnread\":0,"
       "\"zoom\":100,\"dlActive\":false,\"dlPct\":0,\"dlSeq\":0,"
       "\"shield\":{},\"proxy\":{},\"theme\":{},\"keys\":{}}");
}

// --- every field, in its order ------------------------------------------------------------------

void EveryField() {
    View v;
    v.title = L"not in the JSON";
    v.tabs = {
        { 3, L"One", L"https://a.example/", true, false, true, false, true, L"https://a.example/i.png" },
        { 4, L"Two", L"https://b.example/", false, true, false, true, false, L"" },
    };
    v.active = 4;
    v.activeWorkspace = 2;
    v.workspaces = {
        { 1, L"MAIN", L"dot", L"#00e5ff", 0 },
        { 2, L"WORK", L"star", L"#ff2e97", 2 },
    };
    v.url = L"https://b.example/";
    v.canBack = v.canFwd = true;
    v.scanlines = v.favicons = v.perfPanel = v.maximized = true;
    v.tabLayout = L"side";
    v.sideCollapsed = true;
    v.addrWidth = L"short";
    v.recordable = v.starred = true;
    v.bookmarksBar = true;
    v.bookmarksBarJson = L"[{\"id\":1}]";
    v.findOpen = v.findCase = true;
    v.findText = L"cat";
    v.searchUrl = L"https://s.example/?q=";
    v.searchId = L"ddg";
    v.searchName = L"Duck";
    v.enginesJson = L"[{\"id\":\"ddg\"}]";
    v.siteJson = L"{\"host\":\"b.example\"}";
    v.splitLeft = 3;
    v.splitRight = 4;
    v.canReader = v.readerMode = v.forceDark = v.waOpen = true;
    v.waUnread = 5;
    v.zoomLevel = 1.0;
    v.dlActive = true;
    v.dlPct = 42;
    v.dlSeq = 9;
    v.shieldJson = L"{\"n\":1}";
    v.proxyJson = L"{\"on\":true}";
    v.themeJson = L"{\"preset\":\"neon\"}";
    v.keysJson = L"{\"keys\":[]}";
    const std::string out = Build(v);
    Is(out,
       "{\"type\":\"state\",\"tabs\":["
       "{\"id\":3,\"title\":\"One\",\"url\":\"https://a.example/\",\"loading\":true,"
       "\"discarded\":false,\"audible\":true,\"muted\":false,\"pinned\":true,"
       "\"icon\":\"https://a.example/i.png\"},"
       "{\"id\":4,\"title\":\"Two\",\"url\":\"https://b.example/\",\"loading\":false,"
       "\"discarded\":true,\"audible\":false,\"muted\":true,\"pinned\":false}"
       "],\"active\":4,\"activeWs\":2,\"workspaces\":["
       "{\"id\":1,\"name\":\"MAIN\",\"icon\":\"dot\",\"color\":\"#00e5ff\",\"count\":0},"
       "{\"id\":2,\"name\":\"WORK\",\"icon\":\"star\",\"color\":\"#ff2e97\",\"count\":2}"
       "],\"url\":\"https://b.example/\",\"canBack\":true,\"canFwd\":true,\"loading\":false,"
       "\"scan\":true,\"favicons\":true,\"incognito\":false,\"perf\":true,\"max\":true,"
       "\"tabLayout\":\"side\",\"sideCollapsed\":true,\"sideHover\":false,\"sideWidth\":240,\"addrWidth\":\"short\","
       "\"canStar\":true,\"starred\":true,\"bookmarksBar\":true,\"bar\":[{\"id\":1}],"
       "\"find\":true,\"findCase\":true,\"findText\":\"cat\","
       "\"search\":\"https://s.example/?q=\",\"searchId\":\"ddg\",\"searchName\":\"Duck\","
       "\"engines\":[{\"id\":\"ddg\"}],\"site\":{\"host\":\"b.example\"},"
       "\"splitActive\":true,\"splitLeft\":3,\"splitRight\":4,"
       "\"canReader\":true,\"readerMode\":true,\"forceDark\":true,\"waOpen\":true,\"waUnread\":5,"
       "\"zoom\":120,\"dlActive\":true,\"dlPct\":42,\"dlSeq\":9,"
       "\"shield\":{\"n\":1},\"proxy\":{\"on\":true},\"theme\":{\"preset\":\"neon\"},"
       "\"keys\":{\"keys\":[]}}");
    CHECK(!Has(out, "not in the JSON"));   // the caption is not part of the message
}

// --- the rules ----------------------------------------------------------------------------------

void ErrorPageStopsForward() {
    View v;
    v.canBack = v.canFwd = true;
    v.loading = true;
    v.errorPage = true;
    CHECK(Has(Build(v), "\"canBack\":true,\"canFwd\":false,\"loading\":true,"));
    v.errorPage = false;
    CHECK(Has(Build(v), "\"canFwd\":true,"));
}

void IconNeedsFavicons() {
    View v;
    v.tabs = { { 1, L"t", L"u", false, false, false, false, false, L"i.png" } };
    CHECK(!Has(Build(v), "\"icon\":"));
    v.favicons = true;
    CHECK(Has(Build(v), "\"pinned\":false,\"icon\":\"i.png\"}"));
    v.tabs[0].icon.clear();
    CHECK(!Has(Build(v), "\"icon\":"));   // an empty icon adds no key, even with favicons on
}

void ZoomIsAPercent() {
    View v;
    CHECK(Has(Build(v), "\"zoom\":100,"));
    v.zoomLevel = 1.0;
    CHECK(Has(Build(v), "\"zoom\":120,"));
    v.zoomLevel = -1.0;
    CHECK(Has(Build(v), "\"zoom\":83,"));
    v.zoomLevel = 2.0;
    CHECK(Has(Build(v), "\"zoom\":144,"));
}

void WindowCaption() {
    CHECK(WindowTitle(L"", false) == L"New tab - NeonNet");
    CHECK(WindowTitle(L"Example", false) == L"Example - NeonNet");
    CHECK(WindowTitle(L"", true) == L"New tab - NeonNet (Incognito)");
    CHECK(WindowTitle(L"Example", true) == L"Example - NeonNet (Incognito)");
}

void Escaping() {
    std::wstring special = L"q\" b\\ n\n r\r t\t c";
    special += (wchar_t)0x01;
    special += L" ls";
    special += (wchar_t)0x2028;
    special += L" ps";
    special += (wchar_t)0x2029;
    special += L" lt< e";
    special += (wchar_t)0x00e9;
    special += L" emo";
    special += (wchar_t)0xD83D;   // U+1F600, a surrogate pair in UTF-16
    special += (wchar_t)0xDE00;
    std::string want = "\"q\\\" b\\\\ n\\n r\\r t\\t c\\u0001 ls\\u2028 ps\\u2029 lt< e";
    want += "\xc3\xa9";
    want += " emo";
    want += "\xf0\x9f\x98\x80";
    want += "\"";
    View v;
    v.tabs = { { 1, special, special, false, false, false, false, false, L"" } };
    v.findText = special;
    const std::string out = Build(v);
    CHECK(Has(out, "{\"id\":1,\"title\":" + want + ",\"url\":" + want + ",\"loading\":false"));
    CHECK(Has(out, "\"findText\":" + want + ","));
    // current behaviour: '<' is not escaped here, unlike listtext::Json()
    CHECK(!Has(out, "\\u003c"));
}

void BookmarksBarText() {
    View v;
    v.bookmarksBarJson = L"[{\"id\":9}]";
    CHECK(Has(Build(v), "\"bookmarksBar\":false,\"bar\":[]"));   // off: the cached text is not sent
    v.bookmarksBar = true;
    CHECK(Has(Build(v), "\"bookmarksBar\":true,\"bar\":[{\"id\":9}]"));
}

void TabLayoutKeys() {
    View v;
    CHECK(Has(Build(v), "\"tabLayout\":\"top\",\"sideCollapsed\":false,\"sideHover\":false,\"sideWidth\":240,\"addrWidth\":\"full\","));
    v.tabLayout = L"side";
    v.sideCollapsed = true;
    v.addrWidth = L"short";
    CHECK(Has(Build(v), "\"tabLayout\":\"side\",\"sideCollapsed\":true,\"sideHover\":false,\"sideWidth\":240,\"addrWidth\":\"short\","));
    CHECK(ValidJson(Build(v)));
}

void CanStarRules() {
    View v;
    CHECK(Has(Build(v), "\"canStar\":false,"));
    v.recordable = true;
    CHECK(Has(Build(v), "\"canStar\":true,"));
    v.incognito = true;
    CHECK(Has(Build(v), "\"canStar\":false,"));
}

void SplitActiveFollowsLeftPane() {
    View v;
    CHECK(Has(Build(v), "\"splitActive\":false,\"splitLeft\":0,\"splitRight\":0,"));
    v.splitLeft = 5;
    v.splitRight = 6;
    CHECK(Has(Build(v), "\"splitActive\":true,\"splitLeft\":5,\"splitRight\":6,"));
    // current behaviour: only the left pane decides, so a right pane alone would still be off
    v.splitLeft = 0;
    v.splitRight = 6;
    CHECK(Has(Build(v), "\"splitActive\":false,\"splitLeft\":0,\"splitRight\":6,"));
    v.splitLeft = 5;
    v.splitRight = 0;
    CHECK(Has(Build(v), "\"splitActive\":true,\"splitLeft\":5,\"splitRight\":0,"));
}

void OutputIsJson() {
    View v;
    CHECK(ValidJson(Build(v)));
    v.tabs = { { 1, L"a\"b", L"https://x.example/?a=1&b=2", true, false, false, false, false, L"i" } };
    v.workspaces = { { 1, L"MAIN", L"dot", L"#00e5ff", 1 } };
    v.favicons = true;
    v.splitLeft = 1;
    v.splitRight = 1;
    v.bookmarksBar = true;
    v.bookmarksBarJson = L"[{\"id\":1,\"title\":\"a<b\"}]";
    CHECK(ValidJson(Build(v)));
    v.bookmarksBarJson = L"[]";
    v.siteJson = L"{\"host\":\"x.example\"}";
    CHECK(ValidJson(Build(v)));
}

}  // namespace

void ChromeStateTests() {
    DefaultText();
    EveryField();
    ErrorPageStopsForward();
    IconNeedsFavicons();
    ZoomIsAPercent();
    WindowCaption();
    Escaping();
    BookmarksBarText();
    TabLayoutKeys();
    CanStarRules();
    SplitActiveFollowsLeftPane();
    OutputIsJson();
}
