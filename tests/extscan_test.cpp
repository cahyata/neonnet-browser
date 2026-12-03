// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extscan module (src/extscan.h): the files of a profile folder, read for extlist.
// They build a small profile in the temp folder. Run with: build.ps1 -Test

#include "extscan.h"
#include "files.h"
#include "test.h"
#include <windows.h>

namespace {

const std::wstring ID = L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

std::wstring TestProfile() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    return std::wstring(temp) + L"neonnet-extscan-" + std::to_wstring(GetCurrentProcessId());
}

void Dir(const std::wstring& path) { CreateDirectoryW(path.c_str(), nullptr); }

// Removes what the tests made, folders last. A name that is not there is skipped.
void Clean(const std::vector<std::wstring>& files, const std::vector<std::wstring>& dirs) {
    for (const auto& f : files) DeleteFileW(f.c_str());
    for (const auto& d : dirs) RemoveDirectoryW(d.c_str());
}

std::string Prefs(const std::wstring& id) {
    const std::string i(id.begin(), id.end());
    return "{\"extensions\":{\"settings\":{\"" + i + "\":{\"location\":1,\"disable_reasons\":[],\"from_webstore\":true}}}}";
}

void ListsWhatTheProfileHolds() {
    const std::wstring root = TestProfile(), def = root + L"\\Default", ext = def + L"\\Extensions";
    const std::wstring idDir = ext + L"\\" + ID, v1 = idDir + L"\\1.0_0", v2 = idDir + L"\\1.2_0";
    const std::wstring loc = v2 + L"\\_locales", en = loc + L"\\en";
    for (const auto& d : { root, def, ext, idDir, v1, v2, loc, en }) Dir(d);

    CHECK(files::Write(def + L"\\Secure Preferences", Prefs(ID)));
    CHECK(files::Write(v1 + L"\\manifest.json", "{\"name\":\"Old\",\"version\":\"1.0\"}"));
    CHECK(files::Write(v2 + L"\\manifest.json",
                       "{\"name\":\"__MSG_title__\",\"version\":\"1.2\",\"action\":{\"default_popup\":\"p.html\"}}"));
    CHECK(files::Write(en + L"\\messages.json", "{\"title\":{\"message\":\"Nice One\"}}"));

    const auto got = extscan::Installed(root);
    CHECK(got.size() == 1);
    if (got.size() == 1) {
        CHECK(got[0].id == ID);
        CHECK(got[0].name == L"Nice One");      // the newest folder, with its own messages
        CHECK(got[0].version == L"1.2");
        CHECK(got[0].enabled && got[0].hasPopup && got[0].popupPage == L"p.html");
    }

    // The preferences name no such extension: its folder alone does not list it.
    CHECK(files::Write(def + L"\\Secure Preferences", "{\"extensions\":{\"settings\":{}}}"));
    CHECK(extscan::Installed(root).empty());

    // Preferences nobody can read: nothing is listed, and nothing crashes.
    CHECK(files::Write(def + L"\\Secure Preferences", "not json"));
    CHECK(extscan::Installed(root).empty());

    Clean({ def + L"\\Secure Preferences", def + L"\\Secure Preferences.tmp", v1 + L"\\manifest.json", v2 + L"\\manifest.json", en + L"\\messages.json" },
          { en, loc, v1, v2, idDir, ext, def, root });
}

void AMissingProfileHasNoExtensions() {
    CHECK(extscan::Installed(TestProfile() + L"-none").empty());
    CHECK(extscan::Installed(L"").empty());
}

void AFolderWithoutAManifestIsSkipped() {
    const std::wstring root = TestProfile() + L"-b", def = root + L"\\Default", ext = def + L"\\Extensions";
    const std::wstring idDir = ext + L"\\" + ID, v1 = idDir + L"\\1.0_0";
    for (const auto& d : { root, def, ext, idDir, v1 }) Dir(d);
    CHECK(files::Write(def + L"\\Secure Preferences", Prefs(ID)));
    CHECK(extscan::Installed(root).empty());
    Clean({ def + L"\\Secure Preferences" }, { v1, idDir, ext, def, root });
}

void IconIsReadAsPngDataUrlOrLeftEmpty() {
    const std::wstring root = TestProfile() + L"-icon", def = root + L"\\Default", ext = def + L"\\Extensions";
    const std::wstring idDir = ext + L"\\" + ID, v1 = idDir + L"\\1.0_0", iconsDir = v1 + L"\\icons";
    for (const auto& d : { root, def, ext, idDir, v1, iconsDir }) Dir(d);

    CHECK(files::Write(def + L"\\Secure Preferences", Prefs(ID)));
    CHECK(files::Write(v1 + L"\\manifest.json",
                       "{\"name\":\"IconExt\",\"version\":\"1.0\",\"icons\":{\"32\":\"icons/icon.png\"}}"));
    const std::string tinyPng("\x89PNG\r\n\x1a\n\x01\x02\x03", 11);
    CHECK(files::Write(iconsDir + L"\\icon.png", tinyPng));

    auto got = extscan::Installed(root);
    CHECK(got.size() == 1);
    if (got.size() == 1) {
        CHECK(got[0].iconPath == L"icons/icon.png");
        CHECK(got[0].icon.rfind(L"data:image/png;base64,", 0) == 0);
    }

    // Non-PNG file leaves icon empty.
    CHECK(files::Write(iconsDir + L"\\icon.png", "not a png"));
    got = extscan::Installed(root);
    CHECK(got.size() == 1);
    if (got.size() == 1) CHECK(got[0].icon.empty());

    Clean({ def + L"\\Secure Preferences", v1 + L"\\manifest.json", iconsDir + L"\\icon.png" },
          { iconsDir, v1, idDir, ext, def, root });
}

}  // namespace

void ExtscanTests() {
    ListsWhatTheProfileHolds();
    AMissingProfileHasNoExtensions();
    AFolderWithoutAManifestIsSkipped();
    IconIsReadAsPngDataUrlOrLeftEmpty();
}
