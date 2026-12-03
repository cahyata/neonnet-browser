// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The userscript rules: which script runs in which page, what its metadata block says, the JSON
// the extensions page reads and writes, and the wrapper the script is run inside.
//
// `MatchesUrl()` is the decision. Only `http://` and `https://` pages are considered at all, a
// script never runs on NeonNet's own privileged pages, and an `@exclude` beats both an `@match`
// and an `@include`. `MatchPattern()` is the Chrome match-pattern syntax those three lists use, and
// `WildcardMatch()` is the `*` under it. `ParseMeta()` reads the `// ==UserScript==` block out of a
// saved file. `SanitizeLabelUtf8()` makes the label DevTools shows, `WrapScript()` the `(function
// (){ ... })()` that carries the GM_* helpers around the user's code, and `ScriptToJson()` the
// entry `ListJson()` returns.
//
// The JSON reader at the end never throws: it reads the flat `{"id":…,"enabled":…,"code":"…"}`
// payload `SaveFromJson()` gets and skips every other key, however deeply nested. It accepts more
// than strict JSON does (see the tests), because the payload comes from NeonNet's own page.
//
// Nothing here touches a file, a lock, a resource, CEF or a window: `userscripts.cpp` keeps the
// scripts on disk behind its lock and calls in here for every rule, so the rules are tested on
// their own in `tests/usrules_test.cpp`.
#pragma once
#include "userscripts.h"

#include <string>

namespace usrules {

// `*` matches any run of characters, including none. Case-insensitive when asked.
bool WildcardMatch(const std::wstring& pat, const std::wstring& str, bool caseInsensitive);

// An http(s) address split into its lower-case scheme and host and its path (with the query and
// the fragment). False for any other scheme, for a missing `://`, and for an empty host. The
// userinfo (`user:pw@`) and the port are dropped, a bracketed IPv6 host is kept whole.
bool SplitHttpUrl(const std::wstring& url, std::wstring& scheme, std::wstring& host, std::wstring& path);

// A Chrome match pattern (`<all_urls>`, `*`, `*://host/*`, `https://*.example.com/*`, ...) against
// |url|. A pattern with no scheme is a case-insensitive wildcard on the whole address.
bool MatchPattern(const std::wstring& rawPat, const std::wstring& url);

// Whether |s| runs in |url|: http(s) only, never NeonNet's own pages, exclude before match/include.
bool MatchesUrl(const userscripts::Script& s, const std::wstring& url);

// The `// ==UserScript==` block of a saved file: name, namespace, version, author, description,
// run-at, match, include, exclude and grant. Missing name: "Untitled script".
userscripts::Script ParseMeta(const std::string& utf8Code);

// The synthetic source label DevTools shows: ASCII letters, digits, `-` and `_`, at most 48 of
// them; other characters are dropped (a space becomes `_`); empty becomes "script".
std::string SanitizeLabelUtf8(const std::wstring& name);

// The script, wrapped in the function that defines GM_addStyle, GM_*Value, GM_openInTab and
// GM_info, with the retry guard `window.__nnUs`, and run at once (start, end) or in a timeout (idle).
std::string WrapScript(const userscripts::Script& s, const wchar_t* appVersion);

// One script as the extensions page reads it, `runAt` as "document-start" / "document-end" /
// "document-idle".
std::string ScriptToJson(const userscripts::Script& s);

// The payload reader of `SaveFromJson()`. The three helpers are exposed because that is how the
// reader is tested; `ParseSavePayload()` is what `userscripts.cpp` calls.
const char* SkipWs(const char* p, const char* end);
// Reads one JSON string at |p| and moves |p| past its closing quote.
bool ParseJsonStringAt(const char*& p, const char* end, std::string& out);
// Skips one JSON value at |p| (a string, an object or array, or a bare token).
bool SkipJsonValue(const char*& p, const char* end);
// `{"id":0,"enabled":true,"code":"..."}`, in any order and with any other keys. True when the
// object was understood; the outputs keep their initial values for keys that were not there.
bool ParseSavePayload(const std::string& body, long long& idOut, bool& hasEnabled, bool& enabledOut,
                      bool& hasCode, std::string& codeOut);

}  // namespace usrules
