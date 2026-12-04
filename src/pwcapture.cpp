// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "pwcapture.h"
#include "jsonval.h"
#include <cstdio>

namespace pwcapture {
namespace {

// A login is offered for this long after it was sent.
constexpr unsigned long long kFreshMs = 25000;

// Zeroes the password before letting the string go. main.cpp uses SecureZeroMemory() for the same
// job; this module has no Windows headers, so the loop is volatile to keep the compiler from
// dropping it as a write nothing reads.
void Wipe(std::wstring& s) {
    if (!s.empty()) {
        volatile wchar_t* p = &s[0];
        for (size_t i = 0; i < s.size(); i++) p[i] = 0;
    }
    s.clear();
}

void Wipe(Pending& p) {
    Wipe(p.pass);
    p.origin.clear();
    p.user.clear();
    p.at = 0;
}

// The same for a UTF-8 string, so that a parsed password does not stay in memory behind the value.
void WipeBytes(std::string& s) {
    if (!s.empty()) {
        volatile char* p = &s[0];
        for (size_t i = 0; i < s.size(); i++) p[i] = 0;
    }
    s.clear();
}

// JSON string, escaped as JsonStr() in main.cpp does it.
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

}  // namespace

// The page's {"u":"...","p":"..."} for a submitted login. False when it is not a JSON object, which
// leaves both strings empty: a message with no login in it is not one.
bool DecodeSubmit(const std::string& json, std::wstring& user, std::wstring& pass) {
    jsonval::Value v;
    if (!jsonval::Parse(json, v) || v.type != jsonval::Type::Dict) return false;
    user = v.WStr("u");
    pass = v.WStr("p");
    for (auto& kv : v.dict)
        if (kv.first == "p") WipeBytes(kv.second.s);   // the wide copy above is the one that is used
    return true;
}

Result Handle(Host& host, const std::wstring& origin, const std::wstring& kind,
              const std::wstring& a, const std::wstring& b, Pending& pending) {
    Result r;
    // The login went through: offer to save it while it is still fresh, else forget it.
    auto ask = [&]() {
        if (pending.origin.empty() || host.NowMs() - pending.at > kFreshMs) { Wipe(pending); return; }
        r.ask.origin = pending.origin;
        r.ask.user = pending.user;
        r.ask.pass = pending.pass;
        Wipe(pending);
    };
    if (kind == L"list") {
        const std::vector<std::wstring> users = host.Users(origin);
        if (users.empty()) return r;
        std::wstring j = L"[";
        for (size_t i = 0; i < users.size(); i++) { if (i) j += L","; j += JsonStr(users[i]); }
        r.reply.kind = L"list";
        r.reply.text = j + L"]";
    } else if (kind == L"get") {
        std::wstring pass;
        if (!host.Find(origin, a, pass)) { Wipe(pass); return r; }
        r.reply.kind = L"fill";
        r.reply.user = a;
        r.reply.pass = pass;
        Wipe(pass);
    } else if (kind == L"submit") {
        if (!host.SavePasswordsOn() || host.Never(origin)) return r;
        if (b.empty() || b.size() > 500 || a.size() > 300 || host.Same(origin, a, b)) return r;
        Wipe(pending);
        pending.origin = origin;
        pending.user = a;
        pending.pass = b;
        pending.at = host.NowMs();
    } else if (kind == L"ok") {
        ask();   // the login form went away on the same page
    } else if (kind == L"page") {
        if (pending.origin.empty()) return r;
        if (a == L"0") ask(); else Wipe(pending);   // a new page with no password field: the login worked
    }
    return r;
}

}  // namespace pwcapture
