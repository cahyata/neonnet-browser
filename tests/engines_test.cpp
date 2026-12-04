// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the engines module (src/engines.h). Run with: build.ps1 -Test

#include "engines.h"
#include "files.h"
#include "folder.h"
#include "test.h"

namespace {

Memory chosen;   // outlives every Load() below

std::wstring Chosen() { return chosen.texts.count(L"SearchEngine") ? chosen.texts[L"SearchEngine"] : L"(not stored)"; }

void Start(const Folder& folder, bool incognito = false) { engines::Load(folder.path, chosen, incognito); }

bool Save(const wchar_t* id, const std::wstring& name, const std::wstring& url, std::wstring* savedId = nullptr, std::string* why = nullptr) {
    std::string error;
    std::wstring saved;
    const bool ok = engines::Save(id, name, url, error, saved);
    if (savedId) *savedId = saved;
    if (why) *why = error;
    return ok;
}

void BuiltInOnes() {
    Folder folder;
    chosen = Memory();
    Start(folder);
    CHECK(engines::Current().id == L"google" && engines::Current().name == L"Google");
    CHECK(engines::Json(false).rfind("[{\"id\":\"google\",\"name\":\"Google\",\"custom\":false},{\"id\":\"duckduckgo\"", 0) == 0);
    CHECK(engines::Json(true).find("{\"id\":\"ecosia\",\"name\":\"Ecosia\",\"custom\":false,\"url\":\"https://www.ecosia.org/search?q=\"}]") != std::string::npos);
    CHECK(engines::Exists(L"bing") && !engines::Exists(L"nothing") && !engines::Exists(L""));
    CHECK(engines::Select(L"brave") && engines::Current().id == L"brave" && Chosen() == L"brave");
    CHECK(!engines::Select(L"nothing") && engines::Current().id == L"brave");
    CHECK(!engines::Remove(L"google"));
    CHECK(!Exists(folder.File(L"engines.dat")));   // choosing is no change to the user's own engines
    // a chosen engine that is gone, or was never stored
    chosen.texts[L"SearchEngine"] = L"c7";
    Start(folder);
    CHECK(engines::Current().id == L"google");
}

void OnesOfTheUsersOwn() {
    Folder folder;
    chosen = Memory();
    Start(folder);
    std::wstring id;
    CHECK(Save(L"", L"  Mine ", L"\thttps://mine.example/?q=%s ", &id) && id == L"c1");
    CHECK(engines::Current().id == L"c1" && engines::Current().name == L"Mine" && Chosen() == L"c1");   // a new one is chosen
    CHECK(Content(folder.File(L"engines.dat")) == "NEONNET-ENGINES 1\nc1\tMine\thttps://mine.example/?q=%s\n");
    CHECK(Save(L"", L"Second", L"HTTP://second.example/", &id) && id == L"c2");
    // changing one does not choose it
    CHECK(Save(L"c1", L"Renamed", L"https://renamed.example/{query}", &id) && id == L"c1" && engines::Current().id == L"c2");
    CHECK(engines::Json(true).find("{\"id\":\"c1\",\"name\":\"Renamed\",\"custom\":true,\"url\":\"https://renamed.example/{query}\"}") != std::string::npos);
    // an id no engine has: a new one
    CHECK(Save(L"c99", L"Third", L"https://third.example/", &id) && id == L"c3");
    // read back
    Start(folder);
    CHECK(engines::Current().id == L"c3" && engines::Exists(L"c1") && engines::Exists(L"c2"));
    CHECK(!Exists(folder.File(L"engines.dat.bad")));
    // removing the chosen one goes back to the first
    CHECK(engines::Remove(L"c3") && engines::Current().id == L"google" && Chosen() == L"google");
    CHECK(engines::Select(L"c2") && engines::Remove(L"c1") && engines::Current().id == L"c2");
    CHECK(!engines::Remove(L"c1"));
    CHECK(Content(folder.File(L"engines.dat")) == "NEONNET-ENGINES 1\nc2\tSecond\tHTTP://second.example/\n");
    Start(folder);
    CHECK(Save(L"", L"Next", L"https://next.example/", &id) && id == L"c3");   // after the highest there is
}

void WhatCannotBeSaved() {
    Folder folder;
    chosen = Memory();
    Start(folder);
    std::string why;
    CHECK(!Save(L"", L"", L"https://a.example/", nullptr, &why) && why == "Engine name must be 1-40 characters.");
    CHECK(!Save(L"", std::wstring(41, L'x'), L"https://a.example/") && !Save(L"", L"a\tb", L"https://a.example/"));
    CHECK(!Save(L"", L"x", L"ftp://a.example/", nullptr, &why) && why == "URL must start with https:// or http:// (use %s for query).");
    CHECK(!Save(L"", L"x", L"") && !Save(L"", L"x", L"https://a.example/\nb") && !Save(L"", L"x", L"https://" + std::wstring(500, L'a')));
    CHECK(Save(L"", std::wstring(40, L'x'), L"https://" + std::wstring(492, L'a')));
    for (int i = 1; i < 32; i++) CHECK(Save(L"", L"E" + std::to_wstring(i), L"https://e.example/"));
    CHECK(!Save(L"", L"one too many", L"https://e.example/", nullptr, &why) && why == "Maximum 32 custom search engines reached.");
    CHECK(Save(L"c1", L"still changeable", L"https://e.example/"));
}

void ResultAddresses() {
    Folder folder;
    chosen = Memory();
    Start(folder);
    CHECK(engines::SearchUrl(L"a%20b") == L"https://www.google.com/search?q=a%20b");
    CHECK(Save(L"", L"Marked", L"https://m.example/%s/again?q=%s"));
    CHECK(engines::SearchUrl(L"x") == L"https://m.example/x/again?q=x");
    CHECK(Save(L"c1", L"Braces", L"https://m.example/?q={query}&r=%s"));
    CHECK(engines::SearchUrl(L"x") == L"https://m.example/?q={query}&r=x");   // %s wins
    CHECK(engines::SearchUrl(L"%s") == L"https://m.example/?q={query}&r=%s");
    CHECK(Save(L"c1", L"Braces", L"https://m.example/?q={query}"));
    CHECK(engines::SearchUrl(L"y") == L"https://m.example/?q=y");
}

void Incognito() {
    Folder folder;
    chosen = Memory();
    CHECK(files::Write(folder.File(L"engines.dat"), "NEONNET-ENGINES 1\nc4\tKept\thttps://kept.example/\n"));
    chosen.texts[L"SearchEngine"] = L"c4";
    Start(folder, true);
    CHECK(engines::Current().id == L"c4");
    CHECK(engines::Select(L"bing") && Save(L"", L"Temporary", L"https://t.example/") && engines::Remove(L"c4"));
    CHECK(Chosen() == L"c4" && chosen.writes == 0);
    CHECK(Content(folder.File(L"engines.dat")) == "NEONNET-ENGINES 1\nc4\tKept\thttps://kept.example/\n");
}

void ADamagedFile() {
    Folder folder;
    chosen = Memory();
    const std::string damaged = "NEONNET-ENGINES 1\nc1\tGood\thttps://good.example/\nnonsense\nx2\tBad id\thttps://b.example/\n";
    CHECK(files::Write(folder.File(L"engines.dat"), damaged));
    Start(folder);
    CHECK(engines::Exists(L"c1") && !engines::Exists(L"x2"));
    CHECK(Save(L"", L"New", L"https://new.example/"));
    CHECK(Content(folder.File(L"engines.dat.bad")) == damaged);
    CHECK(Content(folder.File(L"engines.dat")) == "NEONNET-ENGINES 1\nc1\tGood\thttps://good.example/\nc2\tNew\thttps://new.example/\n");
}

// The settings page's payload, {"id","name","url"}, and what it refuses.
void APayload() {
    Folder folder;
    chosen = Memory();
    Start(folder);
    std::string error;
    std::wstring id;
    CHECK(engines::SaveFromJson("{\"name\":\"Mine\",\"url\":\"https://mine.example/?q=%s\"}", error, id));
    CHECK(id == L"c1" && engines::Current().id == L"c1" && Chosen() == L"c1");
    CHECK(!engines::SaveFromJson("not json", error, id) && error == "Invalid JSON payload.");
    CHECK(!engines::SaveFromJson("[]", error, id) && error == "Invalid JSON payload.");
    CHECK(!engines::SaveFromJson("", error, id) && error == "Invalid JSON payload.");
    CHECK(!engines::SaveFromJson("{\"name\":5,\"url\":true}", error, id) && error == "Engine name must be 1-40 characters.");
    CHECK(engines::SaveFromJson("{\"id\":\"c1\",\"name\":\"Renamed\",\"url\":\"https://renamed.example/\"}", error, id));
    CHECK(id == L"c1" && engines::Current().id == L"c1" && engines::Exists(L"c1"));
}

}  // namespace

void EnginesTests() {
    BuiltInOnes();
    OnesOfTheUsersOwn();
    WhatCannotBeSaved();
    ResultAddresses();
    Incognito();
    ADamagedFile();
    APayload();
}
