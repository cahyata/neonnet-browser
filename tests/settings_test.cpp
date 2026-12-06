// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the settings module through its interface, with storage in memory: nothing on this
// computer is read or changed. Run with: build.ps1 -Test
#include "settings.h"
#include "json.h"
#include "test.h"
#include <set>

using settings::Id;

// For every setting: a value that is allowed and differs from the default. A new setting needs a line here.
struct Sample { const wchar_t* name; const wchar_t* other; bool incognitoSaves; };
static const Sample SAMPLES[] = {
    { L"scan", L"0", true }, { L"autoUpdate", L"0", true }, { L"askDownload", L"1", true }, { L"fastDownload", L"0", true },
    { L"dlSubfolder", L"0", true }, { L"dlCategories", L"0", true }, { L"restoreSession", L"1", true }, { L"favicons", L"0", true },
    { L"bookmarksBar", L"0", true }, { L"httpsOnly", L"1", true }, { L"blockAds", L"0", true }, { L"blockTrackers", L"0", true },
    { L"stripTracking", L"0", true }, { L"block3pCookies", L"1", true }, { L"strictReferrer", L"1", true }, { L"savePasswords", L"0", true },
    { L"a11yTree", L"1", true }, { L"reducedMotion", L"1", true }, { L"highContrast", L"1", true }, { L"welcomeDismissed", L"1", false },
    { L"smoothScroll", L"0", true }, { L"netSpeed", L"0", true }, { L"forceDark", L"1", true }, { L"lightMode", L"1", false },
    { L"bgLimit", L"1", true }, { L"batterySaver", L"1", true }, { L"batteryAuto", L"1", true }, { L"netLimitAll", L"1", true },
    { L"sideTabsCollapsed", L"1", true },
    { L"sideTabsHover", L"0", true }, { L"sideTabsWidth", L"300", true },
    { L"minFontSize", L"16", true }, { L"fastConnections", L"16", true }, { L"ramLimitMB", L"2048", true }, { L"netLimitKB", L"512", true },
    { L"dockDefault", L"2", true }, { L"dockWidth", L"640", true }, { L"readerSize", L"22", true }, { L"smoothStep", L"200", true },
    { L"smoothTime", L"700", true }, { L"devDock", L"3", true },
    { L"lang", L"id", false }, { L"readerTheme", L"sepia", true }, { L"readerFont", L"mono", true }, { L"home", L"https://example.com/", true },
    { L"dohMode", L"secure", true }, { L"dohProvider", L"quad9", true }, { L"dohCustom", L"https://dns.example/q", true },
    { L"accentPreset", L"plasma", false }, { L"accentPink", L"#123abc", false }, { L"accentCyan", L"#abcdef", false },
    { L"tabLayout", L"side", true }, { L"addressBarWidth", L"short", true },
};

static std::wstring Value(Id id) {   // as the settings page would write it
    std::string json;
    settings::AppendJson(json);
    for (const Sample& s : SAMPLES) {
        Id other;
        if (settings::Find(s.name, other) && other == id) {
            std::string key = JsonUtf8(s.name) + ":";
            size_t p = json.find(key);
            if (p == std::string::npos) return L"?";
            p += key.size();
            std::string v = json[p] == '"' ? json.substr(p + 1, json.find('"', p + 1) - p - 1) : json.substr(p, json.find(',', p) - p);
            if (v == "true") v = "1";
            if (v == "false") v = "0";
            return std::wstring(v.begin(), v.end());
        }
    }
    return L"?";
}

static void EverySettingHasASample() {
    std::set<Id> seen;
    for (const Sample& s : SAMPLES) {
        Id id;
        CHECK(settings::Find(s.name, id));
        if (settings::Find(s.name, id)) seen.insert(id);
    }
    CHECK(seen.size() == (size_t)Id::Count);
}

static void EverySettingRoundTrips(bool incognito) {
    for (const Sample& s : SAMPLES) {
        Memory m;
        settings::Setup setup;
        setup.incognito = incognito;
        settings::Load(m, setup);
        Id id;
        if (!settings::Find(s.name, id)) continue;
        std::wstring def = Value(id);
        CHECK(def != s.other);
        CHECK(settings::Set(id, s.other));
        CHECK(Value(id) == s.other);
        settings::Load(m, setup);   // as after a restart
        bool kept = !incognito || s.incognitoSaves;
        CHECK(Value(id) == (kept ? std::wstring(s.other) : def));
        if (!kept) CHECK(m.writes == 0);
    }
}

