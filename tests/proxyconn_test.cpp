// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the proxy connection (proxyconn.h) through its interface, with a fake Host: no sockets,
// windows or registry.
// Run with: build.ps1 -Test
#include "folder.h"
#include "proxies.h"
#include "proxyconn.h"
#include "test.h"
#include <functional>
#include <utility>
#include <vector>

namespace {

using proxyconn::Connection;
using proxyconn::Prefs;

// The window, as the module sees it: every check is kept for the test to finish when and how it
// likes, and every call is written down in order.
struct FakeHost : proxyconn::Host {
    struct Check {
        std::wstring host;
        int port = 0;
        std::function<void(bool)> done;
    };
    std::vector<Check> checks;
    std::vector<std::wstring> log;
    unsigned long long now = 1000;

    void CheckReachable(const std::wstring& host, int port, std::function<void(bool)> done) override {
        checks.push_back({ host, port, std::move(done) });
        log.push_back(L"check " + host + L":" + std::to_wstring(port));
    }
    void Remember(const wchar_t* name, unsigned long value) override {
        log.push_back(L"remember " + std::wstring(name) + L"=" + std::to_wstring(value));
    }
    void Changed(int what) override { log.push_back(L"changed " + std::to_wstring(what)); }
    unsigned long long NowMs() override { return now; }
};

int Save(const wchar_t* name, const wchar_t* host, int port, const wchar_t* scheme = L"socks5",
         const wchar_t* user = L"", const wchar_t* password = L"", const wchar_t* bypass = L"") {
    proxies::Profile p;
    p.name = name;
    p.scheme = scheme;
    p.host = host;
    p.port = port;
    p.user = user;
    p.bypass = bypass;
    std::string error;
    int id = 0;
    return proxies::Save(p, password, false, error, id) ? id : 0;
}

bool Has(const std::wstring& text, const wchar_t* part) { return text.find(part) != std::wstring::npos; }

int Remembered(const FakeHost& host) {
    int n = 0;
    for (const std::wstring& event : host.log) if (event.rfind(L"remember ", 0) == 0) n++;
    return n;
}

std::vector<std::wstring> Events(std::initializer_list<const wchar_t*> list) {
    return std::vector<std::wstring>(list.begin(), list.end());
}

void ACheckAfterOffChangesNothing() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"one", L"127.0.0.1", 9050);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);
    CHECK(conn.SetEnabled(1));
    CHECK(host.checks.size() == 1);
    std::function<void(bool)> stale = host.checks[0].done;

    host.log.clear();
    CHECK(!conn.SetEnabled(0));
    CHECK((host.log == Events({ L"remember ProxyEnabled=0" })));
    host.log.clear();
    stale(true);
    CHECK(host.log.empty());   // an older check changes nothing and calls nothing
    CHECK(!conn.Current().enabled);
    CHECK(Has(conn.StateJson(), L"\"enabled\":false"));
    CHECK(Has(conn.StateJson(), L"\"checking\":false"));
}

void ACheckAfterANewerOneIsIgnored() {
    Folder folder;
    proxies::Load(folder.path, false);
    CHECK(Save(L"one", L"10.0.0.1", 1080) == 1);
    CHECK(Save(L"two", L"10.0.0.2", 8080) == 2);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);
    CHECK(conn.SetEnabled(1));
    CHECK(host.checks.size() == 1);
    std::function<void(bool)> stale = host.checks[0].done;

    CHECK(conn.Select(2));   // checking: a new check of the chosen profile
    CHECK(host.checks.size() == 2 && host.checks[1].host == L"10.0.0.2" && host.checks[1].port == 8080);
    std::function<void(bool)> fresh = host.checks[1].done;

    host.log.clear();
    stale(true);
    CHECK(host.log.empty());
    CHECK(Has(conn.StateJson(), L"\"checking\":true"));
    fresh(false);
    CHECK((host.log == Events({ L"remember ProxyEnabled=0", L"changed 2" })));
    CHECK(Has(conn.StateJson(), L"\"error\":\"Cannot reach 10.0.0.2:8080 — make sure your proxy/SSH/Tor service is running.\""));
    CHECK(!conn.Current().enabled);
}

