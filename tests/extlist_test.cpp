// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extlist module (src/extlist.h): installed extension filtering, manifest/messages
// parsing, localization fallback, page path validation, sorting and JSON output. Run with: build.ps1 -Test

#include "extlist.h"
#include "listtext.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

using listtext::Utf8;

const wchar_t* const ID_A = L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
const wchar_t* const ID_B = L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
const wchar_t* const ID_C = L"cccccccccccccccccccccccccccccccc";
const wchar_t* const ID_UBO = L"ddkjiahejlhfcafbddmgiahcphecmpfh";
const wchar_t* const ID_PDF = L"mhjfbmdgcfjbbpaeojofohoefgiehjai";

std::string PrefsFor(const std::string& settingsBody) {
    return "{\"extensions\":{\"settings\":{" + settingsBody + "}}}";
}

void RealisticWebStoreAndComponentProfile() {
    const std::string prefs = PrefsFor(
        "\"" + Utf8(ID_UBO) + "\":{"
            "\"disable_reasons\":[],"
            "\"from_webstore\":true,"
            "\"location\":1,"
            "\"path\":\"ddkjiahejlhfcafbddmgiahcphecmpfh\\\\2026.1127.1828_0\""
        "},"
        "\"" + Utf8(ID_PDF) + "\":{"
            "\"disable_reasons\":[],"
            "\"from_webstore\":false,"
            "\"location\":5,"
            "\"path\":\"Z:\\\\build\\\\app\\\\pdf\""
        "}"
    );
    const std::string uboManifest = R"({
        "manifest_version": 3,
        "name": "__MSG_extName__",
        "version": "2026.1127.1828",
        "description": "__MSG_extShortDesc__",
        "options_page": "dashboard.html",
        "action": { "default_popup": "popup.html" }
    })";
    const std::string uboMessages = R"({
        "extName": { "message": "uBlock Origin Lite" },
        "extShortDesc": { "message": "An efficient content blocker." }
    })";
    const std::string pdfManifest = R"({
        "manifest_version": 2,
        "name": "Chromium PDF Viewer",
        "version": "1"
    })";

    const std::vector<extlist::Entry> got = extlist::Build(prefs, {
        { ID_UBO, uboManifest, uboMessages },
        { ID_PDF, pdfManifest, "" },
    });
    CHECK(got.size() == 1);
    if (got.size() != 1) return;
    CHECK(got[0].id == ID_UBO);
    CHECK(got[0].name == L"uBlock Origin Lite");
    CHECK(got[0].version == L"2026.1127.1828");
    CHECK(got[0].description == L"An efficient content blocker.");
    CHECK(got[0].enabled);
    CHECK(got[0].fromStore);
    CHECK(got[0].hasOptions && got[0].optionsPage == L"dashboard.html");
    CHECK(got[0].hasPopup && got[0].popupPage == L"popup.html");
}