static void DefaultsWithEmptyStorage() {
    Memory m;
    settings::Load(m, {});
    CHECK(settings::Flag(Id::Scanlines) && settings::Flag(Id::BlockAds) && !settings::Flag(Id::HttpsOnly));
    CHECK(settings::Number(Id::DockWidth) == 500 && settings::Number(Id::SmoothStep) == 120 && settings::Number(Id::FastConnections) == 8);
    CHECK(settings::Text(Id::Lang) == L"en" && settings::Text(Id::HomePage).empty() && settings::Text(Id::DohProvider) == L"cloudflare");
    CHECK(settings::Text(Id::AccentPink) == L"#ff2e97" && settings::Text(Id::AccentCyan) == L"#00e5ff");
    CHECK(!settings::Flag(Id::SideTabsCollapsed) && settings::Flag(Id::SideTabsHover));
    CHECK(settings::Text(Id::TabLayout) == L"top" && settings::Text(Id::AddressBarWidth) == L"full");
    CHECK(m.writes == 0);
}

static void StoredValuesThatAreNotAllowed() {
    Memory m;
    m.numbers = { { L"SmoothStep", 100 }, { L"MinFontSize", 13 }, { L"DockWidth", 5000 }, { L"RamLimitMB", 0xffffffffUL }, { L"BgLimit", 7 } };
    m.texts = { { L"ReaderTheme", L"blue" }, { L"HomePage", L"ftp://x" }, { L"DohCustom", L"http://x" }, { L"AccentPreset", L"nope" }, { L"AccentPink", L"#000000" },
                { L"TabLayout", L"left" }, { L"AddressBarWidth", L"wide" } };
    settings::Load(m, {});
    CHECK(settings::Number(Id::SmoothStep) == 120);
    CHECK(settings::Number(Id::MinFontSize) == 0);
    CHECK(settings::Number(Id::DockWidth) == 500);
    CHECK(settings::Number(Id::RamLimitMB) == 0);
    CHECK(settings::Flag(Id::BgLimit));   // any non-zero number is on
    CHECK(settings::Text(Id::ReaderTheme) == L"neon");
    CHECK(settings::Text(Id::HomePage).empty() && settings::Text(Id::DohCustom).empty());
    CHECK(settings::Text(Id::AccentPreset) == L"synthwave" && settings::Text(Id::AccentPink) == L"#ff2e97");
    CHECK(settings::Text(Id::TabLayout) == L"top" && settings::Text(Id::AddressBarWidth) == L"full");
}

static void RejectedChangesDoNothing() {
    Memory m;
    int calls = 0;
    settings::Setup setup;
    setup.onChange = [&](Id) { calls++; };
    settings::Load(m, setup);
    struct Bad { Id id; const wchar_t* v; };
    const Bad bad[] = { { Id::HttpsOnly, L"2" }, { Id::HttpsOnly, L"" }, { Id::HttpsOnly, L"x" }, { Id::MinFontSize, L"13" }, { Id::MinFontSize, L"016" },
                        { Id::RamLimitMB, L"abc" }, { Id::RamLimitMB, L"100" }, { Id::DockWidth, L"-300" }, { Id::DockWidth, L"99999999999" },
                        { Id::Lang, L"fr" }, { Id::HomePage, L"javascript:alert(1)" }, { Id::DohCustom, L"https://a b" }, { Id::AccentPink, L"red" },
                        { Id::TabLayout, L"left" }, { Id::TabLayout, L"" }, { Id::AddressBarWidth, L"wide" } };
    for (const Bad& b : bad) {
        CHECK(!settings::Allowed(b.id, b.v));
        CHECK(!settings::Set(b.id, b.v));
    }
    CHECK(!settings::Allowed(Id::HomePage, L"https://" + std::wstring(500, L'a')));
    CHECK(settings::Allowed(Id::HomePage, L"HTTP://UPPER.example") && settings::Allowed(Id::HomePage, L"file:///C:/x.html"));
    CHECK(calls == 0 && m.writes == 0);
    Id id;
    CHECK(!settings::Find(L"checkUpdate", id) && !settings::Find(L"search", id) && !settings::Find(L"nosuchkey", id));
}