void NoProfileIsSaidPlainly() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(true, 1, true);
    conn.BeginEnable(0);
    CHECK(host.checks.empty());
    CHECK((host.log == Events({ L"changed 2" })));
    CHECK(conn.StateJson() == L"{\"enabled\":false,\"checking\":false,\"error\":\"No proxy server configured. Add a profile in Settings.\","
                               L"\"activeId\":1,\"noWebRtcLeak\":true,\"profiles\":[]}");
    host.log.clear();
    conn.BeginEnable(7);   // a number no profile has is the same
    CHECK(host.checks.empty());
    CHECK((host.log == Events({ L"changed 2" })));
}

void ACheckSetsTheStateAndRemembersIt() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"one", L"127.0.0.1", 9050);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);
    CHECK(conn.SetEnabled(1));
    CHECK((host.log == Events({ L"changed 0", L"check 127.0.0.1:9050" })));
    std::function<void(bool)> done = host.checks[0].done;

    host.log.clear();
    done(true);
    CHECK((host.log == Events({ L"remember ProxyEnabled=1", L"changed 1" })));
    CHECK(conn.Current().enabled && conn.Current().server == L"socks5://127.0.0.1:9050");
    CHECK(Has(conn.StateJson(), L"\"enabled\":true") && Has(conn.StateJson(), L"\"error\":\"\""));

    // asked again, and this time the server is not there
    host.log.clear();
    CHECK(conn.SetEnabled(1));
    CHECK((host.log == Events({ L"changed 0", L"check 127.0.0.1:9050" })));
    done = host.checks[1].done;
    host.log.clear();
    done(false);
    CHECK((host.log == Events({ L"remember ProxyEnabled=0", L"changed 2" })));
    CHECK(!conn.Current().enabled);
    CHECK(Has(conn.StateJson(), L"\"error\":\"Cannot reach 127.0.0.1:9050 — make sure your proxy/SSH/Tor service is running.\""));
}

void SelectingAProfile() {
    Folder folder;
    proxies::Load(folder.path, false);
    CHECK(Save(L"one", L"10.0.0.1", 1080) == 1);
    CHECK(Save(L"two", L"10.0.0.2", 1080) == 2);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);
    CHECK(host.log.empty());   // Load remembers nothing

    CHECK(!conn.Select(2));   // off: the choice is stored, no check starts
    CHECK((host.log == Events({ L"remember ProxyActiveId=2" })));
    CHECK(Has(conn.StateJson(), L"\"activeId\":2"));
    CHECK(host.checks.empty());

    host.log.clear();
    CHECK(!conn.Select(99));   // no such profile: the choice stays, and is remembered again
    CHECK((host.log == Events({ L"remember ProxyActiveId=2" })));
    CHECK(Has(conn.StateJson(), L"\"activeId\":2"));
    CHECK(host.checks.empty());

    CHECK(conn.SetEnabled(1));
    host.checks[0].done(true);   // 10.0.0.2
    host.log.clear();
    CHECK(conn.Select(1));   // on: the new profile is checked
    CHECK(host.checks.size() == 2 && host.checks[1].host == L"10.0.0.1");
    CHECK(Has(conn.StateJson(), L"\"activeId\":1"));
}

void ToggleFlipsAndCancels() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"one", L"127.0.0.1", 9050);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);

    CHECK(conn.SetEnabled(-1));   // off: on, with a check
    CHECK(host.checks.size() == 1 && Has(conn.StateJson(), L"\"checking\":true"));
    std::function<void(bool)> stale = host.checks[0].done;
    host.log.clear();
    CHECK(!conn.SetEnabled(-1));   // checking counts as on: the toggle cancels
    CHECK((host.log == Events({ L"remember ProxyEnabled=0" })));
    CHECK(Has(conn.StateJson(), L"\"checking\":false"));
    host.log.clear();
    stale(true);
    CHECK(host.log.empty() && !conn.Current().enabled);

    CHECK(conn.SetEnabled(-1));
    host.checks[1].done(true);
    CHECK(conn.Current().enabled);
    host.log.clear();
    CHECK(!conn.SetEnabled(-1));   // on: off
    CHECK((host.log == Events({ L"remember ProxyEnabled=0" })));
    CHECK(!conn.Current().enabled && Has(conn.StateJson(), L"\"enabled\":false"));
}

