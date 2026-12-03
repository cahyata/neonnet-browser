// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the userscript rules (usrules.h): the match patterns, the decision which script runs in
// which page, the metadata block, the label, the wrapper, the JSON the page reads, and the reader
// of the payload the page writes back. Run with: build.ps1 -Test
#include "usrules.h"
#include "test.h"
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace usrules;

// --- the match pattern helpers -----------------------------------------------------------------

struct Parts {
    bool ok = false;
    std::wstring scheme, host, path;
};

Parts Split(const wchar_t* url) {
    Parts p;
    p.ok = SplitHttpUrl(url, p.scheme, p.host, p.path);
    return p;
}

userscripts::Script With(std::vector<std::wstring> matches, std::vector<std::wstring> includes = {},
                         std::vector<std::wstring> excludes = {}) {
    userscripts::Script s;
    s.matches = std::move(matches);
    s.includes = std::move(includes);
    s.excludes = std::move(excludes);
    return s;
}

userscripts::Script Matching(const wchar_t* pattern) { return With({pattern}); }

// Named so argument-dependent lookup cannot confuse it with userscripts::MatchesUrl.
bool Runs(const userscripts::Script& s, const wchar_t* url) { return usrules::MatchesUrl(s, url); }

// --- the JSON helpers --------------------------------------------------------------------------

bool ReadString(const char* text, std::string& out, const char** after = nullptr) {
    const char* p = text;
    const char* end = text + std::strlen(text);
    const bool ok = ParseJsonStringAt(p, end, out);
    if (after) *after = p;
    return ok;
}

struct Payload {
    bool ok = false;
    long long id = 0;
    bool hasEnabled = false;
    bool enabled = true;
    bool hasCode = false;
    std::string code;
};

Payload Parse(const std::string& body) {
    Payload r;
    r.ok = ParseSavePayload(body, r.id, r.hasEnabled, r.enabled, r.hasCode, r.code);
    return r;
}

// --- WildcardMatch -----------------------------------------------------------------------------

void Wildcards() {
    CHECK(WildcardMatch(L"", L"", false));
    CHECK(!WildcardMatch(L"", L"a", false));
    CHECK(!WildcardMatch(L"a", L"", false));
    CHECK(WildcardMatch(L"*", L"", false));
    CHECK(WildcardMatch(L"*", L"anything at all", false));
    CHECK(WildcardMatch(L"**", L"x", false));
    CHECK(WildcardMatch(L"a*", L"a", false));
    CHECK(WildcardMatch(L"a*", L"abc", false));
    CHECK(WildcardMatch(L"*c", L"abc", false));
    CHECK(!WildcardMatch(L"*c", L"abd", false));
    CHECK(WildcardMatch(L"abc*", L"abc", false));
    CHECK(WildcardMatch(L"abc", L"abc", false));
    CHECK(!WildcardMatch(L"abc", L"abcd", false));
    CHECK(!WildcardMatch(L"abcd", L"abc", false));

    // Backtracking: a star that first matches too little has to give characters back.
    CHECK(WildcardMatch(L"a*a*b", L"aaab", false));
    CHECK(WildcardMatch(L"a*a*b", L"aXaYb", false));
    CHECK(!WildcardMatch(L"a*a*b", L"aXaY", false));
    CHECK(WildcardMatch(L"*ab*ab", L"abab", false));
    CHECK(WildcardMatch(L"a*a*a", L"aaaa", false));
    CHECK(!WildcardMatch(L"a*a*a", L"aa", false));

    // The case flag only changes the comparison, not the star.
    CHECK(WildcardMatch(L"ABC", L"abc", true));
    CHECK(!WildcardMatch(L"ABC", L"abc", false));
    CHECK(WildcardMatch(L"*.COM", L"www.example.com", true));
    CHECK(!WildcardMatch(L"*.COM", L"www.example.com", false));
}

// --- SplitHttpUrl ------------------------------------------------------------------------------

