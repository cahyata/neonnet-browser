// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the proxies module (src/proxies.h). Run with: build.ps1 -Test

#include "files.h"
#include "folder.h"
#include "proxies.h"
#include "secrets.h"
#include "test.h"

using proxies::Profile;

namespace {

std::string File(const Folder& folder) { return Content(folder.File(L"proxies.dat")); }

Profile Wanted() {
    Profile p;
    p.name = L"local";
    p.scheme = L"socks5";
    p.host = L"127.0.0.1";
    p.port = 9050;
    return p;
}

int Save(const Profile& p, const wchar_t* password = L"", bool keep = false, std::string* why = nullptr) {
    std::string error;
    int id = -1;
    const bool ok = proxies::Save(p, password, keep, error, id);
    if (why) *why = error;
    return ok ? id : 0;
}

std::wstring Password(int id) {
    std::wstring password;
    return proxies::Password(id, password) ? password : L"(none)";
}

void WhoIsAsking() {
    Profile p = Wanted();   // 127.0.0.1:9050
    CHECK(proxies::IsServer(p, L"127.0.0.1", 9050) && proxies::IsServer(p, L"127.0.0.1", 0));
    CHECK(!proxies::IsServer(p, L"127.0.0.1", 9051) && !proxies::IsServer(p, L"127.0.0.2", 9050) && !proxies::IsServer(p, L"", 9050));
    p.host = L"Proxy.Example";
    CHECK(proxies::IsServer(p, L"proxy.example", 9050) && !proxies::IsServer(p, L"proxy.example.org", 9050) && !proxies::IsServer(p, L"example", 9050));
    // the engine names an IPv6 server with brackets, the user may type it without
    p.host = L"::1";
    CHECK(proxies::IsServer(p, L"[::1]", 9050) && proxies::IsServer(p, L"::1", 9050) && !proxies::IsServer(p, L"[::2]", 9050));
    p.host = L"[FE80::1]";
    CHECK(proxies::IsServer(p, L"[fe80::1]", 9050) && proxies::IsServer(p, L"fe80::1", 9050));
    p.host = L"[]";
    CHECK(!proxies::IsServer(p, L"", 9050));
}

void ANewProfile() {
    Folder folder;
    CHECK(!proxies::Load(folder.path, false));
    CHECK(File(folder) == "NEONNET-PROXIES 1\n" && proxies::Empty() && proxies::List().empty());
    CHECK(proxies::SettingsJson() == "[]" && proxies::ToolbarJson() == "[]");
    CHECK(proxies::Load(folder.path, false) && !Exists(folder.File(L"proxies.dat.bad")));
}

void SavingAndReading() {
    Folder folder;
    proxies::Load(folder.path, false);
    Profile p = Wanted();
    p.name = L"  with login ";
    p.scheme = L"HTTPS";
    p.host = L"\thost.example ";
    p.user = L" me ";
    p.bypass = L" *.local ";
    CHECK(Save(p, L"sécret") == 1);
    CHECK(Save(Wanted()) == 2);
    Profile found;
    CHECK(proxies::Find(1, found) && found.name == L"with login" && found.scheme == L"https" && found.host == L"host.example" &&
          found.user == L"me" && found.bypass == L"*.local" && found.port == 9050 && found.hasPassword);
    CHECK(Password(1) == L"sécret" && Password(2) == L"(none)" && Password(3) == L"(none)" && !proxies::Find(3, found));
    CHECK(File(folder).find("secret") == std::string::npos && File(folder).find("example") == std::string::npos);
    CHECK(proxies::Load(folder.path, false));
    CHECK(proxies::List().size() == 2 && proxies::List()[1].id == 2 && Password(1) == L"sécret");
    CHECK(proxies::SettingsJson() == "[{\"id\":1,\"name\":\"with login\",\"scheme\":\"https\",\"host\":\"host.example\",\"port\":9050,\"user\":\"me\",\"hasPass\":true,\"bypass\":\"*.local\"},"
                                     "{\"id\":2,\"name\":\"local\",\"scheme\":\"socks5\",\"host\":\"127.0.0.1\",\"port\":9050,\"user\":\"\",\"hasPass\":false,\"bypass\":\"\"}]");
    CHECK(proxies::ToolbarJson() == "[{\"id\":1,\"name\":\"with login\",\"scheme\":\"https\",\"host\":\"host.example\",\"port\":9050,\"hasAuth\":true},"
                                    "{\"id\":2,\"name\":\"local\",\"scheme\":\"socks5\",\"host\":\"127.0.0.1\",\"port\":9050,\"hasAuth\":false}]");
    CHECK(!Exists(folder.File(L"proxies.dat.bad")));
    // changing: the password stays, is replaced, or goes
    Profile changed = Wanted();
    changed.id = 1;
    changed.name = L"changed";
    CHECK(Save(changed, L"", true) == 1 && Password(1) == L"sécret" && proxies::List().size() == 2 && proxies::List()[0].name == L"changed");
    CHECK(Save(changed, L"other", true) == 1 && Password(1) == L"other");
    CHECK(Save(changed, L"", false) == 1 && Password(1) == L"(none)");
    CHECK(proxies::Find(1, found) && !found.hasPassword);
    // a number no profile has: a new one, with a number of its own
    changed.id = 99;
    CHECK(Save(changed, L"", true) == 3 && Password(3) == L"(none)");
    CHECK(proxies::Remove(2) && !proxies::Remove(2) && !proxies::Remove(99) && proxies::List().size() == 2);
    proxies::Load(folder.path, false);
    CHECK(proxies::List().size() == 2 && Save(Wanted()) == 4);
}

void WhatCannotBeSaved() {
    Folder folder;
    proxies::Load(folder.path, false);
    auto refused = [](void (*change)(Profile&), const char* reason) {
        Profile p = Wanted();
        change(p);
        std::string why;
        return Save(p, L"", false, &why) == 0 && why == reason;
    };
    CHECK(refused([](Profile& p) { p.name = L"  "; }, "Profile name must be 1-40 characters."));
    CHECK(refused([](Profile& p) { p.name.assign(41, L'x'); }, "Profile name must be 1-40 characters."));
    CHECK(refused([](Profile& p) { p.name = L"a\tb"; }, "Profile name must be 1-40 characters."));
    CHECK(refused([](Profile& p) { p.scheme = L"socks4"; }, "Protocol must be SOCKS5, HTTPS, or HTTP."));
    for (auto change : { +[](Profile& p) { p.host.clear(); }, +[](Profile& p) { p.host = L"a b"; }, +[](Profile& p) { p.host = L"a/b"; },
                         +[](Profile& p) { p.host = L"u@h"; }, +[](Profile& p) { p.host.assign(254, L'h'); } })
        CHECK(refused(change, "Enter a valid proxy hostname or IP address."));
    CHECK(refused([](Profile& p) { p.port = 0; }, "Port must be between 1 and 65535."));
    CHECK(refused([](Profile& p) { p.port = 65536; }, "Port must be between 1 and 65535."));
    CHECK(refused([](Profile& p) { p.user.assign(129, L'u'); }, "Invalid username or bypass list."));
    CHECK(refused([](Profile& p) { p.bypass.assign(501, L'b'); }, "Invalid username or bypass list."));
    CHECK(refused([](Profile& p) { p.bypass = L"a\"b"; }, "Quotes are not allowed in bypass list."));
    CHECK(refused([](Profile& p) { p.bypass = L"a'b"; }, "Quotes are not allowed in bypass list."));
    CHECK(proxies::Empty());
    for (int i = 0; i < 64; i++) CHECK(Save(Wanted()) != 0);
    std::string why;
    CHECK(Save(Wanted(), L"", false, &why) == 0 && why == "Maximum 64 proxy profiles reached.");
    Profile first = Wanted();
    first.id = 1;
    CHECK(Save(first) == 1);   // still changeable
}

void Incognito() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(Wanted(), L"kept");
    const std::string before = File(folder);
    CHECK(proxies::Load(folder.path, true) && proxies::List().size() == 1 && Password(1) == L"kept");
    CHECK(Save(Wanted()) == 2 && proxies::Remove(1) && File(folder) == before);
    Folder empty;
    CHECK(!proxies::Load(empty.path, true) && !Exists(empty.File(L"proxies.dat")));
}

