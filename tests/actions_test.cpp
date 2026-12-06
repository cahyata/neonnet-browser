// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the actions a page asks for under a name that is not a setting (actions.h): which
// "key=value" the settings page may send, and the guard that an action is never also a setting.
// Run with: build.ps1 -Test
#include "actions.h"
#include "test.h"
#include <string>

namespace {

// What the settings page may send: a real setting's own rule, or one of the actions that page sends
// under a name that is not a setting. The size limits are checked at their edges.
static void RequestRule() {
    // a real setting follows its own rule, and the search answer does not matter
    CHECK(actions::ValidRequest(L"scan", L"1", false));
    CHECK(actions::ValidRequest(L"scan", L"0", true));
    CHECK(!actions::ValidRequest(L"scan", L"2", true));
    CHECK(actions::ValidRequest(L"home", L"https://example.com/", false));
    CHECK(!actions::ValidRequest(L"home", L"ftp://x", false));
    // neither a setting nor an action
    CHECK(!actions::ValidRequest(L"nosuchkey", L"1", true));
    CHECK(!actions::ValidRequest(L"", L"", true));
    // the chosen search engine exists, or does not
    CHECK(actions::ValidRequest(L"search", L"google", true));
    CHECK(!actions::ValidRequest(L"search", L"google", false));
    // the site-exception keys: a host, not empty, under 256 characters
    const wchar_t* lists[] = { L"adsExemptDel", L"trackersExemptDel", L"darkExemptDel", L"cookie3pExemptAdd", L"cookie3pExemptDel" };
    for (const wchar_t* key : lists) {
        CHECK(actions::ValidRequest(key, L"example.com", false));
        CHECK(!actions::ValidRequest(key, L"", false));
        CHECK(actions::ValidRequest(key, std::wstring(255, L'a'), false));
        CHECK(!actions::ValidRequest(key, std::wstring(256, L'a'), false));
    }
    // the default browser and the update actions: one value each
    CHECK(actions::ValidRequest(L"defaultBrowser", L"1", false));
    CHECK(!actions::ValidRequest(L"defaultBrowser", L"0", false));
    CHECK(!actions::ValidRequest(L"defaultBrowser", L"true", false));
    for (const wchar_t* v : { L"1", L"restart", L"download" }) CHECK(actions::ValidRequest(L"checkUpdate", v, false));
    for (const wchar_t* v : { L"", L"0", L"2", L"Restart" }) CHECK(!actions::ValidRequest(L"checkUpdate", v, false));
    // proceed: a certificate or plain-http address NeonNet itself warned about, under 2100 characters
    CHECK(actions::ValidRequest(L"proceed", L"cert|https://example.com/", false));
    CHECK(actions::ValidRequest(L"proceed", L"http|http://example.com/", false));
    CHECK(!actions::ValidRequest(L"proceed", L"cert|http://example.com/", false));
    CHECK(!actions::ValidRequest(L"proceed", L"http|https://example.com/", false));
    CHECK(!actions::ValidRequest(L"proceed", L"https://example.com/", false));
    CHECK(!actions::ValidRequest(L"proceed", L"", false));
    const std::wstring head = L"cert|https://";
    CHECK(actions::ValidRequest(L"proceed", head + std::wstring(2099 - head.size(), L'a'), false));
    CHECK(!actions::ValidRequest(L"proceed", head + std::wstring(2100 - head.size(), L'a'), false));
}

// One name, one meaning: an action name is never a setting, and every action is found by its name.
static void ActionsAreNotSettings() {
    const wchar_t* names[] = { L"search", L"checkUpdate", L"defaultBrowser", L"cookie3pExemptAdd", L"cookie3pExemptDel",
                               L"adsExemptDel", L"trackersExemptDel", L"darkExemptDel", L"proceed" };
    CHECK(sizeof(names) / sizeof(names[0]) == (size_t)actions::Kind::Count);
    for (const wchar_t* name : names) {
        settings::Id id;
        actions::Kind kind;
        CHECK(!settings::Find(name, id));
        CHECK(actions::Find(name, kind));
    }
    actions::Kind kind;
    CHECK(!actions::Find(L"scan", kind) && !actions::Find(L"", kind));
}

}  // namespace

void ActionsTests() {
    RequestRule();
    ActionsAreNotSettings();
}