void OnlyLocationsOneAndFourAreListed() {
    const std::string prefs = PrefsFor(
        "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":{\"location\":1,\"from_webstore\":true},"
        "\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\":{\"location\":4},"
        "\"cccccccccccccccccccccccccccccccc\":{\"location\":5,\"from_webstore\":false},"
        "\"dddddddddddddddddddddddddddddddd\":{\"location\":2},"
        "\"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee\":{\"location\":3},"
        "\"ffffffffffffffffffffffffffffffff\":{\"location\":10},"
        "\"gggggggggggggggggggggggggggggggg\":{\"location\":0},"
        "\"hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh\":{\"location\":\"1\"},"
        "\"iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii\":{\"location\":1.5},"
        "\"jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj\":{\"location\":true},"
        "\"kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk\":{},"
        "\"llllllllllllllllllllllllllllllll\":null"
    );
    const std::string m = R"({"name":"Ext","version":"1.0"})";
    const std::vector<extlist::Source> sources = {
        { L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", m, "" },
        { L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", m, "" },
        { L"cccccccccccccccccccccccccccccccc", m, "" },
        { L"dddddddddddddddddddddddddddddddd", m, "" },
        { L"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", m, "" },
        { L"ffffffffffffffffffffffffffffffff", m, "" },
        { L"gggggggggggggggggggggggggggggggg", m, "" },
        { L"hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh", m, "" },
        { L"iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii", m, "" },
        { L"jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj", m, "" },
        { L"kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk", m, "" },
        { L"llllllllllllllllllllllllllllllll", m, "" },
        { L"mmmmmmmmmmmmmmmmmmmmmmmmmmmmmmmm", m, "" },   // absent from Preferences
    };
    const std::vector<extlist::Entry> got = extlist::Build(prefs, sources);
    CHECK(got.size() == 2);
    if (got.size() != 2) return;
    CHECK(got[0].id == ID_A && got[0].fromStore);
    CHECK(got[1].id == ID_B && !got[1].fromStore);
}

void OnlyValidIdsAreAcceptedAndDeduplicated() {
    const std::wstring badIds[] = {
        L"",
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",      // 31 chars
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",    // 33 chars
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaap",    // wait: p is valid; check q below
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaq",     // 'q' outside a-p
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa0",     // digit
        L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa-",     // punctuation
        L"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",     // uppercase
        L"../aaaaaaaaaaaaaaaaaaaaaaaaaaaaa",     // path-like
    };
    std::string settings;
    std::vector<extlist::Source> sources;
    const std::string m = R"({"name":"N","version":"1"})";
    for (const auto& id : badIds) {
        if (id == L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaap") continue;   // 33 chars already covered above
        if (!settings.empty()) settings += ",";
        settings += "\"" + Utf8(id) + "\":{\"location\":1}";
        sources.push_back({ id, m, "" });
    }
    // Add one valid id twice to check deduplication.
    settings += ",\"" + Utf8(ID_A) + "\":{\"location\":1}";
    sources.push_back({ ID_A, m, "" });
    sources.push_back({ ID_A, R"({"name":"Duplicate","version":"2"})", "" });

    const std::vector<extlist::Entry> got = extlist::Build(PrefsFor(settings), sources);
    CHECK(got.size() == 1);
    if (got.size() == 1) CHECK(got[0].id == ID_A && got[0].name == L"N");
}

void EnabledAndDisableReasonsRules() {
    const std::string prefs = PrefsFor(
        "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":{\"location\":1},"
        "\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\":{\"location\":1,\"disable_reasons\":[],\"state\":1},"
        "\"cccccccccccccccccccccccccccccccc\":{\"location\":1,\"disable_reasons\":0,\"state\":1},"
        "\"dddddddddddddddddddddddddddddddd\":{\"location\":1,\"disable_reasons\":[1],\"state\":1},"
        "\"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee\":{\"location\":1,\"disable_reasons\":[\"user\"]},"
        "\"ffffffffffffffffffffffffffffffff\":{\"location\":1,\"disable_reasons\":4},"
        "\"gggggggggggggggggggggggggggggggg\":{\"location\":1,\"disable_reasons\":[],\"state\":0},"
        "\"hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh\":{\"location\":1,\"state\":0}"
    );
    const std::string m = R"({"name":"E","version":"1"})";
    const std::vector<extlist::Entry> got = extlist::Build(prefs, {
        { L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", m, "" },
        { L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", m, "" },
        { L"cccccccccccccccccccccccccccccccc", m, "" },
        { L"dddddddddddddddddddddddddddddddd", m, "" },
        { L"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", m, "" },
        { L"ffffffffffffffffffffffffffffffff", m, "" },
        { L"gggggggggggggggggggggggggggggggg", m, "" },
        { L"hhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhh", m, "" },
    });
    CHECK(got.size() == 8);
    if (got.size() != 8) return;
    CHECK(got[0].enabled);
    CHECK(got[1].enabled);
    CHECK(got[2].enabled);
    CHECK(!got[3].enabled);
    CHECK(!got[4].enabled);
    CHECK(!got[5].enabled);
    CHECK(!got[6].enabled);
    CHECK(!got[7].enabled);
}

void LocalizationLookupAndFallback() {
    const std::string prefs = PrefsFor(
        "\"" + Utf8(ID_A) + "\":{\"location\":1},"
        "\"" + Utf8(ID_B) + "\":{\"location\":1},"
        "\"" + Utf8(ID_C) + "\":{\"location\":1}"
    );
    // BOM + UTF-16 surrogate pair (rocket U+1F680) + case-insensitive message key + multiple tokens
    const std::string msgsA = "\xEF\xBB\xBF" R"({
        "AppName": { "message": "Rocket \uD83D\uDE80" },
        "part_one": { "message": "Fast" },
        "noMsg": { "description": "missing message field" },
        "badMsg": { "message": 42 }
    })";
    const std::string manA = R"({
        "name": "__MSG_appname__",
        "version": "1.2",
        "description": "__MSG_PART_ONE__ & __MSG_missingKey__ / __MSG_noMsg__ / __MSG_badMsg__"
    })";
    const std::string manB = R"({
        "name": "__MSG_extName__",
        "version": "1.0",
        "description": "Unclosed __MSG_tail and empty __MSG___"
    })";
    const std::string manC = R"({
        "name": "__MSG_fallbackName__",
        "version": "1.0",
        "description": "__MSG_fallbackDesc__"
    })";

    const std::vector<extlist::Entry> got = extlist::Build(prefs, {
        { ID_A, manA, msgsA },
        { ID_B, manB, "" },
        { ID_C, manC, "{not valid json" },   // corrupt messagesJson falls back without dropping entry
    });
    CHECK(got.size() == 3);
    if (got.size() != 3) return;
    // Sorted: ID_B ("extName"), ID_C ("fallbackName"), ID_A ("Rocket ...")
    CHECK(got[0].id == ID_B);
    CHECK(got[0].name == L"extName");
    CHECK(got[0].description == L"Unclosed __MSG_tail and empty __MSG___");

    CHECK(got[1].id == ID_C);
    CHECK(got[1].name == L"fallbackName");
    CHECK(got[1].description == L"fallbackDesc");

    CHECK(got[2].id == ID_A);
    CHECK(got[2].name == L"Rocket \xD83D\xDE80");
    CHECK(got[2].description == L"Fast & missingKey / noMsg / badMsg");
}

