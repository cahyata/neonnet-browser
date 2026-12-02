// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "proxyconn.h"
#include "proxies.h"
#include <algorithm>
#include <cstdio>
#include <vector>

namespace proxyconn {
namespace {

// The profile with this number, else the first one. False: there are none.
bool ProfileOr(int id, proxies::Profile& out) {
    if (proxies::Find(id, out)) return true;
    const std::vector<proxies::Profile> all = proxies::List();
    if (all.empty()) return false;
    out = all.front();
    return true;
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

// UTF-8 to UTF-16, by hand: the module may not include <codecvt> or call Windows.
std::wstring Wide(const std::string& s) {
    std::wstring w;
    w.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        unsigned int cp = 0;
        int extra = 0;
        if (c < 0x80) { cp = c; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { w += L'\uFFFD'; ++i; continue; }
        if (i + (size_t)extra >= s.size()) { w += L'\uFFFD'; break; }
        bool ok = true;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char cc = (unsigned char)s[i + (size_t)k];
            if ((cc & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!ok) { w += L'\uFFFD'; ++i; continue; }
        i += (size_t)extra + 1;
        if (cp <= 0xFFFF) {
            w += (wchar_t)cp;
        } else {
            cp -= 0x10000;
            w += (wchar_t)(0xD800 + (cp >> 10));
            w += (wchar_t)(0xDC00 + (cp & 0x3FF));
        }
    }
    return w;
}

}  // namespace

Connection::Connection(Host& host, bool incognito) : host_(host), incognito_(incognito) {}

void Connection::Load(bool enabled, int activeId, bool noWebRtcLeak) {
    std::lock_guard<std::mutex> lk(mu_);
    enabled_ = enabled;
    activeId_ = activeId;
    noWebRtcLeak_ = noWebRtcLeak;
    proxies::Profile used;
    if (!ProfileOr(activeId_, used)) enabled_ = false;
    else activeId_ = used.id;
}

bool Connection::SetEnabled(int mode) {
    bool wantOn = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (proxies::Empty()) wantOn = false;
        else wantOn = (mode < 0) ? !(enabled_ || checking_) : (mode != 0);
        if (!wantOn) {
            ++checkGen_;
            checking_ = false;
            enabled_ = false;
            error_.clear();
            authBurst_ = 0;
        }
    }
    if (wantOn) {
        BeginEnable(0);
        return true;
    }
    if (!incognito_) host_.Remember(L"ProxyEnabled", 0);
    return false;
}

bool Connection::Select(int id) {
    bool recheck = false;
    int active = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        proxies::Profile wanted;
        if (proxies::Find(id, wanted)) { activeId_ = id; authBurst_ = 0; error_.clear(); }
        recheck = (enabled_ || checking_) && !proxies::Empty();
        active = activeId_;
    }
    if (!incognito_) host_.Remember(L"ProxyActiveId", (unsigned long)active);
    if (recheck) {
        BeginEnable(id);
        return true;
    }
    return false;
}

void Connection::SetWebRtc(bool on) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        noWebRtcLeak_ = on;
    }
    if (!incognito_) host_.Remember(L"ProxyNoWebRtcLeak", on ? 1 : 0);
}

bool Connection::AuthLookup(const std::wstring& host, int port, std::wstring& user, std::wstring& pass) {
    const unsigned long long now = host_.NowMs();   // Host is never called with the lock held
    std::lock_guard<std::mutex> lk(mu_);
    if (!enabled_) return false;
    proxies::Profile act;
    if (!proxies::Find(activeId_, act) || (act.user.empty() && !act.hasPassword)) return false;
    if (!proxies::IsServer(act, host, port)) return false;

    // a server that turns the login down asks again at once: give up after two tries
    const std::wstring key = std::to_wstring(act.id) + L":" + std::to_wstring(port);
    if (key == authKey_ && now - authLastTick_ < 3000) {
        if (++authBurst_ > 2) return false;
    } else {
        authKey_ = key;
        authLastTick_ = now;
        authBurst_ = 1;
    }
    std::wstring password;
    if (act.hasPassword && !proxies::Password(act.id, password)) return false;
    user = act.user;
    pass = password;
    if (!password.empty()) std::fill(password.begin(), password.end(), L'\0');
    return true;
}

