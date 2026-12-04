// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the password capture rules (pwcapture.h) through its interface, with a fake Host: no
// CEF, no window and no saved file.
// Run with: build.ps1 -Test
#include "pwcapture.h"
#include "test.h"
#include <map>
#include <set>
#include <utility>

namespace {

using pwcapture::Handle;
using pwcapture::Pending;
using pwcapture::Result;

struct FakeHost : pwcapture::Host {
    std::map<std::wstring, std::vector<std::wstring>> users;
    std::map<std::pair<std::wstring, std::wstring>, std::wstring> saved;
    std::set<std::wstring> never;
    bool saveOn = true;
    unsigned long long now = 1000;
    int findCalls = 0, sameCalls = 0;

    std::vector<std::wstring> Users(const std::wstring& origin) override {
        auto it = users.find(origin);
        return it == users.end() ? std::vector<std::wstring>{} : it->second;
    }
    bool Find(const std::wstring& origin, const std::wstring& user, std::wstring& pass) override {
        findCalls++;
        auto it = saved.find({ origin, user });
        if (it == saved.end()) return false;
        pass = it->second;
        return true;
    }
    bool Never(const std::wstring& origin) override { return never.count(origin) != 0; }
    bool Same(const std::wstring& origin, const std::wstring& user, const std::wstring& pass) override {
        sameCalls++;
        auto it = saved.find({ origin, user });
        return it != saved.end() && it->second == pass;
    }
    bool SavePasswordsOn() override { return saveOn; }
    unsigned long long NowMs() override { return now; }
};

const wchar_t ORIGIN[] = L"https://example.test";

Pending Fresh(const wchar_t* user = L"me", const wchar_t* pass = L"secret", unsigned long long at = 1000) {
    return Pending{ ORIGIN, user, pass, at };
}

bool Empty(const Pending& p) { return p.origin.empty() && p.user.empty() && p.pass.empty() && p.at == 0; }

Result Submit(FakeHost& host, Pending& pending, const std::wstring& user, const std::wstring& pass) {
    return Handle(host, ORIGIN, L"submit", user, pass, pending);
}

void ListSendsTheSavedUsers() {
    FakeHost host;
    host.users[ORIGIN] = { L"ann", L"a\"b" };
    Pending p = Fresh();
    Result r = Handle(host, ORIGIN, L"list", L"", L"", p);
    CHECK(r.reply.kind == L"list");
    CHECK(r.reply.text == L"[\"ann\",\"a\\\"b\"]");
    CHECK(r.ask.origin.empty());
    CHECK(p.pass == L"secret");   // a list is a read: the pending login stays
}

void ListWithNoUsersSendsNothing() {
    FakeHost host;
    Pending p;
    Result r = Handle(host, ORIGIN, L"list", L"", L"", p);
    CHECK(r.reply.kind.empty() && r.reply.text.empty());
}

void GetFillsAKnownUserOnly() {
    FakeHost host;
    host.saved[{ ORIGIN, L"ann" }] = L"pw1";
    Pending p;
    Result r = Handle(host, ORIGIN, L"get", L"ann", L"", p);
    CHECK(r.reply.kind == L"fill" && r.reply.user == L"ann" && r.reply.pass == L"pw1");
    r = Handle(host, ORIGIN, L"get", L"bob", L"", p);
    CHECK(r.reply.kind.empty() && r.reply.user.empty() && r.reply.pass.empty());
    CHECK(host.findCalls == 2);
}

void SubmitKeepsTheLoginUntilItIsOffered() {
    FakeHost host;
    Pending p;
    Result r = Submit(host, p, L"ann", L"pw1");
    CHECK(r.reply.kind.empty() && r.ask.origin.empty());
    CHECK(p.origin == ORIGIN && p.user == L"ann" && p.pass == L"pw1" && p.at == 1000);

    host.now = 1000 + 25000;   // still fresh
    r = Handle(host, ORIGIN, L"ok", L"", L"", p);
    CHECK(r.ask.origin == ORIGIN && r.ask.user == L"ann" && r.ask.pass == L"pw1");
    CHECK(Empty(p));   // offered, then wiped
}

void AStaleLoginIsWipedInsteadOfOffered() {
    FakeHost host;
    Pending p = Fresh(L"ann", L"pw1", 1000);
    host.now = 1000 + 25001;
    Result r = Handle(host, ORIGIN, L"ok", L"", L"", p);
    CHECK(r.ask.origin.empty() && r.ask.pass.empty());
    CHECK(Empty(p));

    r = Handle(host, ORIGIN, L"ok", L"", L"", p);   // nothing pending: still nothing
    CHECK(r.ask.origin.empty() && Empty(p));
}

void PageAsksOnlyWithoutAPasswordField() {
    FakeHost host;
    Pending p = Fresh();
    Result r = Handle(host, ORIGIN, L"page", L"0", L"", p);
    CHECK(r.ask.origin == ORIGIN && r.ask.pass == L"secret" && Empty(p));

    p = Fresh(L"ann", L"pw2");
    r = Handle(host, ORIGIN, L"page", L"1", L"", p);
    CHECK(r.ask.origin.empty() && Empty(p));   // still a password field: wiped

    p = Fresh();
    r = Handle(host, ORIGIN, L"page", L"", L"", p);
    CHECK(r.ask.origin.empty() && Empty(p));   // any other value wipes

    p = Fresh(L"ann", L"pw3", 1000);
    host.now = 1000 + 25001;
    r = Handle(host, ORIGIN, L"page", L"0", L"", p);
    CHECK(r.ask.origin.empty() && Empty(p));   // too old to offer

    host.now = 1000 + 25000;   // the boundary itself is fresh
    p = Fresh();
    r = Handle(host, ORIGIN, L"page", L"0", L"", p);
    CHECK(r.ask.origin == ORIGIN);
}

void SubmitLimits() {
    FakeHost host;
    Pending p;
    Submit(host, p, L"ann", L"");
    CHECK(Empty(p));
    Submit(host, p, L"ann", std::wstring(501, L'x'));
    CHECK(Empty(p));
    Submit(host, p, std::wstring(301, L'u'), L"pw");
    CHECK(Empty(p));

    Submit(host, p, std::wstring(300, L'u'), std::wstring(500, L'p'));
    CHECK(p.origin == ORIGIN && p.user.size() == 300 && p.pass.size() == 500);

    Pending kept = Fresh(L"old", L"oldpw", 1000);   // a refused submit changes nothing
    host.now = 2000;
    Submit(host, kept, L"ann", L"");
    CHECK(kept.origin == ORIGIN && kept.user == L"old" && kept.pass == L"oldpw" && kept.at == 1000);
}

void SubmitIsRefusedWhenSavingIsOffOrTheSiteSaysNever() {
    FakeHost host;
    Pending p;
    host.saveOn = false;
    Submit(host, p, L"ann", L"pw");
    CHECK(Empty(p));

    host.saveOn = true;
    host.never.insert(ORIGIN);
    Submit(host, p, L"ann", L"pw");
    CHECK(Empty(p));
}

void TheSavedLoginIsNotRememberedAgain() {
    FakeHost host;
    host.saved[{ ORIGIN, L"ann" }] = L"pw";
    Pending p;
    Submit(host, p, L"ann", L"pw");
    CHECK(Empty(p) && host.sameCalls == 1);

    Submit(host, p, L"ann", L"other");   // a changed password is kept
    CHECK(p.origin == ORIGIN && p.user == L"ann" && p.pass == L"other");
}

void ANewSubmitReplacesThePendingOne() {
    FakeHost host;
    Pending p = Fresh(L"old", L"oldpw", 500);
    host.now = 9000;
    Submit(host, p, L"ann", L"pw1");
    CHECK(p.origin == ORIGIN && p.user == L"ann" && p.pass == L"pw1" && p.at == 9000);
}

// The "submit" payload, {"u":"...","p":"..."}, read without CEF.
void TheSubmitPayload() {
    std::wstring user, pass;
    CHECK(pwcapture::DecodeSubmit("{\"u\":\"me\",\"p\":\"secret\"}", user, pass));
    CHECK(user == L"me" && pass == L"secret");
    CHECK(pwcapture::DecodeSubmit("{\"u\":\"\\u00e9\"}", user, pass) && user == L"\u00e9" && pass.empty());
    CHECK(pwcapture::DecodeSubmit("{}", user, pass) && user.empty() && pass.empty());
    // a key of another type is empty, not converted
    CHECK(pwcapture::DecodeSubmit("{\"u\":1,\"p\":true}", user, pass) && user.empty() && pass.empty());
    CHECK(!pwcapture::DecodeSubmit("[]", user, pass));
    CHECK(!pwcapture::DecodeSubmit("not json", user, pass));
    CHECK(!pwcapture::DecodeSubmit("", user, pass));
    // what it reads is what Handle() then decides about
    FakeHost host;
    Pending p;
    CHECK(pwcapture::DecodeSubmit("{\"u\":\"me\",\"p\":\"secret\"}", user, pass));
    Submit(host, p, user, pass);
    CHECK(p.user == L"me" && p.pass == L"secret");
}

}  // namespace

void PwcaptureTests() {
    ListSendsTheSavedUsers();
    ListWithNoUsersSendsNothing();
    GetFillsAKnownUserOnly();
    SubmitKeepsTheLoginUntilItIsOffered();
    AStaleLoginIsWipedInsteadOfOffered();
    PageAsksOnlyWithoutAPasswordField();
    SubmitLimits();
    SubmitIsRefusedWhenSavingIsOffOrTheSiteSaysNever();
    TheSavedLoginIsNotRememberedAgain();
    ANewSubmitReplacesThePendingOne();
    TheSubmitPayload();
}