void WhatCannotBeDecryptedStays() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(Wanted());
    const std::string foreign = "P\t7\tAAECAwQFBgc=\tAAECAwQFBgc=";
    CHECK(files::Write(folder.File(L"proxies.dat"), File(folder) + foreign + "\n"));
    proxies::Load(folder.path, false);
    CHECK(proxies::List().size() == 1);
    CHECK(Save(Wanted()) == 8);   // 7 is taken
    CHECK(proxies::Remove(1) && !proxies::Remove(7));
    CHECK(File(folder).find("\n" + foreign + "\n") != std::string::npos && !Exists(folder.File(L"proxies.dat.bad")));
}

void ADamagedFile() {
    Folder folder;
    std::string meta, odd;
    CHECK(secrets::Protect("name\x1fgopher\x1fhost\x1f" "70\x1f\x1f", meta));
    odd = "P\t1\t" + secrets::Encode(meta) + "\t";
    const std::string damaged = "NEONNET-PROXIES 1\nnonsense\n" + odd + "\n";
    CHECK(files::Write(folder.File(L"proxies.dat"), damaged));
    CHECK(proxies::Load(folder.path, false) && proxies::Empty());
    CHECK(Save(Wanted()) == 1);
    CHECK(Content(folder.File(L"proxies.dat.bad")) == damaged);
}