Prefs Connection::Current() {
    bool enabled = false, noLeak = true, have = false;
    proxies::Profile active;
    {
        std::lock_guard<std::mutex> lk(mu_);
        enabled = enabled_;
        noLeak = noWebRtcLeak_;
        have = ProfileOr(activeId_, active);
        if (have) activeId_ = active.id;
        else enabled_ = enabled = false;
    }
    Prefs p;
    if (enabled && have) {
        const std::wstring host = active.host.find(L':') != std::wstring::npos ? (L"[" + active.host + L"]") : active.host;
        p.enabled = true;
        p.server = active.scheme + L"://" + host + L":" + std::to_wstring(active.port);
        p.bypass = L"<local>;localhost;127.0.0.1;::1;neonnet.ui;chrome.neonnet.ui";
        if (!active.bypass.empty()) p.bypass += L";" + active.bypass;
    }
    p.blockWebRtcLeak = enabled && noLeak;
    return p;
}

std::wstring Connection::StateJson() {
    std::lock_guard<std::mutex> lk(mu_);
    std::wstring o = std::wstring(L"{\"enabled\":") + (enabled_ && !proxies::Empty() ? L"true" : L"false") +
                     L",\"checking\":" + (checking_ ? L"true" : L"false") +
                     L",\"error\":" + JsonStr(error_) +
                     L",\"activeId\":" + std::to_wstring(activeId_) +
                     L",\"noWebRtcLeak\":" + (noWebRtcLeak_ ? L"true" : L"false") +
                     L",\"profiles\":" + Wide(proxies::ToolbarJson());
    return o + L"}";
}

State Connection::Snapshot() {
    std::lock_guard<std::mutex> lk(mu_);
    State s;
    s.enabled = enabled_ && !proxies::Empty();
    s.checking = checking_;
    s.error = error_;
    s.activeId = activeId_;
    s.noWebRtcLeak = noWebRtcLeak_;
    return s;
}

bool Connection::SaveProfile(const proxies::Profile& wanted, const std::wstring& password, bool keepPassword,
                             std::string& error, int& savedId) {
    std::lock_guard<std::mutex> lk(mu_);
    proxies::Profile before;
    const bool existed = proxies::Find(wanted.id, before);
    if (!proxies::Save(wanted, password, keepPassword, error, savedId)) return false;
    if (existed) authBurst_ = 0;
    else if (proxies::List().size() == 1) activeId_ = savedId;
    return true;
}

bool Connection::RemoveProfile(int id) {
    bool enabled = false;
    int active = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!proxies::Remove(id)) return false;
        const std::vector<proxies::Profile> left = proxies::List();
        if (left.empty()) {
            enabled_ = false;
            activeId_ = 0;
        } else if (activeId_ == id) {
            activeId_ = left.front().id;
        }
        authBurst_ = 0;
        enabled = enabled_;
        active = activeId_;
    }
    if (!incognito_) {
        host_.Remember(L"ProxyEnabled", enabled ? 1 : 0);
        host_.Remember(L"ProxyActiveId", (unsigned long)active);
    }
    return true;
}

void Connection::BeginEnable(int targetId) {
    std::wstring host;
    int port = 0;
    unsigned long long gen = 0;
    bool noProfile = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        proxies::Profile used;
        if (!ProfileOr(targetId > 0 ? targetId : activeId_, used)) {
            enabled_ = false;
            checking_ = false;
            error_ = L"No proxy server configured. Add a profile in Settings.";
            noProfile = true;
        } else {
            activeId_ = used.id;
            host = used.host;
            port = used.port;
            checking_ = true;
            error_.clear();
            gen = ++checkGen_;
        }
    }
    if (noProfile) {
        host_.Changed(2);
        return;
    }
    host_.Changed(0);
    host_.CheckReachable(host, port, [this, host, port, gen](bool ok) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (gen != checkGen_) return;   // an older check: changes nothing, calls nothing
            checking_ = false;
            if (ok) {
                enabled_ = true;
                error_.clear();
                authBurst_ = 0;
            } else {
                enabled_ = false;
                error_ = L"Cannot reach " + host + L":" + std::to_wstring(port) +
                         L" — make sure your proxy/SSH/Tor service is running.";
            }
        }
        if (!incognito_) host_.Remember(L"ProxyEnabled", ok ? 1 : 0);
        host_.Changed(ok ? 1 : 2);
    });
}

}  // namespace proxyconn