void SplittingAddresses() {
    Parts p = Split(L"https://example.com/a/b?x=1#y");
    CHECK(p.ok);
    CHECK(p.scheme == L"https");
    CHECK(p.host == L"example.com");
    CHECK(p.path == L"/a/b?x=1#y");

    p = Split(L"HTTP://EXAMPLE.COM/Path");
    CHECK(p.ok && p.scheme == L"http" && p.host == L"example.com" && p.path == L"/Path");

    // Userinfo is dropped: the host is what follows the last '@'.
    p = Split(L"https://user:pw@example.com/x");
    CHECK(p.ok && p.host == L"example.com" && p.path == L"/x");
    p = Split(L"https://evil.com@good.com/");
    CHECK(p.ok && p.host == L"good.com");
    p = Split(L"https://a@b@good.com/");
    CHECK(p.ok && p.host == L"good.com");

    // The port is dropped from the host, and it never reaches the path.
    p = Split(L"https://example.com:8080/x");
    CHECK(p.ok && p.host == L"example.com" && p.path == L"/x");
    p = Split(L"https://example.com:abc/");
    CHECK(p.ok && p.host == L"example.com");
    p = Split(L"https://:8080/");
    CHECK(!p.ok);   // an empty host

    // A bracketed IPv6 host is kept whole, without its port.
    p = Split(L"http://[::1]:8080/x");
    CHECK(p.ok && p.host == L"[::1]" && p.path == L"/x");
    p = Split(L"http://[::1]/");
    CHECK(p.ok && p.host == L"[::1]" && p.path == L"/");
    p = Split(L"http://[::1");
    CHECK(p.ok && p.host == L"[::1");

    // No path at all, or a query or fragment straight after the host: the path is "/".
    p = Split(L"https://example.com");
    CHECK(p.ok && p.path == L"/");
    p = Split(L"https://example.com?q=1");
    CHECK(p.ok && p.host == L"example.com" && p.path == L"/");
    p = Split(L"https://example.com#frag");
    CHECK(p.ok && p.path == L"/");

    // A trailing dot is part of the host.
    p = Split(L"https://example.com./x");
    CHECK(p.ok && p.host == L"example.com.");

    // Empty hosts and anything that is not http(s) are refused.
    CHECK(!Split(L"https://").ok);
    CHECK(!Split(L"https:///x").ok);
    CHECK(!Split(L"file:///C:/x.html").ok);
    CHECK(!Split(L"ftp://example.com/").ok);
    CHECK(!Split(L"javascript:alert(1)").ok);
    CHECK(!Split(L"data:text/html,x").ok);
    CHECK(!Split(L"chrome://settings/").ok);
    CHECK(!Split(L"example.com").ok);
}

// --- MatchPattern ------------------------------------------------------------------------------

void Patterns() {
    const std::wstring page = L"https://example.com/path?q=1";

    CHECK(MatchPattern(L"<all_urls>", page));
    CHECK(MatchPattern(L"*", page));
    CHECK(MatchPattern(L"  <all_urls>\t", page));   // trimmed
    CHECK(!MatchPattern(L"", page));
    CHECK(!MatchPattern(L"   ", page));
    CHECK(!MatchPattern(L"<all_urls!>", page));

    // <all_urls> and * are answered before the address is looked at.
    CHECK(MatchPattern(L"<all_urls>", L"javascript:alert(1)"));
    CHECK(MatchPattern(L"*", L"file:///C:/x.html"));
    CHECK(!MatchPattern(L"https://example.com/*", L"file:///C:/x.html"));

    CHECK(MatchPattern(L"*://example.com/*", L"http://example.com/"));
    CHECK(MatchPattern(L"*://example.com/*", L"https://example.com/"));
    CHECK(MatchPattern(L"*://example.com/*", L"https://EXAMPLE.COM/Anything"));
    CHECK(!MatchPattern(L"*://example.com/*", L"https://sub.example.com/"));

    CHECK(MatchPattern(L"https://*.example.com/*", L"https://example.com/"));
    CHECK(MatchPattern(L"https://*.example.com/*", L"https://a.b.example.com/x"));
    CHECK(!MatchPattern(L"https://*.example.com/*", L"https://evilexample.com/"));
    CHECK(!MatchPattern(L"https://*.example.com/*", L"https://example.com.evil.com/"));
    CHECK(!MatchPattern(L"https://*.example.com/*", L"http://example.com/"));

    CHECK(MatchPattern(L"https://*/*", L"https://anything.at/all/"));
    CHECK(MatchPattern(L"https://*", L"https://anything.at/all/"));
    CHECK(MatchPattern(L"https://ex*.com/*", L"https://example.com/"));
    CHECK(MatchPattern(L"https://*example*/*", L"https://a.example.com/"));
    CHECK(!MatchPattern(L"https://*example*/*", L"https://a.sample.com/"));

    // A port in the pattern is ignored, because a host never keeps one.
    CHECK(MatchPattern(L"https://example.com:9999/*", L"https://example.com/"));
    CHECK(MatchPattern(L"https://example.com:9999/*", L"https://example.com:8080/"));
    CHECK(MatchPattern(L"http://*:8080/*", L"http://example.com:1/"));

    // A bracketed IPv6 pattern keeps its text as it is, so its port is not stripped.
    CHECK(MatchPattern(L"http://[::1]/*", L"http://[::1]:8080/x"));
    CHECK(!MatchPattern(L"http://[::1]:8080/*", L"http://[::1]:8080/x"));

    // No scheme: a case-insensitive wildcard on the whole address.
    CHECK(!MatchPattern(L"example.com", page));
    CHECK(MatchPattern(L"*example.com*", page));
    CHECK(MatchPattern(L"*.example.com/*", L"https://a.example.com/x"));
    CHECK(MatchPattern(L"HTTP*://EXAMPLE.COM/*", page));
    CHECK(MatchPattern(L"ht*s://example.com/*", page));

    // The path is case-sensitive, the host and the scheme are not.
    CHECK(MatchPattern(L"https://example.com/Path", L"https://example.com/Path"));
    CHECK(!MatchPattern(L"https://example.com/Path", L"https://example.com/path"));
    CHECK(MatchPattern(L"HTTPS://EXAMPLE.COM/Path", L"https://example.com/Path"));

    // A pattern with no path matches every path, "/" included.
    CHECK(MatchPattern(L"https://example.com", L"https://example.com/"));
    CHECK(MatchPattern(L"https://example.com", L"https://example.com/deep/path"));

    // The query and fragment are part of the path.
    CHECK(MatchPattern(L"https://example.com/path?q=1", page));
    CHECK(!MatchPattern(L"https://example.com/path", page));
    CHECK(MatchPattern(L"https://example.com/path*", page));
    CHECK(MatchPattern(L"https://example.com/*/path", L"https://example.com/a/path"));

    // A trailing dot is a real character of the host.
    CHECK(MatchPattern(L"https://example.com./*", L"https://example.com./x"));
    CHECK(MatchPattern(L"https://*.example.com./*", L"https://a.example.com./x"));

    CHECK(!MatchPattern(L"https:///x", page));   // an empty pattern host
    CHECK(!MatchPattern(L"https://", page));
    CHECK(!MatchPattern(L"ftp://example.com/*", L"ftp://example.com/x"));
}