void AFileThatCannotBeRead() {
    Folder folder;
    proxies::Load(folder.path, false);
    Save(Wanted());
    const std::string before = File(folder);
    {
        Held held(folder.File(L"proxies.dat"));
        CHECK(proxies::Load(folder.path, false) && proxies::Empty());
    }
    Save(Wanted());
    CHECK(File(folder) == before);
}

// The settings page's profile: every key it leaves out is empty, and "port" is 0 unless it is an
// integer, as CefDictionaryValue::GetInt() said.
void APayload() {
    Profile p;
    std::wstring pass;
    bool keep = false;
    std::string error;
    CHECK(proxies::DecodeProfile("{\"id\":7,\"name\":\"local\",\"scheme\":\"socks5\",\"host\":\"127.0.0.1\",\"port\":9050,"
                                 "\"user\":\"u\",\"bypass\":\"b\",\"pass\":\"secret\",\"keepPass\":true}",
                                 p, pass, keep, error));
    CHECK(p.id == 7 && p.name == L"local" && p.scheme == L"socks5" && p.host == L"127.0.0.1" && p.port == 9050);
    CHECK(p.user == L"u" && p.bypass == L"b" && pass == L"secret" && keep);
    CHECK(!p.hasPassword);   // Save() decides that, from the password it is given

    p = Profile();
    pass = L"?";
    keep = true;
    CHECK(proxies::DecodeProfile("{}", p, pass, keep, error));
    CHECK(p.id == 0 && p.name.empty() && p.host.empty() && p.port == 0 && pass.empty() && !keep);
    CHECK(proxies::DecodeProfile("{\"port\":8080.0,\"keepPass\":1}", p, pass, keep, error) && p.port == 0 && !keep);
    CHECK(!proxies::DecodeProfile("not json", p, pass, keep, error) && error == "Invalid JSON payload.");
    CHECK(!proxies::DecodeProfile("[]", p, pass, keep, error) && error == "Invalid JSON payload.");

    // what it reads, Save() keeps
    Folder folder;
    proxies::Load(folder.path, false);
    p = Profile();
    CHECK(proxies::DecodeProfile("{\"name\":\"decoded\",\"scheme\":\"http\",\"host\":\"proxy.example\",\"port\":3128}",
                                 p, pass, keep, error));
    int id = 0;
    CHECK(proxies::Save(p, pass, keep, error, id) && id == 1);
    Profile stored;
    CHECK(proxies::Find(1, stored) && stored.name == L"decoded" && stored.scheme == L"http" && stored.port == 3128);
}

}  // namespace

void ProxiesTests() {
    WhoIsAsking();
    ANewProfile();
    SavingAndReading();
    WhatCannotBeSaved();
    Incognito();
    WhatCannotBeDecryptedStays();
    ADamagedFile();
    AFileThatCannotBeRead();
    APayload();
}