// What the settings page may send: a real setting's own rule, or one of the actions that page sends
// under a name that is not a setting. The size limits are checked at their edges.
static void SetValueRule() {
    // a real setting follows its own rule, and the search answer does not matter
    CHECK(settings::ValidSetValue(L"scan", L"1", false));
    CHECK(settings::ValidSetValue(L"scan", L"0", true));
    CHECK(!settings::ValidSetValue(L"scan", L"2", true));
    CHECK(settings::ValidSetValue(L"home", L"https://example.com/", false));
    CHECK(!settings::ValidSetValue(L"home", L"ftp://x", false));
    // neither a setting nor an action
    CHECK(!settings::ValidSetValue(L"nosuchkey", L"1", true));
    CHECK(!settings::ValidSetValue(L"", L"", true));
    // the chosen search engine exists, or does not
    CHECK(settings::ValidSetValue(L"search", L"google", true));
    CHECK(!settings::ValidSetValue(L"search", L"google", false));
    // the site-exception keys: a host, not empty, under 256 characters
    const wchar_t* lists[] = { L"adsExemptDel", L"trackersExemptDel", L"darkExemptDel", L"cookie3pExemptAdd", L"cookie3pExemptDel" };
    for (const wchar_t* key : lists) {
        CHECK(settings::ValidSetValue(key, L"example.com", false));
        CHECK(!settings::ValidSetValue(key, L"", false));
        CHECK(settings::ValidSetValue(key, std::wstring(255, L'a'), false));
        CHECK(!settings::ValidSetValue(key, std::wstring(256, L'a'), false));
    }
    // the default browser and the update actions: one value each
    CHECK(settings::ValidSetValue(L"defaultBrowser", L"1", false));
    CHECK(!settings::ValidSetValue(L"defaultBrowser", L"0", false));
    CHECK(!settings::ValidSetValue(L"defaultBrowser", L"true", false));
    for (const wchar_t* v : { L"1", L"restart", L"download" }) CHECK(settings::ValidSetValue(L"checkUpdate", v, false));
    for (const wchar_t* v : { L"", L"0", L"2", L"Restart" }) CHECK(!settings::ValidSetValue(L"checkUpdate", v, false));
    // proceed: a certificate or plain-http address NeonNet itself warned about, under 2100 characters
    CHECK(settings::ValidSetValue(L"proceed", L"cert|https://example.com/", false));
    CHECK(settings::ValidSetValue(L"proceed", L"http|http://example.com/", false));
    CHECK(!settings::ValidSetValue(L"proceed", L"cert|http://example.com/", false));
    CHECK(!settings::ValidSetValue(L"proceed", L"http|https://example.com/", false));
    CHECK(!settings::ValidSetValue(L"proceed", L"https://example.com/", false));
    CHECK(!settings::ValidSetValue(L"proceed", L"", false));
    const std::wstring head = L"cert|https://";
    CHECK(settings::ValidSetValue(L"proceed", head + std::wstring(2099 - head.size(), L'a'), false));
    CHECK(!settings::ValidSetValue(L"proceed", head + std::wstring(2100 - head.size(), L'a'), false));
}

static void ListenerHearsChangesOnly() {
    Memory m;
    std::vector<Id> heard;
    settings::Setup setup;
    setup.onChange = [&](Id id) { heard.push_back(id); };
    settings::Load(m, setup);
    CHECK(settings::SetNumber(Id::HttpsOnly, 0));   // already off: saved, not announced
    CHECK(heard.empty() && m.numbers.count(L"HttpsOnly") == 1);
    CHECK(settings::SetNumber(Id::HttpsOnly, 1));
    CHECK(settings::SetNumber(Id::HttpsOnly, 1));
    CHECK(heard.size() == 1 && heard[0] == Id::HttpsOnly);
}

static void EmptyTextIsErased() {
    Memory m;
    settings::Load(m, {});
    CHECK(settings::Set(Id::HomePage, L"https://example.com/"));
    CHECK(m.texts.count(L"HomePage") == 1);
    CHECK(settings::Set(Id::HomePage, L""));
    CHECK(m.texts.count(L"HomePage") == 0);
}

