// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the update check (updfetch.h) through its interface, with a fake Host and files that live
// in memory: no network, disk, registry or window.
// Run with: build.ps1 -Test
#include "test.h"
#include "updfetch.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

using updfetch::Downloaded;
using updfetch::Outcome;

const wchar_t* const REPO = L"cahyata/neonnet";
const wchar_t* const API = L"https://api.github.com/repos/cahyata/neonnet/releases/latest";
const wchar_t* const EXE_URL = L"https://github.com/cahyata/neonnet/releases/download/v2.0.0/NeonNet-Setup.exe";
const wchar_t* const SHA_URL = L"https://github.com/cahyata/neonnet/releases/download/v2.0.0/NeonNet-Setup.exe.sha256";
const wchar_t* const DIR = L"C:\\Users\\me\\AppData\\Local\\NeonNet\\Updates";
const wchar_t* const DEST = L"C:\\Users\\me\\AppData\\Local\\NeonNet\\Updates\\NeonNet-Setup-2.0.0.exe";
const wchar_t* const PART = L"C:\\Users\\me\\AppData\\Local\\NeonNet\\Updates\\NeonNet-Setup-2.0.0.exe.part";
const char* const HASH = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const char* const OTHER_HASH = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";

// The window, the network and the disk, as the module sees them: every answer is set by the test,
// every call is written down.
struct Fake : updfetch::Host {
    std::map<std::wstring, std::pair<std::string, unsigned long>> gets;   // URL -> body, status
    std::vector<std::wstring> getUrls;
    std::vector<size_t> getLimits;
    std::map<std::wstring, std::string> sha;    // path -> what Sha256() reports
    std::map<std::wstring, bool> footer;        // path -> what HasPayloadFooter() reports (else true)
    std::vector<std::wstring> removed;
    std::vector<std::wstring> replaced;
    std::vector<std::wstring> dirs;
    std::vector<std::pair<int, std::wstring>> progress;
    std::vector<std::pair<unsigned long long, unsigned long long>> steps;   // what Download() reports
    bool replaceOk = true;
    bool createFails = false;
    bool downloadOk = true;
    int downloads = 0;
    std::wstring downloadUrl, downloadPart;
    int checked = 0;
    unsigned long long checkedAt = 0;
    unsigned long long now = 5000;

    bool GetText(const std::wstring& url, size_t maxBytes, std::string& body, unsigned long& status) override {
        getUrls.push_back(url);
        getLimits.push_back(maxBytes);
        auto it = gets.find(url);
        if (it == gets.end()) { status = 0; return false; }
        if (it->second.first.size() > maxBytes) { status = it->second.second; return false; }
        body = it->second.first;
        status = it->second.second;
        return status == 200;
    }
    Downloaded Download(const std::wstring& url, const std::wstring& partPath,
                        const std::function<void(unsigned long long, unsigned long long)>& report,
                        unsigned long& status) override {
        downloads++;
        downloadUrl = url;
        downloadPart = partPath;
        status = 0;
        if (createFails) return Downloaded::CannotCreate;
        for (const auto& s : steps) report(s.first, s.second);
        return downloadOk ? Downloaded::Ok : Downloaded::Failed;
    }
    bool Sha256(const std::wstring& path, std::string& hex) override {
        auto it = sha.find(path);
        if (it == sha.end()) return false;
        hex = it->second;
        return true;
    }
    bool HasPayloadFooter(const std::wstring& path) override {
        auto it = footer.find(path);
        return it == footer.end() || it->second;
    }
    void EnsureDir(const std::wstring& dir) override { dirs.push_back(dir); }
    void Remove(const std::wstring& path) override { removed.push_back(path); }
    bool Replace(const std::wstring& from, const std::wstring& to) override {
        replaced.push_back(from + L" -> " + to);
        return replaceOk;
    }
    void Checked(unsigned long long nowMs) override { checked++; checkedAt = nowMs; }
    unsigned long long NowMs() override { return now; }
    void Progress(int percent, const std::wstring& version) override { progress.push_back({ percent, version }); }
};

updfetch::Config Cfg(const wchar_t* current = L"1.11.2") {
    updfetch::Config c;
    c.repo = REPO;
    c.currentVersion = current;
    c.updatesDir = DIR;
    return c;
}

