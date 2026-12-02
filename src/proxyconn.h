// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The proxy connection: whether the proxy tunnel is on, which saved profile it uses, the WebRTC
// choice, and the rules around them. The profiles themselves are in proxies.h. Nothing here touches
// Windows, CEF, sockets or the registry: main.cpp supplies a Host, and takes what to set on the
// browser from Current().
//
// The rules: a check of the server that finishes after a newer check, or after the user turned the
// proxy off, changes nothing; choosing a profile while the proxy is on or being checked starts a new
// check; a server that turns the saved login down and asks again at once gets it twice at most; an
// incognito window never remembers anything.
//
// Everything is safe on any thread. The lock of a Connection is taken before any call into
// proxies.h (which has its own lock) and never after. Host is never called with the lock held.
#pragma once
#include "proxies.h"
#include <functional>
#include <mutex>
#include <string>

namespace proxyconn {

class Host {
public:
    virtual ~Host() = default;
    // Whether host:port accepts a connection. Calls done(ok) exactly once, on any thread, now or later.
    virtual void CheckReachable(const std::wstring& host, int port, std::function<void(bool)> done) = 0;
    // Keeps one number between runs. Names: L"ProxyEnabled", L"ProxyActiveId", L"ProxyNoWebRtcLeak".
    virtual void Remember(const wchar_t* name, unsigned long value) = 0;
    // The state changed. what: 0 a check started, 1 it succeeded (the proxy is on), 2 the proxy is off or the check failed.
    virtual void Changed(int what) = 0;
    virtual unsigned long long NowMs() = 0;   // GetTickCount64() in main.cpp
};

// What to set on the browser: no CEF types.
struct Prefs {
    bool enabled = false;          // a profile is active and the proxy is on
    std::wstring server;           // "scheme://host:port", an IPv6 host in [brackets]; empty when not enabled
    std::wstring bypass;           // the local names, then the profile's own list when it has one
    bool blockWebRtcLeak = false;  // enabled, and the WebRTC choice is on
};

// The state as the rest of the window reads it, for the toolbar's page and a command.
struct State {
    bool enabled = false;   // already false when no profile is saved
    bool checking = false;
    std::wstring error;
    int activeId = 0;
    bool noWebRtcLeak = true;
};

class Connection {
public:
    Connection(Host& host, bool incognito);

    // The saved choices at start, after proxies::Load(). With no profile at all the proxy is off;
    // otherwise the active id becomes the id of the profile really used.
    void Load(bool enabled, int activeId, bool noWebRtcLeak);

    // mode: -1 toggle, 0 off, 1 on. True when a check was started: the caller then waits for Changed().
    bool SetEnabled(int mode);
    // Chooses a profile. True when a new check was started.
    bool Select(int id);
    void SetWebRtc(bool on);
    // The saved login for a proxy server that asks for one. False when the proxy is off, the active
    // profile has no login, the server is not the profile's, or it has asked too often too fast.
    bool AuthLookup(const std::wstring& host, int port, std::wstring& user, std::wstring& pass);

    Prefs Current();
    State Snapshot();
    // {"enabled", "checking", "error", "activeId", "noWebRtcLeak", "profiles"}, for the toolbar page.
    std::wstring StateJson();
    // Starts a check of the profile numbered targetId (0: the active one).
    void BeginEnable(int targetId);

    // proxies::Save(), and the state it moves: a changed profile starts its logins afresh, and the
    // first profile saved becomes the one used. Returns what proxies::Save() does.
    bool SaveProfile(const proxies::Profile& wanted, const std::wstring& password, bool keepPassword,
                     std::string& error, int& savedId);
    // proxies::Remove(), and the state it moves: with none left the proxy is off, and removing the
    // active one makes the first left the active one. False when there was no such profile.
    bool RemoveProfile(int id);

private:
    Host& host_;
    const bool incognito_;
    std::mutex mu_;
    bool enabled_ = false;
    int activeId_ = 1;
    bool noWebRtcLeak_ = true;
    bool checking_ = false;
    std::wstring error_;
    unsigned long long checkGen_ = 0;
    unsigned long long authLastTick_ = 0;
    int authBurst_ = 0;
    std::wstring authKey_;
};

}  // namespace proxyconn
