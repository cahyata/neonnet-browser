// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the settings page's JSON (settingspage.h): the exact text of a default view and of one
// that uses every field, and the escaping. Run with: build.ps1 -Test
#include "settingspage.h"
#include "test.h"
#include <cctype>
#include <cstring>
#include <functional>
#include <string>

namespace {

using namespace settingspage;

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
       "{\"searchUrl\":\"\",\"search\":\"\",\"engines\":[],"
       "\"incognito\":false,\"installed\":false,\"updState\":\"idle\",\"updPercent\":0,"
       "\"updVersion\":\"\",\"updResult\":\"\",\"updError\":\"\","
       "\"defaultBrowser\":false,\"strippedCount\":0,\"passwordCount\":0,\"blocked\":0,"
       "\"scriptTotal\":0,\"scriptEnabled\":0,\"extTotal\":0,\"extEnabled\":0,\"downloadDir\":\"\","
       "\"dohProviders\":["
       "{\"id\":\"cloudflare\",\"name\":\"Cloudflare (1.1.1.1)\",\"tmpl\":\"https://cloudflare-dns.com/dns-query\"},"
       "{\"id\":\"google\",\"name\":\"Google (8.8.8.8)\",\"tmpl\":\"https://dns.google/dns-query\"},"
       "{\"id\":\"quad9\",\"name\":\"Quad9 (Security)\",\"tmpl\":\"https://dns.quad9.net/dns-query\"},"
       "{\"id\":\"adguard\",\"name\":\"AdGuard DNS (Ad-blocking)\",\"tmpl\":\"https://dns.adguard-dns.com/dns-query\"},"
       "{\"id\":\"opendns\",\"name\":\"Cisco OpenDNS\",\"tmpl\":\"https://doh.opendns.com/dns-query\"},"
       "{\"id\":\"custom\",\"name\":\"Custom URL\",\"tmpl\":\"\"}"
       "],\"accentPresets\":["
       "{\"id\":\"synthwave\",\"name\":\"Synthwave (Default)\",\"pink\":\"#ff2e97\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"cybergreen\",\"name\":\"Cyber Matrix\",\"pink\":\"#a6ff1f\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"plasma\",\"name\":\"Electric Cyan\",\"pink\":\"#00e5ff\",\"cyan\":\"#b967ff\"},"
       "{\"id\":\"amber\",\"name\":\"Solar Amber\",\"pink\":\"#ff9a3c\",\"cyan\":\"#3db8ff\"},"
       "{\"id\":\"crimson\",\"name\":\"Crimson Edge\",\"pink\":\"#ff5a1f\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"ultraviolet\",\"name\":\"Ultraviolet\",\"pink\":\"#c74cff\",\"cyan\":\"#00e5ff\"}"
       "],\"adsExempt\":[],\"trackersExempt\":[],\"cookie3pExempt\":[],\"darkExempt\":[],"
       "\"version\":\"\",\"chromium\":\"\"}");
}

// --- every field, in its order ------------------------------------------------------------------