static void WindowsDecidesUntilTheUserDoes() {
    Memory m;
    settings::Setup setup;
    setup.systemReducedMotion = true;
    settings::Load(m, setup);
    CHECK(settings::Flag(Id::ReducedMotion) && !settings::Flag(Id::HighContrast));
    m.numbers[L"ReducedMotion"] = 2;
    m.numbers[L"HighContrast"] = 1;
    settings::Load(m, setup);
    CHECK(settings::Flag(Id::ReducedMotion) && settings::Flag(Id::HighContrast));
    CHECK(settings::SetNumber(Id::ReducedMotion, 1));   // choosing what Windows says still counts as choosing
    CHECK(m.numbers[L"ReducedMotion"] == 1);
    settings::Load(m, {});
    CHECK(settings::Flag(Id::ReducedMotion));
}

static void AccentRules() {
    Memory m;
    int calls = 0;
    settings::Setup setup;
    setup.onChange = [&](Id) { calls++; };
    settings::Load(m, setup);
    CHECK(settings::Set(Id::AccentPreset, L"plasma"));
    CHECK(settings::Text(Id::AccentPink) == L"#00e5ff" && settings::Text(Id::AccentCyan) == L"#b967ff");
    CHECK(m.texts[L"AccentPink"] == L"#00e5ff" && m.texts[L"AccentCyan"] == L"#b967ff" && calls == 1);
    CHECK(settings::Set(Id::AccentPreset, L"custom"));
    CHECK(settings::Text(Id::AccentPink) == L"#00e5ff" && calls == 2);
    CHECK(settings::Set(Id::AccentPreset, L"amber"));
    CHECK(settings::Set(Id::AccentPink, L"#123ABC"));
    CHECK(settings::Text(Id::AccentPreset) == L"custom" && settings::Text(Id::AccentPink) == L"#123abc");
    CHECK(settings::Text(Id::AccentCyan) == L"#3db8ff" && m.texts[L"AccentPreset"] == L"custom" && calls == 4);
    CHECK(settings::Set(Id::AccentPreset, L"amber"));
    // the same colour again: the preset turns custom, which is a change
    CHECK(settings::Set(Id::AccentPink, L"#ff9a3c"));
    CHECK(settings::Text(Id::AccentPreset) == L"custom" && calls == 6);
    settings::Load(m, setup);
    CHECK(settings::Text(Id::AccentPink) == L"#ff9a3c" && settings::Text(Id::AccentCyan) == L"#3db8ff");
}

static void JsonShape() {
    Memory m;
    settings::Load(m, {});
    std::string json = "{";
    settings::AppendJson(json);
    json += "}";
    CHECK(json.find("{\"scan\":true,") == 0);
    CHECK(json.find("\"dockWidth\":500,") != std::string::npos);
    CHECK(json.find("\"home\":\"\",") != std::string::npos);
    CHECK(JsonUtf8(L"a\"b\\c<d\n\u00e9") == "\"a\\\"b\\\\c\\u003cd\\u000a\xc3\xa9\"");
}

// The settings the page's controls do not reach through data-setting, each with where its control
// lives or why it has none. SettingsPageUsesRealNames() checks every entry is a real setting and is
// not also tagged, so the list cannot rot.
struct Elsewhere { const char* name; const char* where; };
static const Elsewhere ELSEWHERE[] = {
    // inverted: the toggle is ON while the setting is 0; its own onclick writes it
    { "welcomeDismissed", "button #showWelcome, own onclick" },
    // selects and inputs with their own onchange or save function, not the binder
    { "lightMode", "select #lightMode, own onchange" },
    { "lang", "select #lang, own onchange" },
    { "home", "text box #home, saved by saveHome()" },
    { "dohCustom", "text box #dohCustom, saved by saveDohCustom(), shown only for a custom DoH" },
    { "accentPink", "colour input #accentPink, own onchange" },
    { "accentCyan", "colour input #accentCyan, own onchange" },
    // a preset is picked from the swatches built in JS, and reset by #themeReset
    { "accentPreset", "swatch buttons built in JS (own onclick), #themeReset" },
    // no page control: the side tab strip is dragged in the toolbar, which sends "sidewidth" (main.cpp)
    { "sideTabsWidth", "no page control: dragged in the toolbar, see the sidewidth command in main.cpp" },
};