// The release JSON GitHub would answer for tag `tag` of `repo`, with the installer and its checksum.
std::string ReleaseJson(const std::string& tag = "v2.0.0", const std::string& repo = "cahyata/neonnet",
                        const std::string& assetTag = "") {
    const std::string t = assetTag.empty() ? tag : assetTag;
    const std::string base = "https://github.com/" + repo + "/releases/download/" + t + "/";
    return "{\"tag_name\":\"" + tag + "\",\"html_url\":\"https://github.com/" + repo + "/releases/tag/" + tag + "\","
           "\"assets\":[{\"name\":\"NeonNet-Setup.exe\",\"browser_download_url\":\"" + base + "NeonNet-Setup.exe\"},"
           "{\"name\":\"NeonNet-Setup.exe.sha256\",\"browser_download_url\":\"" + base + "NeonNet-Setup.exe.sha256\"}]}";
}

// A check that finds a newer release and a valid checksum file.
void NewerRelease(Fake& host) {
    host.gets[API] = { ReleaseJson(), 200 };
    host.gets[SHA_URL] = { std::string(HASH) + "  NeonNet-Setup.exe\n", 200 };
}

bool Has(const std::vector<std::wstring>& list, const std::wstring& what) {
    for (const std::wstring& s : list) if (s == what) return true;
    return false;
}

void NoReleasePublished() {
    Fake host;
    host.gets[API] = { "", 404 };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"no release published yet");
    CHECK(host.checked == 0);
    CHECK(host.downloads == 0);
}

void ServerAnswered() {
    Fake host;
    host.gets[API] = { "", 500 };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"server answered 500");
    CHECK(host.checked == 0);
}

void NoConnection() {
    Fake host;   // no answer for the API: status 0
    const Outcome o = updfetch::Run(host, Cfg(), false);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"no connection");
    CHECK(host.checked == 0);
}

void InvalidReleaseJson() {
    Fake host;
    host.gets[API] = { "{\"message\":\"Not Found\"}", 200 };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"release has no tag");
    CHECK(host.checked == 1 && host.checkedAt == host.now);
    CHECK(host.getUrls.size() == 1);
}

void SameOrOlderVersionIsUpToDate() {
    for (const wchar_t* current : { L"2.0.0", L"2.1.0" }) {
        Fake host;
        host.gets[API] = { ReleaseJson(), 200 };
        const Outcome o = updfetch::Run(host, Cfg(current), true);
        CHECK(o.kind == Outcome::Kind::UpToDate);
        CHECK(o.version == L"2.0.0");
        CHECK(o.page == L"https://github.com/cahyata/neonnet/releases/tag/v2.0.0");
        CHECK(host.downloads == 0);
        CHECK(host.getUrls.size() == 1);
    }
}

void NewerVersionWithoutDownloadIsAvailable() {
    Fake host;
    host.gets[API] = { ReleaseJson(), 200 };
    const Outcome o = updfetch::Run(host, Cfg(), false);
    CHECK(o.kind == Outcome::Kind::Available);
    CHECK(o.version == L"2.0.0");
    CHECK(o.page == L"https://github.com/cahyata/neonnet/releases/tag/v2.0.0");
    CHECK(o.path.empty() && o.error.empty());
    CHECK(host.downloads == 0 && host.getUrls.size() == 1);
}

void ChecksumDownloadFails() {
    Fake host;
    host.gets[API] = { ReleaseJson(), 200 };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"checksum download failed");
    CHECK(host.checked == 1);
    CHECK(host.downloads == 0 && host.dirs.empty());
}

void InvalidChecksumFile() {
    Fake host;
    host.gets[API] = { ReleaseJson(), 200 };
    host.gets[SHA_URL] = { "not a checksum\n", 200 };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"checksum file is invalid");
    CHECK(host.downloads == 0 && host.dirs.empty());
}

void ExistingGoodFileIsReused() {
    Fake host;
    NewerRelease(host);
    host.sha[DEST] = HASH;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Ready);
    CHECK(o.path == DEST);
    CHECK(o.sha == HASH);   // main.cpp checks the file against it again before it runs the installer
    CHECK(host.downloads == 0);
    CHECK(host.dirs.size() == 1 && host.dirs[0] == DIR);
    CHECK(host.removed.empty() && host.replaced.empty());
}