void ProxyLoginsAreAnsweredTwiceAtMost() {
    Folder folder;
    proxies::Load(folder.path, false);
    CHECK(Save(L"login", L"127.0.0.1", 9050, L"http", L"me", L"sécret") == 1);
    CHECK(Save(L"open", L"127.0.0.1", 9051) == 2);
    FakeHost host;
    host.now = 50000;
    Connection conn(host, false);
    conn.Load(false, 1, true);
    std::wstring user, pass;
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // the proxy is off

    conn.Load(true, 1, true);
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass) && user == L"me" && pass == L"sécret");
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));    // a second ask at once still works
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // the third does not

    host.now += 3001;
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // a pause restarts the count
    host.now += 2999;
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));
    host.now += 1;
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // 3000 ms is a pause too

    CHECK(!conn.AuthLookup(L"somewhere.else", 9050, user, pass));   // not the profile's server
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9051, user, pass));
    conn.Load(true, 2, true);
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9051, user, pass));   // no login saved
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9050, user, pass));
}

void AnIncognitoWindowRemembersNothing() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"one", L"127.0.0.1", 9050);
    Save(L"two", L"10.0.0.2", 1080);
    FakeHost host;
    Connection conn(host, true);
    conn.Load(false, 1, true);
    CHECK(conn.SetEnabled(1));
    host.checks[0].done(true);
    CHECK(conn.Select(2));
    host.checks[1].done(true);
    conn.SetWebRtc(false);
    CHECK(!conn.SetEnabled(-1));
    CHECK(Remembered(host) == 0);
    CHECK(!conn.Current().enabled);
}

void CurrentBuildsTheBrowserPrefs() {
    Folder folder;
    proxies::Load(folder.path, false);
    CHECK(Save(L"v6", L"::1", 1080) == 1);
    CHECK(Save(L"bypass", L"proxy.example", 8443, L"https", L"", L"", L"*.local;10.0.0.0/8") == 2);
    FakeHost host;
    Connection conn(host, false);

    conn.Load(true, 1, true);
    Prefs p = conn.Current();
    CHECK(p.enabled && p.server == L"socks5://[::1]:1080");   // an IPv6 host in brackets
    CHECK(p.bypass == L"<local>;localhost;127.0.0.1;::1;neonnet.ui;chrome.neonnet.ui");
    CHECK(p.blockWebRtcLeak);

    conn.SetWebRtc(false);
    CHECK(conn.Current().enabled && !conn.Current().blockWebRtcLeak);
    conn.Load(true, 2, true);
    p = conn.Current();
    CHECK(p.enabled && p.server == L"https://proxy.example:8443");
    CHECK(p.bypass == L"<local>;localhost;127.0.0.1;::1;neonnet.ui;chrome.neonnet.ui;*.local;10.0.0.0/8");
    CHECK(p.blockWebRtcLeak);

    conn.Load(true, 2, false);   // the WebRTC choice is off
    CHECK(!conn.Current().blockWebRtcLeak);
    conn.Load(false, 2, true);   // the proxy is off: no server, no bypass, no leak block
    p = conn.Current();
    CHECK(!p.enabled && p.server.empty() && p.bypass.empty() && !p.blockWebRtcLeak);

    Folder empty;
    proxies::Load(empty.path, false);
    Connection none(host, false);
    none.Load(true, 1, true);
    CHECK(!none.Current().enabled && none.Current().server.empty());
}