// --- MatchesUrl --------------------------------------------------------------------------------

void WhatRunsWhere() {
    const userscripts::Script none;
    CHECK(!Runs(none, L"https://example.com/"));
    CHECK(!Runs(none, L"http://example.com/"));

    // A match or an include runs the script; an exclude beats both.
    CHECK(Runs(Matching(L"<all_urls>"), L"https://example.com/"));
    CHECK(Runs(With({}, {L"https://example.com/*"}), L"https://example.com/"));
    CHECK(Runs(With({L"https://a.com/*"}, {L"https://b.com/*"}), L"https://b.com/x"));
    CHECK(!Runs(With({L"https://a.com/*"}, {L"https://b.com/*"}), L"https://c.com/x"));
    CHECK(!Runs(With({L"<all_urls>"}, {}, {L"https://example.com/*"}), L"https://example.com/"));
    CHECK(Runs(With({L"<all_urls>"}, {}, {L"https://example.com/*"}), L"https://other.com/"));
    CHECK(!Runs(With({}, {L"<all_urls>"}, {L"<all_urls>"}), L"https://example.com/"));
    CHECK(!Runs(With({}, {}, {L"<all_urls>"}), L"https://example.com/"));

    // Only http and https pages are considered.
    CHECK(!Runs(Matching(L"<all_urls>"), L"javascript:alert(1)"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"data:text/html,x"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"file:///C:/x.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"chrome://settings/"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"neonnet://history"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"httpx://example.com/"));
    CHECK(Runs(Matching(L"<all_urls>"), L"HTTPS://EXAMPLE.COM/"));

    // NeonNet's own privileged pages never run a script, whatever the pattern says.
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://neonnet.ui/history.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://chrome.neonnet.ui/chrome.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"HTTPS://NEONNET.UI/HISTORY.HTML"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://CHROME.NEONNET.UI/chrome.html"));
    // the rule is on the host, not on the start of the text: any scheme, port, trailing dot,
    // missing slash or `user@`, and any host under neonnet.ui
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://neonnet.ui"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://chrome.neonnet.ui"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"http://neonnet.ui/history.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://neonnet.ui:443/history.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://neonnet.ui./history.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://neonnet.ui?x=1"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://evil.com@neonnet.ui/history.html"));
    CHECK(!Runs(Matching(L"<all_urls>"), L"https://other.neonnet.ui/x"));
    // a site that only looks like it still runs
    CHECK(Runs(Matching(L"<all_urls>"), L"https://neonnet.ui.evil.com/"));
    CHECK(Runs(Matching(L"<all_urls>"), L"https://xneonnet.ui/"));
    CHECK(Runs(Matching(L"<all_urls>"), L"https://neonnet.uix/"));
    CHECK(Runs(Matching(L"<all_urls>"), L"https://neonnet.ui@evil.com/"));
    CHECK(Runs(Matching(L"<all_urls>"), L"https://evil.com/?https://neonnet.ui/"));
}

// --- ParseMeta ---------------------------------------------------------------------------------

void MetadataBlocks() {
    const std::string full =
        "// ==UserScript==\n"
        "// @name Test Script\n"
        "// @namespace https://ns.example/\n"
        "// @version 1.2.3\n"
        "// @author Someone\n"
        "// @description Does a thing\n"
        "// @run-at document-start\n"
        "// @match https://a.example/*\n"
        "// @match *://b.example/*\n"
        "// @include https://c.example/*\n"
        "// @exclude https://d.example/*\n"
        "// @grant GM_setValue\n"
        "// @grant GM_getValue\n"
        "// ==/UserScript==\n"
        "console.log('x');\n";
    userscripts::Script s = ParseMeta(full);
    CHECK(s.name == L"Test Script");
    CHECK(s.namespaceUri == L"https://ns.example/");
    CHECK(s.version == L"1.2.3");
    CHECK(s.author == L"Someone");
    CHECK(s.description == L"Does a thing");
    CHECK(s.runAt == userscripts::RUN_START);
    CHECK(s.matches.size() == 2);
    CHECK(s.matches.size() == 2 && s.matches[0] == L"https://a.example/*" && s.matches[1] == L"*://b.example/*");
    CHECK(s.includes.size() == 1 && s.includes[0] == L"https://c.example/*");
    CHECK(s.excludes.size() == 1 && s.excludes[0] == L"https://d.example/*");
    CHECK(s.grants.size() == 2 && s.grants[0] == L"GM_setValue" && s.grants[1] == L"GM_getValue");

    // Without a block, and without a name: the defaults.
    s = ParseMeta("console.log('x');\n");
    CHECK(s.name == L"Untitled script");
    CHECK(s.runAt == userscripts::RUN_END);
    CHECK(s.matches.empty() && s.includes.empty() && s.excludes.empty() && s.grants.empty());
    s = ParseMeta("// ==UserScript==\n// @version 9\n// ==/UserScript==\n");
    CHECK(s.name == L"Untitled script");
    CHECK(s.version == L"9");

    // The key's case does not matter; the value keeps its case.
    s = ParseMeta("// ==UserScript==\n// @NAME Mixed Case\n// @RUN-AT Document-Idle\n// ==/UserScript==\n");
    CHECK(s.name == L"Mixed Case");
    CHECK(s.runAt == userscripts::RUN_IDLE);

    // run-at: the three names, in any case; anything else is document-end.
    struct RunAtCase { const char* value; userscripts::RunAt runAt; };
    const RunAtCase runAts[] = {
        {"document-start", userscripts::RUN_START}, {"document-idle", userscripts::RUN_IDLE},
        {"document-end", userscripts::RUN_END},     {"Document-Start", userscripts::RUN_START},
        {"document-bogus", userscripts::RUN_END},   {"", userscripts::RUN_END},
    };
    for (const RunAtCase& c : runAts) {
        s = ParseMeta("// ==UserScript==\n// @run-at " + std::string(c.value) + "\n// ==/UserScript==\n");
        CHECK(s.runAt == c.runAt);
    }

    // A tab separates key and value as well as a space does.
    s = ParseMeta("// ==UserScript==\n//\t@name\tTabbed\t\n//\t@match\thttps://a.example/*\n// ==/UserScript==\n");
    CHECK(s.name == L"Tabbed");
    CHECK(s.matches.size() == 1 && s.matches[0] == L"https://a.example/*");

    // An empty value never clears a name; the last non-empty one wins.
    s = ParseMeta("// ==UserScript==\n// @name \n// @name First\n// @name Second\n// ==/UserScript==\n");
    CHECK(s.name == L"Second");
    s = ParseMeta("// ==UserScript==\n// @name    \n// ==/UserScript==\n");
    CHECK(s.name == L"Untitled script");

    // Empty match/include/exclude/grant lines are not kept.
    s = ParseMeta("// ==UserScript==\n// @match \n// @include\t\n// @exclude\n// @grant  \n// ==/UserScript==\n");
    CHECK(s.matches.empty() && s.includes.empty() && s.excludes.empty() && s.grants.empty());

    // Values are trimmed at both ends, inner spaces are kept.
    s = ParseMeta("// ==UserScript==\n// @description   two  words   \n// ==/UserScript==\n");
    CHECK(s.description == L"two  words");

    // Lines in the block that are not `// @` are skipped, and the block continues.
    s = ParseMeta("// ==UserScript==\n"
                  "// a plain comment\n"
                  "@name Not a comment\n"
                  "code();\n"
                  "// @name Kept\n"
                  "// ==/UserScript==\n");
    CHECK(s.name == L"Kept");

    // CRLF line endings: the \r of every line is trimmed.
    s = ParseMeta("// ==UserScript==\r\n// @name CRLF\r\n// @match https://a.example/*\r\n// ==/UserScript==\r\n");
    CHECK(s.name == L"CRLF");
    CHECK(s.matches.size() == 1 && s.matches[0] == L"https://a.example/*");

    // a UTF-8 BOM in front of the block is skipped, as Notepad writes one
    s = ParseMeta("\xEF\xBB\xBF// ==UserScript==\n// @name With BOM\n// @match https://a.example/*\n// ==/UserScript==\n");
    CHECK(s.name == L"With BOM");
    CHECK(s.matches.size() == 1 && s.matches[0] == L"https://a.example/*");
    // only at the very start: one further in does not open a block
    s = ParseMeta("// x\n\xEF\xBB\xBF// ==UserScript==\n// @name Late\n// ==/UserScript==\n");
    CHECK(s.name == L"Untitled script");

    // An unterminated block is read to the end of the file.
    s = ParseMeta("// ==UserScript==\n// @name Unterminated\n// @match https://a.example/*\n");
    CHECK(s.name == L"Unterminated");
    CHECK(s.matches.size() == 1);

    // current behaviour: the reader does not care that code came first; a block after the code is
    // still the metadata block.
    s = ParseMeta("var x = 1;\n// ==UserScript==\n// @name Late\n// ==/UserScript==\n");
    CHECK(s.name == L"Late");

    // A second block after the closing marker is ignored.
    s = ParseMeta("// ==UserScript==\n// @name First\n// ==/UserScript==\n"
                  "// ==UserScript==\n// @name Second\n// ==/UserScript==\n");
    CHECK(s.name == L"First");

    // A header with leading spaces is still the header (the line is trimmed first).
    s = ParseMeta("   // ==UserScript==\n   // @name Indented\n   // ==/UserScript==\n");
    CHECK(s.name == L"Indented");
    // ... but `//==UserScript==` without the spaces is not.
    s = ParseMeta("//==UserScript==\n// @name Missed\n// ==/UserScript==\n");
    CHECK(s.name == L"Untitled script");

    // Unknown keys, `// @` alone and an empty key are skipped.
    s = ParseMeta("// ==UserScript==\n// @unknown x\n// @\n// @ name\n// @name Real\n// ==/UserScript==\n");
    CHECK(s.name == L"Real");
}

// --- SanitizeLabelUtf8 -------------------------------------------------------------------------

void Labels() {
    CHECK(SanitizeLabelUtf8(L"My Script") == "My_Script");
    CHECK(SanitizeLabelUtf8(L"") == "script");
    CHECK(SanitizeLabelUtf8(L"   ") == "script");
    CHECK(SanitizeLabelUtf8(L"a/b\\c.d:e") == "abcde");
    CHECK(SanitizeLabelUtf8(L"a\tb\nc") == "abc");
    CHECK(SanitizeLabelUtf8(L"---___") == "---___");
    CHECK(SanitizeLabelUtf8(L"a  b") == "a_b");
    CHECK(SanitizeLabelUtf8(L"a_ b") == "a_b");
    CHECK(SanitizeLabelUtf8(L" a") == "a");
    CHECK(SanitizeLabelUtf8(L"a ") == "a_");
    CHECK(SanitizeLabelUtf8(L"a -b") == "a_-b");
    // Non-ASCII bytes are not letters to isalnum() in the C locale, so they are dropped.
    CHECK(SanitizeLabelUtf8(L"caf\x00e9") == "caf");
    CHECK(SanitizeLabelUtf8(L"\x65e5\x672c\x8a9e") == "script");
    // At most 48 kept bytes.
    CHECK(SanitizeLabelUtf8(std::wstring(48, L'a')).size() == 48);
    CHECK(SanitizeLabelUtf8(std::wstring(49, L'a')) == std::string(48, 'a'));
}

// --- WrapScript --------------------------------------------------------------------------------

void Wrappers() {
    userscripts::Script s;
    s.id = 7;
    s.name = L"N \"quoted\"";
    s.version = L"1.0";
    s.description = L"d";
    s.namespaceUri = L"ns";
    s.author = L"me";
    s.code = "console.log('hi');";

    const std::string js = WrapScript(s, L"1.2.3");
    CHECK(js.rfind("(function(){\n", 0) == 0);
    CHECK(js.size() >= 6 && js.compare(js.size() - 6, 6, "})();\n") == 0);
    CHECK(js.find("var key = 7;") != std::string::npos);
    CHECK(js.find("console.log('hi');") != std::string::npos);
    CHECK(js.find("var unsafeWindow = w;") != std::string::npos);
    CHECK(js.find("w.__nnUs") != std::string::npos);
    CHECK(js.find("var __pfx = '__nn_gm_' + key + '_';") != std::string::npos);
    CHECK(js.find("function GM_addStyle(css)") != std::string::npos);
    CHECK(js.find("function GM_getValue(k, def)") != std::string::npos);
    CHECK(js.find("openInTab: GM_openInTab") != std::string::npos);
    CHECK(js.find("name: \"N \\\"quoted\\\"\"") != std::string::npos);
    CHECK(js.find("version: \"1.2.3\" }") != std::string::npos);
    CHECK(js.find("scriptHandler: 'NeonNet'") != std::string::npos);
    // The script's own version and the browser's are separate fields.
    CHECK(js.find("script: { name: \"N \\\"quoted\\\"\", version: \"1.0\"") != std::string::npos);

    // No app version: an empty JSON string.
    CHECK(WrapScript(s, nullptr).find("version: \"\" }") != std::string::npos);
    CHECK(WrapScript(s, L"").find("version: \"\" }") != std::string::npos);

    // The code is inserted as it is: backticks, a block comment and an HTML end tag are not special
    // to the wrapper.
    s.code = "var t = `x ${1}`; /* c */ var h = '</script>';";
    const std::string verbatim = WrapScript(s, L"1");
    CHECK(verbatim.find(s.code) != std::string::npos);
    CHECK(verbatim.find("var h = '</script>';") != std::string::npos);
    CHECK(verbatim.find("/* c */") != std::string::npos);

    // A name keeps '<' (this is JSON for ExecuteJavaScript, not HTML).
    s.name = L"a<b";
    CHECK(WrapScript(s, L"1").find("name: \"a<b\"") != std::string::npos);
    // A real newline in a name becomes an escape.
    s.name = L"a\nb";
    CHECK(WrapScript(s, L"1").find("name: \"a\\nb\"") != std::string::npos);

    // When it runs: start and end run at once, idle in a timeout.
    s.runAt = userscripts::RUN_END;
    CHECK(WrapScript(s, L"1").find("  __run();\n") != std::string::npos);
    s.runAt = userscripts::RUN_START;
    CHECK(WrapScript(s, L"1").find("  __run();\n") != std::string::npos);
    s.runAt = userscripts::RUN_IDLE;
    const std::string idle = WrapScript(s, L"1");
    CHECK(idle.find("  setTimeout(__run, 0);\n") != std::string::npos);
    CHECK(idle.find("  __run();\n") == std::string::npos);
}

// --- ScriptToJson ------------------------------------------------------------------------------

void ScriptJson() {
    const userscripts::Script s;
    CHECK(ScriptToJson(s) ==
          "{\"id\":0,\"enabled\":true,\"name\":\"Untitled script\",\"namespace\":\"\",\"version\":\"\","
          "\"author\":\"\",\"description\":\"\",\"runAt\":\"document-end\",\"matches\":[],\"includes\":[],"
          "\"excludes\":[],\"grants\":[],\"code\":\"\"}");

    userscripts::Script f;
    f.id = -3;
    f.enabled = false;
    f.name = L"a\"b\\c\nd";
    f.namespaceUri = L"ns";
    f.version = L"1";
    f.author = L"me";
    f.description = L"d";
    f.runAt = userscripts::RUN_START;
    f.matches = {L"https://a/*", L"*://b/*"};
    f.includes = {L"i"};
    f.excludes = {L"e"};
    f.grants = {L"g1", L"g2"};
    f.code = "alert(1);\n";
    CHECK(ScriptToJson(f) ==
          "{\"id\":-3,\"enabled\":false,\"name\":\"a\\\"b\\\\c\\nd\",\"namespace\":\"ns\",\"version\":\"1\","
          "\"author\":\"me\",\"description\":\"d\",\"runAt\":\"document-start\",\"matches\":"
          "[\"https://a/*\",\"*://b/*\"],\"includes\":[\"i\"],\"excludes\":[\"e\"],\"grants\":[\"g1\",\"g2\"],"
          "\"code\":\"alert(1);\\n\"}");

    f.runAt = userscripts::RUN_IDLE;
    CHECK(ScriptToJson(f).find("\"runAt\":\"document-idle\"") != std::string::npos);

    // The escaping is the userscript one: named \b and \f, and '<' stays as it is.
    userscripts::Script e;
    e.name = L"\b\f<";
    CHECK(ScriptToJson(e).find("\"name\":\"\\b\\f<\"") != std::string::npos);
}

// --- the JSON reader and ParseSavePayload ------------------------------------------------------

void JsonStrings() {
    std::string out;
    const char* after = nullptr;
    CHECK(ReadString("\"abc\"", out) && out == "abc");
    CHECK(ReadString("\"\"", out) && out.empty());
    CHECK(ReadString("\"a\\\"b\\\\c\\/d\"", out) && out == "a\"b\\c/d");
    CHECK(ReadString("\"\\b\\f\\n\\r\\t\"", out));
    CHECK(out.size() == 5 && out[0] == '\b' && out[1] == '\f' && out[2] == '\n' && out[3] == '\r' && out[4] == '\t');
    CHECK(ReadString("\"\\u0041\"", out) && out == "A");
    CHECK(ReadString("\"\\u00e9\"", out) && out == std::string("\xC3\xA9"));
    CHECK(ReadString("\"\\u20AC\"", out) && out == std::string("\xE2\x82\xAC"));
    CHECK(ReadString("\"\\uD83D\\uDE00\"", out) && out == std::string("\xF0\x9F\x98\x80"));
    // current behaviour: a lone surrogate is encoded as its own three-byte sequence (CESU-8),
    // which is not valid UTF-8.
    CHECK(ReadString("\"\\uD83D\"", out) && out == std::string("\xED\xA0\xBD"));
    CHECK(ReadString("\"\\uDE00\"", out) && out == std::string("\xED\xB8\x80"));
    // current behaviour: an escape it does not know drops the backslash.
    CHECK(ReadString("\"x\\qy\"", out) && out == "xqy");
    // current behaviour: a raw control character is accepted as it is.
    CHECK(ReadString("\"a\nb\"", out) && out == "a\nb");

    CHECK(ReadString("\"a\"x", out, &after) && *after == 'x');
    CHECK(ReadString("\"a\"", out, &after) && *after == '\0');

    CHECK(!ReadString("\"abc", out));       // unterminated
    CHECK(!ReadString("\"\\u12G4\"", out));  // bad hex
    CHECK(!ReadString("\"\\u12\"", out));    // too short
    CHECK(!ReadString("\"\\", out));         // a backslash at the end
    CHECK(!ReadString("abc", out));          // not a string
}

void JsonSkipping() {
    const char* p = "  {\"a\":[1,{\"b\":\"}\"}],\"c\":2}";
    const char* end = p + std::strlen(p);
    CHECK(SkipJsonValue(p, end) && p == end);

    p = "[1,[2,[3]]]";
    end = p + std::strlen(p);
    CHECK(SkipJsonValue(p, end) && p == end);

    p = "\"a,b}\"";
    end = p + std::strlen(p);
    CHECK(SkipJsonValue(p, end) && p == end);

    p = "true";
    end = p + std::strlen(p);
    CHECK(SkipJsonValue(p, end) && p == end);

    p = "{\"a\":1";
    end = p + std::strlen(p);
    CHECK(!SkipJsonValue(p, end));

    p = "";
    end = p;
    CHECK(!SkipJsonValue(p, end));

    const char* ws = " \t\r\nx";
    CHECK(*SkipWs(ws, ws + 5) == 'x');
    const char* onlyWs = " \t";
    CHECK(SkipWs(onlyWs, onlyWs + 2) == onlyWs + 2);
}

void SavePayloads() {
    Payload r = Parse("{\"id\":5,\"enabled\":false,\"code\":\"alert(1)\"}");
    CHECK(r.ok);
    CHECK(r.id == 5);
    CHECK(r.hasEnabled && !r.enabled);
    CHECK(r.hasCode && r.code == "alert(1)");

    // Missing fields keep their defaults: enabled yes, no code.
    r = Parse("{\"id\":7}");
    CHECK(r.ok && r.id == 7);
    CHECK(!r.hasEnabled && r.enabled);
    CHECK(!r.hasCode && r.code.empty());

    CHECK(Parse("{}").ok);
    CHECK(Parse(" { \"id\" : 12 , \"code\" : \"x\" } ").ok);
    CHECK(Parse("\t\n{\r\n\"id\":\t1,\n\"code\"\r:\"x\"}").id == 1);
    CHECK(Parse("{\"id\":-5}").id == -5);
    CHECK(Parse("{\"id\":0}").id == 0);
    CHECK(Parse("{\"id\":9223372036854775807}").id == 9223372036854775807LL);
    // current behaviour: an overflowing number saturates instead of failing.
    CHECK(Parse("{\"id\":99999999999999999999}").id == 9223372036854775807LL);

    // current behaviour: a lone minus sign is accepted as 0.
    r = Parse("{\"id\":-}");
    CHECK(r.ok && r.id == 0);

    // Enabled in every spelling the reader knows, and missing.
    CHECK(Parse("{\"enabled\":true}").hasEnabled && Parse("{\"enabled\":true}").enabled);
    CHECK(Parse("{\"enabled\":false}").hasEnabled && !Parse("{\"enabled\":false}").enabled);
    CHECK(!Parse("{\"enabled\":True}").ok);
    CHECK(!Parse("{\"enabled\":1}").ok);
    CHECK(!Parse("{\"enabled\":truex}").ok);
    CHECK(!Parse("{\"enabled\":\"true\"}").ok);

    // The code string goes through the reader's escapes.
    r = Parse("{\"code\":\"\\u00e9\\uD83D\\uDE00\"}");
    CHECK(r.ok && r.hasCode && r.code == std::string("\xC3\xA9\xF0\x9F\x98\x80"));
    r = Parse("{\"code\":\"a\\\"b\\\\c\"}");
    CHECK(r.ok && r.code == "a\"b\\c");
    r = Parse("{\"code\":\"\"}");
    CHECK(r.ok && r.hasCode && r.code.empty());
    r = Parse("{\"code\":\"a\\u0000b\"}");
    CHECK(r.ok && r.hasCode && r.code.size() == 3 && r.code[1] == '\0');

    // Unknown keys are skipped, however they are nested.
    r = Parse("{\"meta\":{\"tags\":[\"a\",\"b\"],\"deep\":{\"x\":1}},\"code\":\"k\"}");
    CHECK(r.ok && r.code == "k");
    r = Parse("{\"u\":\"a\\\"}b\",\"code\":\"k\"}");
    CHECK(r.ok && r.code == "k");
    r = Parse("{\"u\":true,\"code\":\"k\"}");
    CHECK(r.ok && r.code == "k");
    CHECK(Parse("{\"u\":[1,{\"a\":\"}\"}],\"id\":3}").id == 3);

    // current behaviour: a key written with escapes is the same key.
    CHECK(Parse("{\"\\u0069d\":3}").id == 3);

    // Keys are case-sensitive, so "ID" is just an unknown key.
    r = Parse("{\"ID\":3,\"code\":\"x\"}");
    CHECK(r.ok && r.id == 0 && r.code == "x");

    // Duplicate keys: the last one wins.
    CHECK(Parse("{\"id\":1,\"id\":2}").id == 2);
    CHECK(Parse("{\"code\":\"a\",\"code\":\"b\"}").code == "b");
    CHECK(!Parse("{\"enabled\":true,\"enabled\":false}").enabled);

    // Leniency the payload reader has: a trailing comma, and anything after the object, are
    // ignored; so is a root object followed by more text.
    CHECK(Parse("{\"id\":1,}").ok);
    CHECK(Parse("{\"code\":\"x\",}").ok);
    CHECK(Parse("{\"id\":1}garbage").ok);
    CHECK(Parse("{\"id\":1}{}").ok);

    // Truncated input and wrong types are refused.
    CHECK(!Parse("").ok);
    CHECK(!Parse("   ").ok);
    CHECK(!Parse("{").ok);
    CHECK(!Parse("{\"id\":1").ok);
    CHECK(!Parse("{\"id\":").ok);
    CHECK(!Parse("{\"id\":1,").ok);
    CHECK(!Parse("{\"code\":\"x\"").ok);
    CHECK(!Parse("{\"code\":\"x").ok);
    CHECK(!Parse("{\"id\":\"1\"}").ok);
    CHECK(!Parse("{\"id\":true}").ok);
    CHECK(!Parse("{\"id\":1x}").ok);
    CHECK(!Parse("{\"id\":1.5}").ok);
    CHECK(!Parse("{\"id\":0x10}").ok);
    CHECK(!Parse("{\"id\":+5}").ok);
    CHECK(!Parse("{\"code\":5}").ok);
    CHECK(!Parse("[]").ok);
    CHECK(!Parse("\"x\"").ok);
    CHECK(!Parse("null").ok);
}

}  // namespace

void UserRulesTests() {
    Wildcards();
    SplittingAddresses();
    Patterns();
    WhatRunsWhere();
    MetadataBlocks();
    Labels();
    Wrappers();
    ScriptJson();
    JsonStrings();
    JsonSkipping();
    SavePayloads();
}
