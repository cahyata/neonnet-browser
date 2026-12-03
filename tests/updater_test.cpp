// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the pure parsers in updater.cpp: the release JSON, version comparison, the checksum file,
// and the SHA-256 of a small file written here. No network.
// Run with: build.ps1 -Test
#include "test.h"
#include "updater.h"
#include <cctype>
#include <cstdio>
#include <string>

namespace {

const wchar_t* const REPO = L"cahyata/neonnet";
const char* const HASH = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

// The release JSON GitHub would answer, with the installer and its checksum attached.
std::string ReleaseJson(const std::string& tag = "v1.2.3", const std::string& repo = "cahyata/neonnet",
                        const std::string& assetTag = "", const std::string& page = "") {
    const std::string t = assetTag.empty() ? tag : assetTag;
    const std::string base = "https://github.com/" + repo + "/releases/download/" + t + "/";
    const std::string html = page.empty() ? "https://github.com/" + repo + "/releases/tag/" + tag : page;
    return "{\"tag_name\":\"" + tag + "\",\"html_url\":\"" + html + "\","
           "\"assets\":[{\"name\":\"NeonNet-Setup.exe\",\"browser_download_url\":\"" + base + "NeonNet-Setup.exe\"},"
           "{\"name\":\"NeonNet-Setup.exe.sha256\",\"browser_download_url\":\"" + base + "NeonNet-Setup.exe.sha256\"}]}";
}

std::string Upper(std::string s) {
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

void TagWithAndWithoutV() {
    upd::Release rel; std::wstring err;
    CHECK(upd::ParseLatest(ReleaseJson("v1.2.3"), REPO, rel, err));
    CHECK(rel.tag == L"v1.2.3" && rel.version == L"1.2.3");
    CHECK(rel.installerUrl == L"https://github.com/cahyata/neonnet/releases/download/v1.2.3/NeonNet-Setup.exe");
    CHECK(rel.shaUrl == L"https://github.com/cahyata/neonnet/releases/download/v1.2.3/NeonNet-Setup.exe.sha256");
    CHECK(rel.pageUrl == L"https://github.com/cahyata/neonnet/releases/tag/v1.2.3");
    CHECK(upd::ParseLatest(ReleaseJson("1.2.3"), REPO, rel, err));
    CHECK(rel.tag == L"1.2.3" && rel.version == L"1.2.3");
    CHECK(upd::ParseLatest(ReleaseJson("V1.2.3"), REPO, rel, err));
    CHECK(rel.tag == L"V1.2.3" && rel.version == L"1.2.3");
}

void AssetUrlsAreComparedWithoutCase() {
    upd::Release rel; std::wstring err;
    std::string json = ReleaseJson();
    const std::string lower = "https://github.com/cahyata/neonnet/releases/download/v1.2.3/NeonNet-Setup.exe";
    size_t p = json.find(lower);
    CHECK(p != std::string::npos);
    if (p == std::string::npos) return;
    json.replace(p, lower.size(), Upper(lower));
    CHECK(upd::ParseLatest(json, REPO, rel, err));
    CHECK(rel.installerUrl == L"HTTPS://GITHUB.COM/CAHYATA/NEONNET/RELEASES/DOWNLOAD/V1.2.3/NEONNET-SETUP.EXE");
    CHECK(!rel.shaUrl.empty());
}

void AssetsOfAnotherRepositoryOrTagAreIgnored() {
    upd::Release rel; std::wstring err;
    CHECK(!upd::ParseLatest(ReleaseJson("v1.2.3", "other/neonnet"), REPO, rel, err));
    CHECK(err == L"release v1.2.3 has no installer or checksum");
    CHECK(!upd::ParseLatest(ReleaseJson("v1.2.3", "cahyata/neonnet", "v1.2.4"), REPO, rel, err));
    CHECK(err == L"release v1.2.3 has no installer or checksum");
    // the release of this repository, read as another repository's
    CHECK(!upd::ParseLatest(ReleaseJson("v1.2.3"), L"other/neonnet", rel, err));
    CHECK(err == L"release v1.2.3 has no installer or checksum");
}

void MissingAssetsSayWhichRelease() {
    upd::Release rel; std::wstring err;
    CHECK(!upd::ParseLatest("{\"tag_name\":\"v1.2.3\",\"html_url\":\"https://github.com/cahyata/neonnet/releases/tag/v1.2.3\"}",
                            REPO, rel, err));
    CHECK(err == L"release v1.2.3 has no installer or checksum");
    // the installer without its checksum is not enough
    const std::string one = "{\"tag_name\":\"v1.2.3\",\"assets\":[{\"browser_download_url\":"
                            "\"https://github.com/cahyata/neonnet/releases/download/v1.2.3/NeonNet-Setup.exe\"}]}";
    CHECK(!upd::ParseLatest(one, REPO, rel, err));
    CHECK(err == L"release v1.2.3 has no installer or checksum");
}

void PageOutsideTheRepositoryBecomesTheLatestPage() {
    upd::Release rel; std::wstring err;
    CHECK(upd::ParseLatest(ReleaseJson("v1.2.3", "cahyata/neonnet", "", "https://example.com/x"), REPO, rel, err));
    CHECK(rel.pageUrl == L"https://github.com/cahyata/neonnet/releases/latest");
    CHECK(upd::ParseLatest(ReleaseJson("v1.2.3", "cahyata/neonnet", "", "https://github.com/cahyata/neonnet/releases/tag/v1.2.3"),
                           REPO, rel, err));
    CHECK(rel.pageUrl == L"https://github.com/cahyata/neonnet/releases/tag/v1.2.3");
}

void NoTagIsAnError() {
    upd::Release rel; std::wstring err;
    CHECK(!upd::ParseLatest("{}", REPO, rel, err));
    CHECK(err == L"release has no tag");
    CHECK(!upd::ParseLatest("{\"tag_name\":\"\"}", REPO, rel, err));
    CHECK(err == L"release has no tag");
}

void VersionCompare() {
    CHECK(upd::CompareVersions(L"1.10.0", L"1.9.3") > 0);
    CHECK(upd::CompareVersions(L"1.9.3", L"1.10.0") < 0);
    CHECK(upd::CompareVersions(L"1.2", L"1.2.0") == 0);
    CHECK(upd::CompareVersions(L"1.2.0", L"1.2") == 0);
    CHECK(upd::CompareVersions(L"1.2.3", L"1.2.3") == 0);
    CHECK(upd::CompareVersions(L"2", L"1.99.99") > 0);
    CHECK(upd::CompareVersions(L"1.2.3.4", L"1.2.3.5") < 0);
    CHECK(upd::CompareVersions(L"1.2.3.4", L"1.2.3.4") == 0);
    CHECK(upd::CompareVersions(L"1.2.3.4.5", L"1.2.3.4.9") == 0);   // only the first four parts count
    CHECK(upd::CompareVersions(L"1.2.x", L"1.2.0") == 0);           // a part that is not a number is 0
    CHECK(upd::CompareVersions(L"1.2.x", L"1.2.1") < 0);
    CHECK(upd::CompareVersions(L"abc", L"abc") == 0);
    CHECK(upd::CompareVersions(L"abc", L"1") < 0);
    CHECK(upd::CompareVersions(L"", L"0") == 0);
}

void ChecksumFile() {
    const std::string hash = HASH;
    CHECK(upd::ParseShaFile(hash + "  NeonNet-Setup.exe\n") == hash);
    CHECK(upd::ParseShaFile(Upper(hash) + "  NeonNet-Setup.exe\n") == hash);
    CHECK(upd::ParseShaFile(hash + "\r\n") == hash);
    CHECK(upd::ParseShaFile("  " + hash + "  NeonNet-Setup.exe\n") == hash);
    CHECK(upd::ParseShaFile(hash.substr(0, 63) + "\n") == "");
    CHECK(upd::ParseShaFile(hash.substr(0, 64) + "0\n") == hash);   // only the first 64 characters count
    CHECK(upd::ParseShaFile("") == "");
    CHECK(upd::ParseShaFile("not a checksum\n") == "");
    CHECK(upd::ParseShaFile("abc\n" + hash) == "");                 // a short first line ends the search
}

void Sha256OfAFile() {
    const wchar_t* const path = L"build\\test\\updater-sha256.tmp";
    FILE* f = nullptr;
    CHECK(fopen_s(&f, "build\\test\\updater-sha256.tmp", "wb") == 0);
    if (!f) return;
    CHECK(fwrite("abc", 1, 3, f) == 3);
    fclose(f);

    std::string hex;
    CHECK(upd::Sha256File(path, hex));
    CHECK(hex == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    _wremove(path);
    CHECK(!upd::Sha256File(path, hex));
}

}  // namespace

void UpdaterTests() {
    TagWithAndWithoutV();
    AssetUrlsAreComparedWithoutCase();
    AssetsOfAnotherRepositoryOrTagAreIgnored();
    MissingAssetsSayWhichRelease();
    PageOutsideTheRepositoryBecomesTheLatestPage();
    NoTagIsAnError();
    VersionCompare();
    ChecksumFile();
    Sha256OfAFile();
}