// The index of the quote that closes the JSON or HTML string opened at `open`, or npos.
static size_t StringEnd(const std::string& text, size_t open) {
    for (size_t i = open + 1; i < text.size(); i++) {
        if (text[i] == '\\') i++;
        else if (text[i] == '"') return i;
    }
    return std::string::npos;
}

// The value of key="..." inside one tag, or "" when the tag has none.
static std::string Attr(const std::string& tag, const char* key) {
    const std::string pat = std::string(key) + "=\"";
    size_t p = tag.find(pat);
    if (p == std::string::npos) return "";
    p += pat.size();
    size_t end = tag.find('"', p);
    return end == std::string::npos ? "" : tag.substr(p, end - p);
}

static bool Contains(const std::vector<std::string>& names, const std::string& name) {
    for (const std::string& n : names) if (n == name) return true;
    return false;
}

// The names of the top-level keys of a JSON object whose values are strings, numbers or booleans.
static std::vector<std::string> TopLevelKeys(const std::string& json) {
    std::vector<std::string> keys;
    size_t i = 1;   // past the "{"
    while (i < json.size() && json[i] == '"') {
        size_t end = StringEnd(json, i);
        if (end == std::string::npos) break;
        keys.push_back(json.substr(i + 1, end - i - 1));
        i = end + 1;
        if (i >= json.size() || json[i] != ':') break;
        i++;
        if (i < json.size() && json[i] == '"') {
            size_t valueEnd = StringEnd(json, i);
            if (valueEnd == std::string::npos) break;
            i = valueEnd + 1;
        } else {
            while (i < json.size() && json[i] != ',' && json[i] != '}') i++;
        }
        if (i < json.size() && json[i] == ',') i++;
    }
    return keys;
}

// Every control the settings page wires to a setting must name a real one, and a select may offer only
// values that setting allows. Every setting must have such a control or an entry in ELSEWHERE.
static void SettingsPageUsesRealNames() {
    FILE* f = nullptr;
    CHECK(fopen_s(&f, "ui\\settings.html", "rb") == 0);
    if (!f) return;
    std::string page;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) page.append(buf, n);
    fclose(f);

    // every tag with data-setting; a select's <option value> must pass the setting's own rule
    std::vector<std::string> tagged;
    for (size_t at = page.find("data-setting=\""); at != std::string::npos; at = page.find("data-setting=\"", at + 1)) {
        const size_t lt = page.rfind('<', at), gt = page.find('>', at);
        if (lt == std::string::npos || gt == std::string::npos) { CHECK(false); break; }
        const std::string tag = page.substr(lt, gt - lt + 1);
        const std::string name = Attr(tag, "data-setting");
        tagged.push_back(name);
        Id id = Id::Count;
        const bool known = settings::Find(std::wstring(name.begin(), name.end()), id);
        if (!known) printf("unknown setting on the page: %s\n", name.c_str());
        CHECK(known);
        if (tag.compare(0, 7, "<select") != 0) continue;
        const size_t endTag = page.find("</select>", gt);
        if (endTag == std::string::npos) { CHECK(false); continue; }
        for (size_t o = page.find("<option", gt); o != std::string::npos && o < endTag; o = page.find("<option", o + 1)) {
            const std::string value = Attr(page.substr(o, page.find('>', o) - o + 1), "value");
            const bool ok = known && settings::Allowed(id, std::wstring(value.begin(), value.end()));
            if (!ok) printf("select %s offers the value %s, which the setting does not allow\n", name.c_str(), value.c_str());
            CHECK(ok);
        }
    }
    CHECK(tagged.size() >= 40);

    // every setting the JSON carries has a tagged control or an entry in ELSEWHERE
    Memory m;
    settings::Load(m, {});
    std::string json = "{";
    settings::AppendJson(json);
    json += "}";
    const std::vector<std::string> keys = TopLevelKeys(json);
    CHECK(keys.size() == (size_t)Id::Count);
    for (const std::string& key : keys) {
        bool elsewhere = false;
        for (const Elsewhere& e : ELSEWHERE) if (key == e.name) elsewhere = true;
        if (!Contains(tagged, key) && !elsewhere) printf("setting with no control on the page: %s\n", key.c_str());
        CHECK(Contains(tagged, key) || elsewhere);
    }

    // every entry in ELSEWHERE is a real setting, and has no data-setting control as well
    for (const Elsewhere& e : ELSEWHERE) {
        CHECK(Contains(keys, e.name));
        if (Contains(tagged, e.name)) printf("listed in ELSEWHERE but tagged data-setting: %s\n", e.name);
        CHECK(!Contains(tagged, e.name));
    }
}

