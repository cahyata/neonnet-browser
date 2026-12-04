// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the newtab module (src/newtab.h). Load() takes the decoder, so the tests hand it a
// document ready made where that is simpler; what the page sends goes through the module's own
// Decode(). Run with: build.ps1 -Test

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

// The document rule: it is complete only when it holds "note", "dials" or both, each of the type
// its name says, and nothing else.
void WhatMakesADocumentComplete() {
    Document d;
    CHECK(newtab::Decode("{\"note\":\"hi\",\"dials\":[]}", d));
    CHECK(d.complete && d.hasNote && d.note == L"hi" && d.hasDials && d.dials.empty());
    // a key that is not ours: the rest is still read, but the document is not complete
    d = Document();
    CHECK(newtab::Decode("{\"note\":\"hi\",\"dials\":[],\"more\":1}", d) && !d.complete && d.hasNote && d.note == L"hi");
    // a note that is not text is read as empty, and is no note the page asked for
    d = Document();
    CHECK(newtab::Decode("{\"note\":5}", d) && !d.complete && d.hasNote && d.note.empty());
    // "dials" that are not a list are absent, and make the document incomplete
    d = Document();
    CHECK(newtab::Decode("{\"dials\":{}}", d) && !d.complete && !d.hasDials);
    // an entry that is not an object is left out and makes the document incomplete
    d = Document();
    CHECK(newtab::Decode("{\"dials\":[1,{\"title\":\"t\",\"url\":\"https://a.example/\"}]}", d) && !d.complete);
    CHECK(d.hasDials && d.dials.size() == 1 && d.dials[0].title == L"t" && d.dials[0].url == L"https://a.example/");
    // a title or url that is not text is empty, and that alone is no reason to call it incomplete
    d = Document();
    CHECK(newtab::Decode("{\"dials\":[{\"title\":1,\"url\":true}]}", d) && d.complete && d.dials.size() == 1);
    CHECK(d.dials.size() == 1 && d.dials[0].title.empty() && d.dials[0].url.empty());
    // one key alone, and none at all
    d = Document();
    CHECK(newtab::Decode("{\"note\":\"x\"}", d) && d.complete && d.hasNote && !d.hasDials);
    d = Document();
    CHECK(newtab::Decode("{\"dials\":[]}", d) && d.complete && d.hasDials && !d.hasNote);
    d = Document();
    CHECK(newtab::Decode("{}", d) && d.complete && !d.hasNote && !d.hasDials);
    // not an object, and not JSON at all
    d = Document();
    CHECK(!newtab::Decode("[]", d) && !newtab::Decode("{\"note\":", d) && !newtab::Decode("", d));
}

// The page's payloads, and a file read with the real decoder.
void ThePagesPayload() {
    Folder folder;
    Reset();
    Start(folder);
    CHECK(newtab::SaveNoteFromJson("{\"note\":\"hello\",\"dials\":[]}"));
    CHECK(Has("\"note\":\"hello\"") && Content(folder.File(L"newtab.dat")).find("\"note\":\"hello\"") != std::string::npos);
    CHECK(!newtab::SaveNoteFromJson("{}") && !newtab::SaveNoteFromJson("[]"));
    std::string error;
    CHECK(newtab::SaveDialsFromJson("{\"dials\":[{\"title\":\"A\",\"url\":\"https://a.example/\"}]}", error));
    CHECK(Has("{\"title\":\"A\",\"url\":\"https://a.example/\"}"));
    CHECK(!newtab::SaveDialsFromJson("[]", error) && error == "Invalid JSON payload.");
    CHECK(!newtab::SaveDialsFromJson("{\"note\":\"x\"}", error) && error == "Missing dials list.");
    CHECK(!newtab::SaveDialsFromJson("{\"dials\":\"no\"}", error) && error == "Missing dials list.");
    CHECK(!newtab::SaveDialsFromJson("{\"dials\":[{\"title\":\"x\",\"url\":\"ftp://x\"}]}", error) &&
          error == "URL must start with http://, https://, or file:///.");

    // a saved file, read by the module's own decoder
    CHECK(files::Write(folder.File(L"newtab.dat"),
                       "{\"note\":\"saved\",\"dials\":[{\"title\":\"A\",\"url\":\"https://a.example/\"}]}"));
    newtab::Load(folder.path, newtab::Decode, false);
    CHECK(Has("\"note\":\"saved\"") && Has("{\"title\":\"A\",\"url\":\"https://a.example/\"}"));
    // one key too many: read, but copied aside before it is replaced
    CHECK(files::Write(folder.File(L"newtab.dat"), "{\"note\":\"x\",\"more\":1}"));
    newtab::Load(folder.path, newtab::Decode, false);
    newtab::SetNote(L"new");
    CHECK(Content(folder.File(L"newtab.dat.bad")) == "{\"note\":\"x\",\"more\":1}");
}

}  // namespace

void NewTabTests() {
    ANewProfile();
    SavingAndReading();
    WhatThePageSends();
    Incognito();
    ADamagedFile();
    WhatMakesADocumentComplete();
    ThePagesPayload();
}
