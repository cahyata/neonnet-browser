// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the permissions module (src/permissions.h). Run with: build.ps1 -Test

#include "files.h"
#include "folder.h"
#include "permissions.h"
#include "test.h"

using namespace permissions;

namespace {

std::vector<std::wstring> heard;   // "origin key answer"

void Start(const Folder& folder, bool incognito = false) {
    heard.clear();
    Load(folder.path, incognito, [](const std::wstring& origin, const std::wstring& key, int answer) {
        heard.push_back(origin + L" " + (key.empty() ? L"*" : key) + L" " + std::to_wstring(answer));
    });
}

std::string File(const Folder& folder) { return Content(folder.File(L"sitepermissions.txt")); }

const wchar_t* const SITE = L"https://a.example";

void TheTable() {
    CHECK(std::wstring(About(Kind::Location).key) == L"location" && std::wstring(About(Kind::Other).key) == L"other");
    CHECK(Find(L"camera") && Find(L"camera")->kind == Kind::Camera && std::wstring(Find(L"camera")->ask) == L"use your camera");
    CHECK(!Find(L"Camera") && !Find(L"") && !Find(L"nothing"));
    for (int i = 0; i < (int)Kind::Count; i++) CHECK(Find(About((Kind)i).key) == &About((Kind)i));   // no key twice
}

void WhatAnOriginIs() {
    for (const wchar_t* ok : { L"https://a.example", L"http://a.example:8080", L"http://127.0.0.1" }) CHECK(ValidOrigin(ok));
    for (const wchar_t* no : { L"https://a.example/", L"https://a.example/page", L"ftp://a.example", L"file:///C:/x", L"a.example", L"https://a b.example", L"http://x", L"" })
        CHECK(!ValidOrigin(no));
    CHECK(!ValidOrigin(L"https://" + std::wstring(300, L'a')));
}

void AnswersAreKept() {
    Folder folder;
    Start(folder);
    CHECK(Get(SITE, L"camera") == ASK && All().empty() && heard.empty());
    Set(SITE, L"camera", ALLOW);
    Set(SITE, L"popups", BLOCK);
    Set(L"http://b.example", L"midi", BLOCK);
    CHECK(Get(SITE, L"camera") == ALLOW && Get(SITE, L"popups") == BLOCK && Get(SITE, L"location") == ASK);
    CHECK(heard.size() == 3 && heard[0] == L"https://a.example camera 1" && heard[2] == L"http://b.example midi 2");
    CHECK(File(folder) == "NEONNET-SITEPERMS 1\nhttp://b.example\tmidi\t2\nhttps://a.example\tcamera\t1\nhttps://a.example\tpopups\t2\n");
    Start(folder);
    CHECK(heard.empty());   // reading is no change
    CHECK(Get(SITE, L"popups") == BLOCK && All().size() == 3 && All()[0].origin == L"http://b.example" && All()[0].key == L"midi" && All()[0].value == BLOCK);
    CHECK(!Exists(folder.File(L"sitepermissions.txt.bad")));
    Set(SITE, L"camera", ASK);
    CHECK(Get(SITE, L"camera") == ASK && heard.back() == L"https://a.example camera 0");
}

void TakingThemBack() {
    Folder folder;
    Start(folder);
    Set(SITE, L"camera", ALLOW);
    Set(SITE, L"popups", BLOCK);
    Set(L"https://b.example", L"camera", ALLOW);
    heard.clear();
    Reset(SITE);
    CHECK(Get(SITE, L"popups") == ASK && Get(L"https://b.example", L"camera") == ALLOW);
    CHECK(heard.size() == 1 && heard[0] == L"https://a.example * 0");
    Reset(L"https://never.example");   // nothing there: still told, so that the browser forgets too
    CHECK(heard.size() == 2);
    Set(SITE, L"midi", ALLOW);
    heard.clear();
    Clear();
    CHECK(All().empty() && heard.size() == 2 && heard[0] == L"https://a.example * 0" && heard[1] == L"https://b.example * 0");
    CHECK(!Exists(folder.File(L"sitepermissions.txt")));   // no answers, no file
    // the last answer taken back removes the file too
    Set(SITE, L"camera", ALLOW);
    Set(SITE, L"camera", ASK);
    CHECK(!Exists(folder.File(L"sitepermissions.txt")));
}

void WhatThePagesGet() {
    Folder folder;
    Start(folder);
    CHECK(ListJson() == "{\"sites\":[]}");
    const std::string bare = SiteJson(SITE);
    CHECK(bare.rfind("[{\"k\":\"location\",\"l\":\"Location\",\"v\":0},{\"k\":\"camera\"", 0) == 0);
    CHECK(bare.find("\"sensors\"") != std::string::npos && bare.find("\"midi\"") == std::string::npos);
    Set(SITE, L"midi", BLOCK);
    Set(SITE, L"location", ALLOW);
    CHECK(SiteJson(SITE).find("{\"k\":\"midi\",\"l\":\"MIDI devices\",\"v\":2}]") != std::string::npos);
    // listed in the order of the table, not of the keys
    CHECK(ListJson() == "{\"sites\":[{\"origin\":\"https://a.example\",\"perms\":[{\"k\":\"location\",\"l\":\"Location\",\"v\":1},"
                        "{\"k\":\"midi\",\"l\":\"MIDI devices\",\"v\":2}]}]}");
}

void Incognito() {
    Folder folder;
    CHECK(files::Write(folder.File(L"sitepermissions.txt"), "NEONNET-SITEPERMS 1\nhttps://a.example\tcamera\t1\n"));
    Start(folder, true);
    CHECK(Get(SITE, L"camera") == ASK);
    Set(SITE, L"camera", BLOCK);
    CHECK(Get(SITE, L"camera") == BLOCK && heard.size() == 1);
    Clear();
    CHECK(File(folder) == "NEONNET-SITEPERMS 1\nhttps://a.example\tcamera\t1\n");
}

void WhatCannotBeRead() {
    Folder folder;
    const std::string damaged = "NEONNET-SITEPERMS 1\nhttps://a.example\tcamera\t1\nhttps://a.example\tflying\t1\n"
                                "https://a.example/page\tcamera\t1\nhttps://a.example\tmidi\t7\n";
    CHECK(files::Write(folder.File(L"sitepermissions.txt"), damaged));
    Start(folder);
    CHECK(All().size() == 1);
    Set(L"file://", L"camera", ALLOW);   // kept in memory, never written: it would not be read back
    CHECK(Get(L"file://", L"camera") == ALLOW);
    CHECK(File(folder) == "NEONNET-SITEPERMS 1\nhttps://a.example\tcamera\t1\n");
    CHECK(Content(folder.File(L"sitepermissions.txt.bad")) == damaged);
}

}  // namespace

void PermissionsTests() {
    TheTable();
    WhatAnOriginIs();
    AnswersAreKept();
    TakingThemBack();
    WhatThePagesGet();
    Incognito();
    WhatCannotBeRead();
}
