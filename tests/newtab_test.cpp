// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the newtab module (src/newtab.h). The app reads JSON with CEF; here a document is
// handed over ready made. Run with: build.ps1 -Test

#include "files.h"
#include "folder.h"
#include "newtab.h"
#include "test.h"

using newtab::Dial;
using newtab::Document;

namespace {

const char* const DEFAULTS = "[{\"title\":\"YOUTUBE\",\"url\":\"https://www.youtube.com\"},{\"title\":\"GITHUB\"";

Document found;           // what the stand-in decoder says the file holds
bool readable = true;     // false: it says the file is no JSON object
std::string asked;        // the text it was given

void Start(const Folder& folder, bool incognito = false) {
    newtab::Load(folder.path, [](const std::string& text, Document& doc) { asked = text; doc = found; return readable; }, incognito);
}

void Reset() {
    found = Document();
    readable = true;
    asked.clear();
}

bool Has(const std::string& part) { return newtab::Json().find(part) != std::string::npos; }

void ANewProfile() {
    Folder folder;
    Reset();
    Start(folder);
    CHECK(newtab::Json().rfind(std::string("{\"incognito\":false,\"note\":\"\",\"dials\":") + DEFAULTS, 0) == 0);
    CHECK(asked.empty() && !Exists(folder.File(L"newtab.dat")));
}

void SavingAndReading() {
    Folder folder;
    Reset();
    Start(folder);
    newtab::SetNote(L"one\n\"two\" <b>");
    std::string error;
    CHECK(newtab::SetDials({ { L"  spaced ", L" https://s.example/ " }, { L"", L"HTTP://upper.example/" }, { std::wstring(80, L't'), L"file:///C:/x" } }, error));
    const std::string saved = Content(folder.File(L"newtab.dat"));
    CHECK(saved == "{\"note\":\"one\\u000a\\\"two\\\" \\u003cb>\",\"dials\":[{\"title\":\"spaced\",\"url\":\"https://s.example/\"},"
                   "{\"title\":\"HTTP://upper.example/\",\"url\":\"HTTP://upper.example/\"},{\"title\":\"" + std::string(60, 't') + "\",\"url\":\"file:///C:/x\"}]}\n");
    found.hasNote = found.hasDials = true;
    found.note = L"read back";
    found.dials = { { L"A", L"https://a.example/" } };
    Start(folder);
    CHECK(asked == saved);
    CHECK(newtab::Json() == "{\"incognito\":false,\"note\":\"read back\",\"dials\":[{\"title\":\"A\",\"url\":\"https://a.example/\"}]}");
    newtab::SetNote(L"again");
    CHECK(!Exists(folder.File(L"newtab.dat.bad")));
    // a list that is there but empty stays empty
    found.dials.clear();
    Start(folder);
    CHECK(Has("\"dials\":[]"));
}

void WhatThePageSends() {
    Folder folder;
    Reset();
    Start(folder);
    std::string error;
    CHECK(!newtab::SetDials({ { L"ok", L"https://ok.example/" }, { L"x", L"ftp://x" } }, error));
    CHECK(error == "URL must start with http://, https://, or file:///." && Has(DEFAULTS) && !Exists(folder.File(L"newtab.dat")));
    CHECK(!newtab::SetDials({ { L"x", L"" } }, error) && !newtab::SetDials({ { L"x", L"https://a.example/\nb" } }, error));
    CHECK(!newtab::SetDials({ { L"x", L"https://" + std::wstring(1024, L'a') } }, error));
    std::vector<Dial> many;
    for (int i = 0; i < 20; i++) many.push_back({ L"d" + std::to_wstring(i), L"https://d.example/" });
    many.push_back({ L"never looked at", L"ftp://x" });
    CHECK(newtab::SetDials(many, error) && Has("\"d17\"") && !Has("\"d18\""));
    newtab::SetNote(std::wstring(70000, L'n'));
    CHECK(Has("\"" + std::string(65536, 'n') + "\""));
    CHECK(!Has(std::string(65537, 'n')));
    newtab::ResetDials();
    CHECK(Has(DEFAULTS) && Has(std::string(100, 'n')));   // the note stays
}

void Incognito() {
    Folder folder;
    Reset();
    CHECK(files::Write(folder.File(L"newtab.dat"), "kept"));
    found.hasNote = true;
    found.note = L"from the normal window";
    Start(folder, true);
    CHECK(newtab::Json().rfind("{\"incognito\":true,\"note\":\"from the normal window\"", 0) == 0);
    newtab::SetNote(L"temporary");
    newtab::ResetDials();
    CHECK(Has("temporary") && Content(folder.File(L"newtab.dat")) == "kept");
}

// What the file says and NeonNet does not keep: the file is copied aside before it is replaced.
void WhatIsNotKept(const char* what, void (*change)(Document&), bool readableFile = true) {
    Folder folder;
    Reset();
    readable = readableFile;
    found.hasNote = found.hasDials = true;
    change(found);
    CHECK(files::Write(folder.File(L"newtab.dat"), what));
    Start(folder);
    newtab::SetNote(L"new");
    CHECK(Content(folder.File(L"newtab.dat.bad")) == what);
}

void ADamagedFile() {
    WhatIsNotKept("no object", [](Document&) {}, false);
    WhatIsNotKept("more in it", [](Document& d) { d.complete = false; });
    WhatIsNotKept("a long note", [](Document& d) { d.note.assign(65537, L'n'); });
    WhatIsNotKept("a bad link", [](Document& d) { d.dials = { { L"x", L"ftp://x" } }; });
    WhatIsNotKept("a long title", [](Document& d) { d.dials = { { std::wstring(61, L't'), L"https://t.example/" } }; });
    WhatIsNotKept("too many", [](Document& d) { d.dials.assign(19, { L"x", L"https://x.example/" }); });
}

}  // namespace

void NewTabTests() {
    ANewProfile();
    SavingAndReading();
    WhatThePageSends();
    Incognito();
    ADamagedFile();
}