void EveryField() {
    View v;
    v.searchUrl = L"https://s.example/?q=";
    v.searchId = L"ddg";
    v.enginesJson = "[{\"id\":\"ddg\"}]";
    v.chromium = L"120.0.6099.71";
    v.scriptTotal = 7;
    v.scriptEnabled = 5;
    v.extTotal = 3;
    v.extEnabled = 2;
    v.upd.state = updstate::State::Downloading;
    v.upd.percent = 42;
    v.upd.version = L"9.9.9";
    v.upd.result = updstate::Result::Failed;
    v.upd.error = L"timeout";
    v.incognito = v.installed = v.defaultBrowser = true;
    v.strippedCount = 3;
    v.passwordCount = 4;
    v.blockedCount = 5;
    v.downloadDir = L"C:\\Downloads";
    v.settingsFragment = "\"theme\":\"neon\",\"nightMode\":true";
    v.adsExempt = { L"a.example", L"b.example" };
    v.trackersExempt = { L"t.example" };
    v.cookie3pExempt = { L"c.example" };
    v.darkExempt = { L"d.example" };
    v.version = L"1.11.2";
    Is(Build(v),
       "{\"searchUrl\":\"https://s.example/?q=\",\"search\":\"ddg\",\"engines\":[{\"id\":\"ddg\"}],"
       "\"incognito\":true,\"installed\":true,\"updState\":\"downloading\",\"updPercent\":42,"
       "\"updVersion\":\"9.9.9\",\"updResult\":\"failed\",\"updError\":\"timeout\","
       "\"defaultBrowser\":true,\"strippedCount\":3,\"passwordCount\":4,\"blocked\":5,"
       "\"scriptTotal\":7,\"scriptEnabled\":5,\"extTotal\":3,\"extEnabled\":2,\"downloadDir\":\"C:\\\\Downloads\","
       "\"theme\":\"neon\",\"nightMode\":true,"
       "\"dohProviders\":["
       "{\"id\":\"cloudflare\",\"name\":\"Cloudflare (1.1.1.1)\",\"tmpl\":\"https://cloudflare-dns.com/dns-query\"},"
       "{\"id\":\"google\",\"name\":\"Google (8.8.8.8)\",\"tmpl\":\"https://dns.google/dns-query\"},"
       "{\"id\":\"quad9\",\"name\":\"Quad9 (Security)\",\"tmpl\":\"https://dns.quad9.net/dns-query\"},"
       "{\"id\":\"adguard\",\"name\":\"AdGuard DNS (Ad-blocking)\",\"tmpl\":\"https://dns.adguard-dns.com/dns-query\"},"
       "{\"id\":\"opendns\",\"name\":\"Cisco OpenDNS\",\"tmpl\":\"https://doh.opendns.com/dns-query\"},"
       "{\"id\":\"custom\",\"name\":\"Custom URL\",\"tmpl\":\"\"}"
       "],\"accentPresets\":["
       "{\"id\":\"synthwave\",\"name\":\"Synthwave (Default)\",\"pink\":\"#ff2e97\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"cybergreen\",\"name\":\"Cyber Matrix\",\"pink\":\"#a6ff1f\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"plasma\",\"name\":\"Electric Cyan\",\"pink\":\"#00e5ff\",\"cyan\":\"#b967ff\"},"
       "{\"id\":\"amber\",\"name\":\"Solar Amber\",\"pink\":\"#ff9a3c\",\"cyan\":\"#3db8ff\"},"
       "{\"id\":\"crimson\",\"name\":\"Crimson Edge\",\"pink\":\"#ff5a1f\",\"cyan\":\"#00e5ff\"},"
       "{\"id\":\"ultraviolet\",\"name\":\"Ultraviolet\",\"pink\":\"#c74cff\",\"cyan\":\"#00e5ff\"}"
       "],\"adsExempt\":[\"a.example\",\"b.example\"],\"trackersExempt\":[\"t.example\"],"
       "\"cookie3pExempt\":[\"c.example\"],\"darkExempt\":[\"d.example\"],"
       "\"version\":\"1.11.2\",\"chromium\":\"120.0.6099.71\"}");
}

// --- escaping -----------------------------------------------------------------------------------

void Escaping() {
    View v;
    v.downloadDir = L"C:\\a<b\"c";
    v.upd.error = L"e<f\"g\\h";
    const std::string out = Build(v);
    CHECK(Has(out, "\"downloadDir\":\"C:\\\\a\\u003cb\\\"c\","));
    CHECK(Has(out, "\"updError\":\"e\\u003cf\\\"g\\\\h\","));
    CHECK(!Has(out, "<"));   // JsonUtf8() escapes '<', so no raw one is left
}

// --- the text is one object ---------------------------------------------------------------------

void OutputIsJson() {
    CHECK(ValidJson(Build(View{})));
    View v;
    v.searchUrl = L"https://s.example/?q=\"x\"";
    v.enginesJson = "[{\"id\":\"ddg\"}]";
    v.upd.error = L"a<b";
    v.settingsFragment = "\"theme\":\"neon\"";
    v.adsExempt = { L"a.example" };
    v.version = L"1.11.2";
    CHECK(ValidJson(Build(v)));
}

}  // namespace

void SettingsPageTests() {
    DefaultText();
    EveryField();
    Escaping();
    OutputIsJson();
}