void OptionsPopupAndPathSanitization() {
    const std::string prefs = PrefsFor(
        "\"" + Utf8(ID_A) + "\":{\"location\":1},"
        "\"" + Utf8(ID_B) + "\":{\"location\":4}"
    );
    // Valid nested relative paths via options_ui.page and browser_action.default_popup
    const std::string manA = R"({
        "name": "Alpha",
        "version": "1",
        "options_ui": { "page": "ui/options.html?tab=1#sec" },
        "browser_action": { "default_popup": "pop/index.html" }
    })";
    const std::string manB = R"({
        "name": "Beta",
        "version": "1",
        "options_page": "",
        "options_ui": { "page": "opt.html" },
        "action": {}
    })";
    const std::vector<extlist::Entry> ok = extlist::Build(prefs, { { ID_A, manA, "" }, { ID_B, manB, "" } });
    CHECK(ok.size() == 2);
    if (ok.size() == 2) {
        CHECK(ok[0].hasOptions && ok[0].optionsPage == L"ui/options.html?tab=1#sec");
        CHECK(ok[0].hasPopup && ok[0].popupPage == L"pop/index.html");
        CHECK(ok[1].hasOptions && ok[1].optionsPage == L"opt.html");
        CHECK(!ok[1].hasPopup && ok[1].popupPage.empty());
    }

    // Unsafe paths must be rejected (left empty, hasOptions/hasPopup = false)
    const char* const badPaths[] = {
        "",
        "   ",
        "/options.html",
        "/etc/passwd",
        "//evil.example/popup.html",
        " /abs.html",
        "\\options.html",
        "\\\\server\\share\\x.html",
        "C:\\evil.html",
        "C:/evil.html",
        "C:evil.html",
        "..",
        "../secret.html",
        "sub/../../secret.html",
        "..\\secret.html",
        "a..b.html",
        "https://evil.example/popup.html",
        "http://evil.example/popup.html",
        "javascript:alert(1)",
        "data:text/html,hi",
        "file:///C:/x.html",
        "chrome-extension://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/x.html",
        "?only=query",
        "#onlyhash",
        "bad\nline.html",
    };
    const std::string onePref = PrefsFor("\"" + Utf8(ID_A) + "\":{\"location\":1}");
    for (const char* raw : badPaths) {
        std::string escaped;
        for (const char* p = raw; *p; p++) {
            if (*p == '\\') escaped += "\\\\";
            else if (*p == '\n') escaped += "\\n";
            else escaped += *p;
        }
        const std::string m = "{\"name\":\"X\",\"version\":\"1\",\"options_page\":\"" + escaped +
                              "\",\"action\":{\"default_popup\":\"" + escaped + "\"}}";
        const auto res = extlist::Build(onePref, { { ID_A, m, "" } });
        CHECK(res.size() == 1);
        if (res.size() == 1) {
            CHECK(!res[0].hasOptions && res[0].optionsPage.empty());
            CHECK(!res[0].hasPopup && res[0].popupPage.empty());
        }
    }
}