void SitesTests();      // sites_test.cpp
void CommandsTests();   // commands_test.cpp
void RequestsTests();   // requests_test.cpp
void LaunchArgsTests();   // launchargs_test.cpp
void DownloadsTests();  // downloads_test.cpp
void FilesTests();   // files_test.cpp
void ProfilePrefsTests();   // profileprefs_test.cpp
void StrayWinTests();   // straywin_test.cpp
void BookmarksTests();   // bookmarks_test.cpp
void HistoryTests();     // history_test.cpp
void DownloadListTests();// downloadlist_test.cpp
void ListTextTests();    // listtext_test.cpp
void SuggestTests();     // suggest_test.cpp
void ProxiesTests();   // proxies_test.cpp
void PasswordsTests();   // passwords_test.cpp
void PermissionsTests();   // permissions_test.cpp
void NewTabTests();   // newtab_test.cpp
void EnginesTests();   // engines_test.cpp
void TabsTests();   // tabs_test.cpp
void WebRulesTests();   // webrules_test.cpp
void DlJobsTests();   // dljobs_test.cpp
void ExtdlTests();    // extdl_test.cpp
void ExtlistTests();  // extlist_test.cpp
void ExtscanTests();  // extscan_test.cpp
void ExtpopupTests();  // extpopup_test.cpp
void ExtctlTests();    // extctl_test.cpp
void SleepTests();   // sleep_test.cpp
void ClearingTests();   // clearing_test.cpp
void PerfPanelTests();   // perfpanel_test.cpp
void ReactionsTests();   // reactions_test.cpp
void ProxyconnTests();   // proxyconn_test.cpp
void PwcaptureTests();   // pwcapture_test.cpp
void PageEffectsTests();   // pageeffects_test.cpp
void CtxMenuTests();   // ctxmenu_test.cpp
void UpdStateTests();   // updstate_test.cpp
void UpdFetchTests();   // updfetch_test.cpp
void UpdaterTests();    // updater_test.cpp
void SessionTests();   // session_test.cpp
void PopupsTests();    // popups_test.cpp
void UserRulesTests();   // usrules_test.cpp
void ChromeStateTests(); // chromestate_test.cpp
void GeometryTests();    // geometry_test.cpp
void SettingsPageTests(); // settingspage_test.cpp
void DockTests();        // dock_test.cpp
void JsonvalTests();     // jsonval_test.cpp

int main() {
    EverySettingHasASample();
    EverySettingRoundTrips(false);
    EverySettingRoundTrips(true);
    DefaultsWithEmptyStorage();
    StoredValuesThatAreNotAllowed();
    RejectedChangesDoNothing();
    SetValueRule();
    ListenerHearsChangesOnly();
    EmptyTextIsErased();
    WindowsDecidesUntilTheUserDoes();
    AccentRules();
    JsonShape();
    SettingsPageUsesRealNames();
    SitesTests();
    CommandsTests();
    RequestsTests();
    LaunchArgsTests();
    DownloadsTests();
    FilesTests();
    ProfilePrefsTests();
    StrayWinTests();
    BookmarksTests();
    HistoryTests();
    DownloadListTests();
    ListTextTests();
    SuggestTests();
    ProxiesTests();
    PasswordsTests();
    PermissionsTests();
    NewTabTests();
    EnginesTests();
    TabsTests();
    WebRulesTests();
    DlJobsTests();
    ExtdlTests();
    ExtlistTests();
    ExtscanTests();
    ExtpopupTests();
    ExtctlTests();
    SleepTests();
    ClearingTests();
    PerfPanelTests();
    ReactionsTests();
    ProxyconnTests();
    PwcaptureTests();
    PageEffectsTests();
    CtxMenuTests();
    UpdStateTests();
    UpdFetchTests();
    UpdaterTests();
    SessionTests();
    PopupsTests();
    UserRulesTests();
    ChromeStateTests();
    GeometryTests();
    SettingsPageTests();
    DockTests();
    JsonvalTests();
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
