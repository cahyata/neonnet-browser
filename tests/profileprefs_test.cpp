// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the profileprefs module (src/profileprefs.h). Run with: build.ps1 -Test

#include "profileprefs.h"
#include "files.h"
#include "folder.h"
#include "test.h"
#include <windows.h>

using profileprefs::Outcome;

namespace {

Outcome Run(std::string& text) { return profileprefs::BlockExternalExtensions(text); }

void AnEmptyFileGetsTheMinimalPrefs() {
    std::string a = "", b = "  \r\n";
    CHECK(Run(a) == Outcome::Changed && a == "{\"extensions\":{\"block_external_extensions\":true}}");
    CHECK(Run(b) == Outcome::Changed && b == "{\"extensions\":{\"block_external_extensions\":true}}");
}

void ChromiumsOwnFileKeepsEveryOtherByte() {
    // compact, as Chromium writes it, with strings that hold braces, quotes and escapes
    std::string t = "{\"a\":{\"x\":\"}{\\\"\\\\\"},\"extensions\":{\"settings\":{\"k\":[1,2,{\"z\":true}]},\"ui\":{}},\"zz\":null}";
    const std::string before = t;
    CHECK(Run(t) == Outcome::Changed);
    CHECK(t == "{\"a\":{\"x\":\"}{\\\"\\\\\"},\"extensions\":{\"block_external_extensions\":true,\"settings\":{\"k\":[1,2,{\"z\":true}]},\"ui\":{}},\"zz\":null}");
    CHECK(Run(t) == Outcome::Already);   // and a second time changes nothing
    // taking the pref out again gives the file back byte for byte
    const std::string pref = "\"block_external_extensions\":true,";
    t.erase(t.find(pref), pref.size());
    CHECK(t == before);
}

void NoExtensionsObjectIsAdded() {
    std::string t = "{\"a\":1}";
    CHECK(Run(t) == Outcome::Changed && t == "{\"extensions\":{\"block_external_extensions\":true},\"a\":1}");
    std::string e = "{}";
    CHECK(Run(e) == Outcome::Changed && e == "{\"extensions\":{\"block_external_extensions\":true}}");
    std::string w = "  { }\n";
    CHECK(Run(w) == Outcome::Changed && w == "  {\"extensions\":{\"block_external_extensions\":true} }\n");
}

void AnEmptyExtensionsObjectGetsTheMember() {
    std::string t = "{\"extensions\":{}}";
    CHECK(Run(t) == Outcome::Changed && t == "{\"extensions\":{\"block_external_extensions\":true}}");
}

void AFalseOrOtherValueBecomesTrue() {
    std::string f = "{\"extensions\":{\"block_external_extensions\":false,\"x\":1}}";
    CHECK(Run(f) == Outcome::Changed && f == "{\"extensions\":{\"block_external_extensions\":true,\"x\":1}}");
    std::string s = "{\"extensions\":{\"block_external_extensions\":\"yes\"}}";
    CHECK(Run(s) == Outcome::Changed && s == "{\"extensions\":{\"block_external_extensions\":true}}");
    std::string a = "{\"extensions\":{\"block_external_extensions\" : true }}";
    CHECK(Run(a) == Outcome::Already && a == "{\"extensions\":{\"block_external_extensions\" : true }}");
}

void TheKeyOnlyCountsWhereItBelongs() {
    // the same member name somewhere else, or a longer name, is not the pref
    std::string t = "{\"other\":{\"extensions\":{\"block_external_extensions\":true}},\"extensions\":{\"my_block_external_extensions\":true}}";
    CHECK(Run(t) == Outcome::Changed);
    CHECK(t == "{\"other\":{\"extensions\":{\"block_external_extensions\":true}},\"extensions\":{\"block_external_extensions\":true,\"my_block_external_extensions\":true}}");
}

void WhatIsNotOneObjectIsLeftAlone() {
    const char* bad[] = {"[]", "\"x\"", "{", "{\"a\":1", "{\"a\":}", "{\"a\" 1}", "{\"a\":1} {}", "{\"extensions\":3}", "{\"extensions\":[]}", "garbage",
                         "{\"a\":\"unterminated}", "{\"extensions\":{\"b\":1,}}"};
    for (const char* b : bad) {
        std::string t = b;
        CHECK(Run(t) == Outcome::Unreadable);
        CHECK(t == b);
    }
}

// The file in a profile folder: missing, there, damaged.
void TheFileIsWrittenInAFolder() {
    const Folder folder;
    const std::wstring path = folder.path + L"\\Preferences";
    CHECK(profileprefs::BlockExternalExtensionsIn(folder.path) == profileprefs::Result::Written);
    CHECK(Content(path) == "{\"extensions\":{\"block_external_extensions\":true}}");
    CHECK(profileprefs::BlockExternalExtensionsIn(folder.path) == profileprefs::Result::Already);
    CHECK(!Exists(path + L".tmp"));

    CHECK(files::Write(path, "{\"a\":1,\"extensions\":{\"x\":2}}"));
    CHECK(profileprefs::BlockExternalExtensionsIn(folder.path) == profileprefs::Result::Written);
    CHECK(Content(path) == "{\"a\":1,\"extensions\":{\"block_external_extensions\":true,\"x\":2}}");

    CHECK(files::Write(path, "not json at all"));
    CHECK(profileprefs::BlockExternalExtensionsIn(folder.path) == profileprefs::Result::Skipped);
    CHECK(Content(path) == "not json at all");
}

void TheFoldersAboveAreMade() {
    const Folder folder;
    const std::wstring deep = folder.path + L"\\Profile\\Default";
    CHECK(profileprefs::BlockExternalExtensionsIn(deep) == profileprefs::Result::Written);
    CHECK(Content(deep + L"\\Preferences") == "{\"extensions\":{\"block_external_extensions\":true}}");
    DeleteFileW((deep + L"\\Preferences").c_str());
    RemoveDirectoryW(deep.c_str());
    RemoveDirectoryW((folder.path + L"\\Profile").c_str());
}

}  // namespace

void ProfilePrefsTests() {
    AnEmptyFileGetsTheMinimalPrefs();
    ChromiumsOwnFileKeepsEveryOtherByte();
    NoExtensionsObjectIsAdded();
    AnEmptyExtensionsObjectGetsTheMember();
    AFalseOrOtherValueBecomesTrue();
    TheKeyOnlyCountsWhereItBelongs();
    WhatIsNotOneObjectIsLeftAlone();
    TheFileIsWrittenInAFolder();
    TheFoldersAboveAreMade();
}