void MalformedJsonNeverCrashesAndYieldsNoEntry() {
    const std::string deep(200, '[');
    const std::string deepClose(200, ']');
    const std::string badPrefs[] = {
        "", "   ", "not json", "[]", "123", "{", "{\"extensions\":1}",
        "{\"extensions\":{\"settings\":[]}}",
        "{\"extensions\":{\"settings\":{}},}",
        "{\"extensions\":{\"settings\":{}}} extra",
        "{\"extensions\":{\"settings\":{\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":{\"location\":1}}}}",
        "{\"extensions\":{\"settings\":" + deep + deepClose + "}}",
    };
    const std::string validMan = R"({"name":"Good","version":"1"})";
    for (size_t i = 0; i < sizeof(badPrefs) / sizeof(badPrefs[0]); i++) {
        // The second-to-last case actually IS valid; skip checking empty for it.
        if (i == 10) continue;
        CHECK(extlist::Build(badPrefs[i], { { ID_A, validMan, "" } }).empty());
    }

    const std::string prefs = PrefsFor(
        "\"" + Utf8(ID_A) + "\":{\"location\":1},"
        "\"" + Utf8(ID_B) + "\":{\"location\":1}"
    );
    const std::string badManifests[] = {
        "", "   ", "{bad", "[]", "\"str\"", "{\"name\":\"X\",}", "{\"name\":\"X\"} trailing",
        "{\"name\":\"\\uZZZZ\"}", "{\"name\":\"unterminated}", "{\"name\":\x01}",
        "{\"a\":" + deep + deepClose + "}",
    };
    for (const std::string& bm : badManifests) {
        const auto got = extlist::Build(prefs, { { ID_A, bm, "" }, { ID_B, validMan, "" } });
        CHECK(got.size() == 1 && got[0].id == ID_B);
    }
}

void SortedCaseInsensitivelyThenByIdAndToJsonEscapes() {
    const std::string prefs = PrefsFor(
        "\"pppppppppppppppppppppppppppppppp\":{\"location\":1},"
        "\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\":{\"location\":1},"
        "\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\":{\"location\":1},"
        "\"cccccccccccccccccccccccccccccccc\":{\"location\":1}"
    );
    const std::vector<extlist::Entry> got = extlist::Build(prefs, {
        { L"pppppppppppppppppppppppppppppppp", R"({"name":"zeta","version":"1"})", "" },
        { L"cccccccccccccccccccccccccccccccc", R"({"name":"adblock","version":"1"})", "" },
        { L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", R"({"name":"Beta","version":"1"})", "" },
        { L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", R"({"name":"AdBlock","version":"1","description":"<script>\"x\"\\y\n"})", "" },
    });
    CHECK(got.size() == 4);
    if (got.size() != 4) return;
    CHECK(got[0].id == L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");   // AdBlock (id a...)
    CHECK(got[1].id == L"cccccccccccccccccccccccccccccccc");   // adblock (id c...)
    CHECK(got[2].id == L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");   // Beta
    CHECK(got[3].id == L"pppppppppppppppppppppppppppppppp");   // zeta

    CHECK(extlist::ToJson({}) == "[]");
    const std::string json = extlist::ToJson({ got[0] });
    CHECK(json == "[{\"id\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\",\"name\":\"AdBlock\",\"version\":\"1\","
                  "\"description\":\"\\u003cscript>\\\"x\\\"\\\\y\\u000a\","
                  "\"enabled\":true,\"fromStore\":false,\"hasOptions\":false,\"hasPopup\":false,"
                  "\"optionsPage\":\"\",\"popupPage\":\"\",\"icon\":\"\",\"manifestVersion\":0,\"homepage\":\"\","
                  "\"permissions\":[],\"hosts\":[],\"allSites\":false}]");

    extlist::Entry withIcon = got[0];
    withIcon.icon = L"data:image/png;base64,iVBORw0KGgo=";
    const std::string jsonWithIcon = extlist::ToJson({ withIcon });
    CHECK(jsonWithIcon.find(",\"popupPage\":\"\",\"icon\":\"data:image/png;base64,iVBORw0KGgo=\",") != std::string::npos);
}

void PagesAreBuiltFromAListedExtensionOnly() {
    extlist::Entry a;
    a.id = L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"; a.optionsPage = L"opts.html?x=1"; a.popupPage = L"popup.html";
    extlist::Entry b;
    b.id = L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";   // no pages
    const std::vector<extlist::Entry> list = { a, b };
    CHECK(extlist::PageUrl(list, a.id, L"options") == L"chrome-extension://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/opts.html?x=1");
    CHECK(extlist::PageUrl(list, a.id, L"popup") == L"chrome-extension://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/popup.html");
    CHECK(extlist::PageUrl(list, a.id, L"manage") == L"chrome://extensions/?id=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    CHECK(extlist::PageUrl(list, L"", L"manage") == L"chrome://extensions/");
    CHECK(extlist::PageUrl(list, b.id, L"options").empty());               // the manifest names no such page
    CHECK(extlist::PageUrl(list, b.id, L"popup").empty());
    CHECK(extlist::PageUrl(list, L"cccccccccccccccccccccccccccccccc", L"manage").empty());   // not a listed extension
    CHECK(extlist::PageUrl(list, L"", L"options").empty());
    CHECK(extlist::PageUrl(list, a.id, L"javascript:alert(1)").empty());   // only the three names
    CHECK(extlist::PageUrl(list, a.id, L"").empty());
    CHECK(std::wstring(extlist::StoreUrl()).rfind(L"https://", 0) == 0);
}

void IconPickingAndSanitization() {
    const std::string onePref = PrefsFor("\"" + Utf8(ID_A) + "\":{\"location\":1}");
    auto iconOf = [&](const std::string& manifestBody) -> std::wstring {
        const std::string m = "{\"name\":\"X\",\"version\":\"1\"," + manifestBody + "}";
        const auto got = extlist::Build(onePref, { { ID_A, m, "" } });
        CHECK(got.size() == 1);
        return got.size() == 1 ? got[0].iconPath : L"";
    };

    // Object with sizes 16/48/128 -> smallest >= 32 (48); only < 32 -> largest.
    CHECK(iconOf("\"action\":{\"default_icon\":{\"16\":\"a.png\",\"48\":\"b.png\",\"128\":\"c.png\"}}") == L"b.png");
    CHECK(iconOf("\"action\":{\"default_icon\":{\"16\":\"only16.png\"}}") == L"only16.png");
    CHECK(iconOf("\"action\":{\"default_icon\":{\"16\":\"a.png\",\"24\":\"b.png\"}}") == L"b.png");

    // String form and case-insensitive .png check.
    CHECK(iconOf("\"action\":{\"default_icon\":\"icons/Main.PNG\"}") == L"icons/Main.PNG");

    // Non-png and non-numeric keys ignored.
    CHECK(iconOf("\"action\":{\"default_icon\":{\"32\":\"vec.svg\",\"small\":\"s.png\",\"-1\":\"neg.png\",\"64\":\"ok.png\"}}") == L"ok.png");
    CHECK(iconOf("\"action\":{\"default_icon\":{\"32\":\"vec.svg\"}}").empty());

    // browser_action and icons fallbacks (including fallback when action.default_icon has no usable PNG).
    CHECK(iconOf("\"browser_action\":{\"default_icon\":{\"32\":\"ba.png\"}}") == L"ba.png");
    CHECK(iconOf("\"icons\":{\"16\":\"i16.png\",\"32\":\"i32.png\"}") == L"i32.png");
    CHECK(iconOf("\"action\":{\"default_icon\":\"vec.svg\"},\"icons\":{\"48\":\"fb.png\"}") == L"fb.png");
    CHECK(iconOf("\"action\":{\"default_icon\":\"action.png\"},\"browser_action\":{\"default_icon\":\"ba.png\"},\"icons\":{\"32\":\"ic.png\"}") == L"action.png");

    // Path rejection like optionsPage.
    CHECK(iconOf("\"icons\":{\"32\":\"../evil.png\"}").empty());
    CHECK(iconOf("\"icons\":{\"32\":\"/abs.png\"}").empty());
    CHECK(iconOf("\"icons\":{\"32\":\"C:/evil.png\"}").empty());
    CHECK(iconOf("\"icons\":{\"32\":\"../evil.png\",\"48\":\"good.png\"}") == L"good.png");
}

void PermissionsAndSiteAccessAreReadFromTheManifest() {
    const std::string pref = PrefsFor("\"" + Utf8(ID_A) + "\":{\"location\":1}");
    auto one = [&](const std::string& body) {
        const auto got = extlist::Build(pref, { { ID_A, "{\"name\":\"X\",\"version\":\"1\"," + body + "}", "" } });
        CHECK(got.size() == 1);
        return got.empty() ? extlist::Entry() : got[0];
    };

    // Manifest V3: API permissions, host_permissions and content script matches, each once.
    extlist::Entry e = one("\"manifest_version\":3,\"homepage_url\":\"https://example.com/x\","
                           "\"permissions\":[\"storage\",\"tabs\",\"storage\",\"bad name\",5],"
                           "\"host_permissions\":[\"https://a.com/*\"],"
                           "\"content_scripts\":[{\"matches\":[\"https://a.com/*\",\"https://b.com/*\"]}]");
    CHECK(e.manifestVersion == 3);
    CHECK(e.homepage == L"https://example.com/x");
    CHECK(e.permissions == (std::vector<std::wstring>{ L"storage", L"tabs" }));
    CHECK(e.hosts == (std::vector<std::wstring>{ L"https://a.com/*", L"https://b.com/*" }));
    CHECK(!e.allSites);

    // Manifest V2 keeps match patterns in "permissions"; <all_urls> and *://*/* cover every site.
    e = one("\"manifest_version\":2,\"permissions\":[\"cookies\",\"<all_urls>\"]");
    CHECK(e.permissions == (std::vector<std::wstring>{ L"cookies" }));
    CHECK(e.hosts == (std::vector<std::wstring>{ L"<all_urls>" }) && e.allSites);
    CHECK(one("\"host_permissions\":[\"*://*/*\"]").allSites);
    CHECK(!one("\"host_permissions\":[\"https://*.a.com/*\"]").allSites);

    // A homepage that is not http(s) is dropped; nothing declared gives empty lists.
    CHECK(one("\"homepage_url\":\"javascript:alert(1)\"").homepage.empty());
    e = one("\"manifest_version\":3");
    CHECK(e.permissions.empty() && e.hosts.empty() && !e.allSites);

    // Capped: a manifest cannot make the list unbounded.
    std::string many = "\"permissions\":[";
    for (int i = 0; i < 100; i++) many += (i ? "," : "") + std::string("\"p") + std::to_string(i) + "\"";
    CHECK(one(many + "]").permissions.size() == 40);

    // It reaches the page as JSON.
    const std::string json = extlist::ToJson({ one("\"manifest_version\":3,\"permissions\":[\"tabs\"]") });
    CHECK(json.find("\"permissions\":[\"tabs\"]") != std::string::npos);
    CHECK(json.find("\"manifestVersion\":3") != std::string::npos && json.find("\"allSites\":false") != std::string::npos);
}

void PngDataUrlRules() {
    const std::string sig("\x89PNG\r\n\x1a\n", 8);
    CHECK(extlist::PngDataUrl(sig) == L"data:image/png;base64,iVBORw0KGgo=");
    CHECK(extlist::PngDataUrl(sig + "abc") == L"data:image/png;base64,iVBORw0KGgphYmM=");
    CHECK(extlist::PngDataUrl(sig + std::string("\x00" "abc", 4)) == L"data:image/png;base64,iVBORw0KGgoAYWJj");

    CHECK(extlist::PngDataUrl("").empty());
    CHECK(extlist::PngDataUrl("\x89PNG\r\n\x1a").empty());       // 7 bytes
    CHECK(extlist::PngDataUrl("GIF89a\x01\x00\x01\x00").empty()); // wrong signature

    std::string maxOk = sig;
    maxOk.append(65536 - 8, '\0');
    CHECK(extlist::PngDataUrl(maxOk).rfind(L"data:image/png;base64,", 0) == 0);

    std::string tooBig = sig;
    tooBig.append(65537 - 8, '\0');
    CHECK(extlist::PngDataUrl(tooBig).empty());
}

void OverlayCorrectsStaleEntries() {
    extlist::Entry a;
    a.id = ID_A;
    a.enabled = false;
    extlist::Entry b;
    b.id = ID_B;
    b.enabled = true;
    std::vector<extlist::Entry> entries{ a, b };
    std::map<std::wstring, bool> wanted{ { ID_A, true }, { ID_B, false } };

    // The file still holds the old state: the list shows the asked one and keeps waiting.
    extlist::Overlay(entries, wanted);
    CHECK(entries[0].enabled && !entries[1].enabled);
    CHECK(wanted.size() == 2);

    // The file caught up: the entries agree, so the ids leave the waiting list.
    entries[0].enabled = true;
    entries[1].enabled = false;
    extlist::Overlay(entries, wanted);
    CHECK(entries[0].enabled && !entries[1].enabled && wanted.empty());

    // An id that is not listed (the extension was removed) leaves the waiting list too.
    wanted[ID_A] = false;
    wanted[L"zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"] = true;
    extlist::Overlay(entries, wanted);
    CHECK(!entries[0].enabled && !entries[1].enabled);
    CHECK(wanted.size() == 1 && wanted.count(ID_A) == 1);

    // Nothing wanted changes nothing.
    std::map<std::wstring, bool> none;
    extlist::Overlay(entries, none);
    CHECK(!entries[0].enabled && !entries[1].enabled && none.empty());
}

}  // namespace

void ExtlistTests() {
    RealisticWebStoreAndComponentProfile();
    OnlyLocationsOneAndFourAreListed();
    OnlyValidIdsAreAcceptedAndDeduplicated();
    EnabledAndDisableReasonsRules();
    LocalizationLookupAndFallback();
    OptionsPopupAndPathSanitization();
    MalformedJsonNeverCrashesAndYieldsNoEntry();
    SortedCaseInsensitivelyThenByIdAndToJsonEscapes();
    PagesAreBuiltFromAListedExtensionOnly();
    IconPickingAndSanitization();
    PngDataUrlRules();
    PermissionsAndSiteAccessAreReadFromTheManifest();
    OverlayCorrectsStaleEntries();
}