void LoadRepairsTheSavedChoice() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(true, 1, true);
    CHECK(!conn.Current().enabled && Has(conn.StateJson(), L"\"enabled\":false"));   // no profile at all

    CHECK(Save(L"first", L"10.0.0.1", 1080) == 1);
    CHECK(Save(L"second", L"10.0.0.2", 1080) == 2);
    conn.Load(false, 99, true);   // no profile 99: the first one
    CHECK(Has(conn.StateJson(), L"\"activeId\":1"));
    CHECK(!conn.Current().enabled);
    conn.Load(true, 99, true);
    CHECK(conn.Current().enabled && conn.Current().server == L"socks5://10.0.0.1:1080");
    CHECK(host.checks.empty() && host.log.empty());   // Load checks nothing and remembers nothing
}

void TheToolbarGetsTheState() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"local", L"127.0.0.1", 9050);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, false);
    CHECK(conn.StateJson() ==
          L"{\"enabled\":false,\"checking\":false,\"error\":\"\",\"activeId\":1,\"noWebRtcLeak\":false,\"profiles\":["
          L"{\"id\":1,\"name\":\"local\",\"scheme\":\"socks5\",\"host\":\"127.0.0.1\",\"port\":9050,\"hasAuth\":false}]}");
    CHECK(conn.SetEnabled(1));
    CHECK(Has(conn.StateJson(), L"\"checking\":true"));
    host.checks[0].done(false);
    CHECK(Has(conn.StateJson(), L"\"checking\":false"));
    CHECK(Has(conn.StateJson(), L"\"error\":\"Cannot reach 127.0.0.1:9050 — make sure your proxy/SSH/Tor service is running.\""));
    CHECK(Has(conn.StateJson(), L"\"activeId\":1"));
    CHECK(Has(conn.StateJson(), L"\"noWebRtcLeak\":false"));
}

void SnapshotIsTheState() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(true, 1, true);   // on, but nothing is saved
    proxyconn::State s = conn.Snapshot();
    CHECK(!s.enabled && !s.checking && s.error.empty() && s.activeId == 1 && s.noWebRtcLeak);

    CHECK(Save(L"one", L"127.0.0.1", 9050) == 1);
    conn.Load(true, 7, false);   // no profile 7: the only one
    s = conn.Snapshot();
    CHECK(s.enabled && s.activeId == 1 && !s.noWebRtcLeak);

    CHECK(conn.SetEnabled(1));
    s = conn.Snapshot();
    CHECK(s.enabled && s.checking);   // still as it was until the check finishes
    host.checks[0].done(false);
    s = conn.Snapshot();
    CHECK(!s.enabled && !s.checking);
    CHECK(Has(s.error, L"Cannot reach 127.0.0.1:9050"));
}

void SavingAProfileMovesTheState() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    Connection conn(host, false);
    conn.Load(false, 1, true);

    proxies::Profile one;
    one.name = L"one";
    one.scheme = L"socks5";
    one.host = L"127.0.0.1";
    one.port = 9050;
    std::string error;
    int savedId = 0;
    CHECK(conn.SaveProfile(one, L"", false, error, savedId));
    CHECK(savedId == 1);
    CHECK(conn.Snapshot().activeId == 1);   // the first profile is the one used
    CHECK(!conn.Snapshot().enabled);

    proxies::Profile two;
    two.name = L"two";
    two.scheme = L"http";
    two.host = L"10.0.0.2";
    two.port = 8080;
    CHECK(conn.SaveProfile(two, L"", false, error, savedId));
    CHECK(savedId == 2);
    CHECK(conn.Snapshot().activeId == 1);   // a second profile changes no choice

    one.id = 2;   // a changed profile keeps its number
    one.host = L"10.0.0.9";
    CHECK(conn.SaveProfile(one, L"", true, error, savedId));
    CHECK(savedId == 2 && proxies::List().size() == 2);
    CHECK(conn.Snapshot().activeId == 1);

    two.id = 3;   // one that cannot be saved changes nothing
    two.name.clear();
    CHECK(!conn.SaveProfile(two, L"", false, error, savedId));
    CHECK(!error.empty() && proxies::List().size() == 2);
    CHECK(host.log.empty());   // saving remembers nothing itself
}