void ExistingWrongFileIsReplaced() {
    Fake host;
    NewerRelease(host);
    host.sha[DEST] = OTHER_HASH;
    host.sha[PART] = HASH;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Ready);
    CHECK(o.path == DEST);
    CHECK(host.downloads == 1 && host.downloadUrl == EXE_URL && host.downloadPart == PART);
    CHECK(Has(host.removed, DEST));
    CHECK(host.replaced.size() == 1 && host.replaced[0] == std::wstring(PART) + L" -> " + DEST);
}

void DownloadFails() {
    Fake host;
    NewerRelease(host);
    host.downloadOk = false;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"download failed");
    CHECK(Has(host.removed, PART));
    CHECK(host.replaced.empty());
}

void DownloadWithWrongHash() {
    Fake host;
    NewerRelease(host);
    host.sha[PART] = OTHER_HASH;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"download did not match its checksum");
    CHECK(Has(host.removed, PART));
    CHECK(host.replaced.empty());
}

void DownloadWithoutFooter() {
    Fake host;
    NewerRelease(host);
    host.sha[PART] = HASH;
    host.footer[PART] = false;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"download did not match its checksum");
    CHECK(Has(host.removed, PART));
    CHECK(host.replaced.empty());
}

void CannotStoreTheUpdate() {
    Fake host;
    NewerRelease(host);
    host.sha[PART] = HASH;
    host.replaceOk = false;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"cannot store the update");
    CHECK(Has(host.removed, DEST));
    CHECK(!Has(host.removed, PART));   // left for the next check to overwrite
    CHECK(host.replaced.size() == 1);
}

void CannotWriteTheUpdate() {
    Fake host;
    NewerRelease(host);
    host.createFails = true;
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Failed);
    CHECK(o.error == L"cannot write the update");
    CHECK(host.progress.empty());
    CHECK(host.removed.empty() && host.replaced.empty());
}

void ProgressOnlyWhenThePercentChanges() {
    Fake host;
    NewerRelease(host);
    host.sha[PART] = HASH;
    // total 0 keeps the percent at 0, and the same percent again is not reported
    host.steps = { { 0, 0 }, { 5, 0 }, { 0, 100 }, { 50, 100 }, { 50, 100 }, { 100, 100 } };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Ready);
    CHECK(host.progress.size() == 3);
    CHECK(host.progress[0].first == 0 && host.progress[0].second == L"2.0.0");
    CHECK(host.progress[1].first == 50 && host.progress[1].second == L"2.0.0");
    CHECK(host.progress[2].first == 100 && host.progress[2].second == L"2.0.0");
}

void ProgressWithNoTotalIsZero() {
    Fake host;
    NewerRelease(host);
    host.sha[PART] = HASH;
    host.steps = { { 1, 0 }, { 2, 0 } };
    const Outcome o = updfetch::Run(host, Cfg(), true);
    CHECK(o.kind == Outcome::Kind::Ready);
    CHECK(host.progress.size() == 1 && host.progress[0].first == 0);
}

void ChecksumIsReadAtMostFourKilobytes() {
    Fake host;
    NewerRelease(host);
    host.sha[DEST] = HASH;
    updfetch::Run(host, Cfg(), true);
    CHECK(host.getLimits.size() == 2);
    CHECK(host.getLimits[0] == 2 * 1024 * 1024);
    CHECK(host.getLimits[1] == 4096);
}

}  // namespace

void UpdFetchTests() {
    NoReleasePublished();
    ServerAnswered();
    NoConnection();
    InvalidReleaseJson();
    SameOrOlderVersionIsUpToDate();
    NewerVersionWithoutDownloadIsAvailable();
    ChecksumDownloadFails();
    InvalidChecksumFile();
    ExistingGoodFileIsReused();
    ExistingWrongFileIsReplaced();
    DownloadFails();
    DownloadWithWrongHash();
    DownloadWithoutFooter();
    CannotStoreTheUpdate();
    CannotWriteTheUpdate();
    ProgressOnlyWhenThePercentChanges();
    ProgressWithNoTotalIsZero();
    ChecksumIsReadAtMostFourKilobytes();
}