void ChangingASavedProfileStartsItsLoginsAfresh() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    host.now = 50000;
    Connection conn(host, false);
    proxies::Profile p;
    p.name = L"login";
    p.scheme = L"http";
    p.host = L"127.0.0.1";
    p.port = 9050;
    p.user = L"me";
    std::string error;
    int savedId = 0;
    CHECK(conn.SaveProfile(p, L"sécret", false, error, savedId));
    conn.Load(true, savedId, true);
    std::wstring user, pass;
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));
    CHECK(!conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // asked too often too fast

    p.id = savedId;
    CHECK(conn.SaveProfile(p, L"", true, error, savedId));
    CHECK(conn.AuthLookup(L"127.0.0.1", 9050, user, pass));   // a changed profile: the count starts again
}

void RemovingAProfileMovesTheState() {
    Folder folder;
    proxies::Load(folder.path, false);
    FakeHost host;
    Connection conn(host, false);
    for (int i = 1; i <= 3; i++) {
        proxies::Profile p;
        p.name = L"p" + std::to_wstring(i);
        p.scheme = L"socks5";
        p.host = L"10.0.0." + std::to_wstring(i);
        p.port = 1080;
        std::string error;
        int savedId = 0;
        CHECK(conn.SaveProfile(p, L"", false, error, savedId) && savedId == i);
    }
    conn.Load(true, 2, true);
    CHECK(conn.Snapshot().enabled);

    CHECK(!conn.RemoveProfile(99));   // no such profile
    CHECK(host.log.empty() && conn.Snapshot().activeId == 2);

    host.log.clear();
    CHECK(conn.RemoveProfile(1));   // not the active one: the choice stays
    CHECK((host.log == Events({ L"remember ProxyEnabled=1", L"remember ProxyActiveId=2" })));
    CHECK(conn.Snapshot().activeId == 2 && conn.Snapshot().enabled);

    host.log.clear();
    CHECK(conn.RemoveProfile(2));   // the active one: the first left takes over
    CHECK((host.log == Events({ L"remember ProxyEnabled=1", L"remember ProxyActiveId=3" })));
    CHECK(conn.Snapshot().activeId == 3 && conn.Snapshot().enabled);

    host.log.clear();
    CHECK(conn.RemoveProfile(3));   // the last one: the proxy is off
    CHECK((host.log == Events({ L"remember ProxyEnabled=0", L"remember ProxyActiveId=0" })));
    proxyconn::State s = conn.Snapshot();
    CHECK(!s.enabled && s.activeId == 0 && proxies::List().empty());
    CHECK(Has(conn.StateJson(), L"\"activeId\":0"));
}

void RemovingAProfileInAnIncognitoWindowRemembersNothing() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(L"one", L"10.0.0.1", 1080);
    Save(L"two", L"10.0.0.2", 1080);
    FakeHost host;
    Connection conn(host, true);
    conn.Load(true, 1, true);
    CHECK(conn.RemoveProfile(1));
    CHECK(host.log.empty() && conn.Snapshot().activeId == 2);
    CHECK(conn.RemoveProfile(2));
    CHECK(host.log.empty() && !conn.Snapshot().enabled && conn.Snapshot().activeId == 0);
}

}  // namespace

void ProxyconnTests() {
    ACheckAfterOffChangesNothing();
    ACheckAfterANewerOneIsIgnored();
    NoProfileIsSaidPlainly();
    ACheckSetsTheStateAndRemembersIt();
    SelectingAProfile();
    ToggleFlipsAndCancels();
    ProxyLoginsAreAnsweredTwiceAtMost();
    AnIncognitoWindowRemembersNothing();
    CurrentBuildsTheBrowserPrefs();
    LoadRepairsTheSavedChoice();
    TheToolbarGetsTheState();
    SnapshotIsTheState();
    SavingAProfileMovesTheState();
    ChangingASavedProfileStartsItsLoginsAfresh();
    RemovingAProfileMovesTheState();
    RemovingAProfileInAnIncognitoWindowRemembersNothing();
}
