// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the dljobs module (src/dljobs.h): state transitions, ownership, cancel, fallback,
// shutdown, status line summary, and temporary media copies. Run with: build.ps1 -Test

#include "dljobs.h"
#include "test.h"
#include <map>
#include <memory>
#include <set>
#include <vector>

using namespace dljobs;

namespace {

struct FakeBeforeCb : public BeforeCallback {
    std::vector<std::pair<std::wstring, bool>> continued;
    int* destroyedCount = nullptr;
    explicit FakeBeforeCb(int* d = nullptr) : destroyedCount(d) {}
    ~FakeBeforeCb() override { if (destroyedCount) (*destroyedCount)++; }
    void Continue(const std::wstring& path, bool showDialog) override {
        continued.push_back({ path, showDialog });
    }
};

// The module destroys its callbacks and disks, often right after calling them: what was called is
// counted apart from them, so a test can still read it.
struct ItemCalls { int cancels = 0, resumes = 0; };
struct FakeItemCb : public ItemCallback {
    std::shared_ptr<ItemCalls> calls = std::make_shared<ItemCalls>();
    void Cancel() override { calls->cancels++; }
    void Resume() override { calls->resumes++; }
};

struct FakeProbe : public Probe {
    int* cancels = nullptr;
    explicit FakeProbe(int* c) : cancels(c) {}
    void Cancel() override { if (cancels) (*cancels)++; }
};

struct FakeNetwork : public downloads::Network {
    struct Req { int id; long long from, to; };
    std::vector<Req> requests;
    std::vector<int> canceled;
    int nextId = 1;
    int Request(long long from, long long to) override {
        int id = nextId++;
        requests.push_back({ id, from, to });
        return id;
    }
    void Cancel(int request) override { canceled.push_back(request); }
};

struct DiskCalls { int writes = 0, finishes = 0, aborts = 0, waits = 0; };
struct FakeDisk : public DiskHandle {
    std::shared_ptr<DiskCalls> calls = std::make_shared<DiskCalls>();
    bool waitResult = true;
    void Write(long long, std::vector<char>) override { calls->writes++; }
    void Finish() override { calls->finishes++; }
    void Abort() override { calls->aborts++; }
    bool Wait() override { calls->waits++; return waitResult; }
};

struct FakeHost : public Host {
    uint64_t nowMs = 10000;
    bool askDownload = false;
    bool fastEnabled = true;
    int fastConns = 4;
    bool allowAskMedia = true;
    bool allowAskSave = true;
    bool probeReturnsNull = false;
    bool openMediaResult = true;
    Jobs* sweepWhileOpening = nullptr;   // opening a file can run the message loop, and its timers
    std::wstring mediaDir = L"C:\\Temp\\media";
    std::wstring extDir = L"C:\\Temp\\crx";
    bool allowExtPath = true;

    int saveScheduled = 0;
    int saveNow = 0;
    int notifyStateCount = 0;
    int notifyStatusOnlyCount = 0;
    int probeCancels = 0;
    std::vector<unsigned> askedSaveIds;
    std::vector<unsigned> askedMediaIds;
    std::unique_ptr<BeforeCallback> heldMediaCb;
    std::vector<std::wstring> startedProbes;
    std::vector<std::wstring> openedMedia;
    std::vector<std::wstring> deletedTemp;
    std::vector<std::wstring> tempFiles;
    std::vector<std::wstring> extTempFiles;
    std::vector<std::wstring> askedExtNames;
    std::set<std::wstring> lockedFiles;
    std::vector<bool> tempTimerCalls;

    struct StoreEntry {
        std::wstring url, path, name, category;
        long long total = 0, received = 0, speed = 0;
        StoreState state = StoreState::Active;
        int connections = 0;
    };
    std::map<unsigned, StoreEntry> store;
    std::map<unsigned, FakeNetwork*> networks;
    std::map<unsigned, std::shared_ptr<DiskCalls>> disks;
    bool waitResultForNewDisk = true;

    uint64_t NowMs() override { return nowMs; }
    bool AskDownload() override { return askDownload; }
    void FastSettings(bool& enabled, int& connections) override {
        enabled = fastEnabled;
        connections = fastConns;
    }
    bool IsInternalUrl(const std::wstring& url) override {
        return url.rfind(L"https://neonnet.ui/", 0) == 0;
    }
    std::wstring DefaultSavePath(const std::wstring& cleanName, const std::wstring&) override {
        return L"C:\\Downloads\\" + cleanName;
    }
    std::wstring TempMediaPath(const std::wstring& name, const std::wstring& mime) override {
        std::wstring pn = downloads::PlayerName(name, mime);
        return pn.empty() ? std::wstring() : (mediaDir + L"\\100_" + pn);
    }
    std::wstring MediaDir() override { return mediaDir; }
    std::wstring TempExtPath(const std::wstring& name) override {
        if (!allowExtPath) return {};
        askedExtNames.push_back(name);
        return extDir + L"\\" + name;
    }
    std::wstring ExtTempDir() override { return extDir; }

    bool AskMedia(unsigned cefId, const std::wstring&, const std::wstring&,
                  const std::wstring&, std::unique_ptr<BeforeCallback>& callback) override {
        if (!allowAskMedia) return false;
        askedMediaIds.push_back(cefId);
        heldMediaCb = std::move(callback);
        return true;
    }
    bool AskSavePath(unsigned cefId, const std::wstring&, const std::wstring&) override {
        if (!allowAskSave) return false;
        askedSaveIds.push_back(cefId);
        return true;
    }

    std::unique_ptr<Probe> StartProbe(unsigned, const std::wstring& url) override {
        if (probeReturnsNull) return nullptr;
        startedProbes.push_back(url);
        return std::make_unique<FakeProbe>(&probeCancels);
    }
    std::unique_ptr<downloads::Network> CreateNetwork(unsigned cefId, const std::wstring&) override {
        auto n = std::make_unique<FakeNetwork>();
        networks[cefId] = n.get();
        return n;
    }
    std::unique_ptr<DiskHandle> CreateDisk(unsigned cefId, const std::wstring&) override {
        auto d = std::make_unique<FakeDisk>();
        d->waitResult = waitResultForNewDisk;
        disks[cefId] = d->calls;
        return d;
    }

    bool UpdateStore(unsigned cefId, const std::wstring& url, const std::wstring& path,
                     const std::wstring& name, long long total, long long received,
                     long long speed, StoreState state, int connections,
                     const std::wstring& category, const std::vector<int>*) override {
        bool changed = store.find(cefId) == store.end() || store[cefId].state != state;
        auto& e = store[cefId];
        if (!url.empty()) e.url = url;
        if (!path.empty()) e.path = path;
        if (!name.empty()) e.name = name;
        if (!category.empty()) e.category = category;
        e.total = total;
        e.received = received;
        e.speed = speed;
        e.state = state;
        e.connections = connections;
        return changed;
    }
    void ScheduleSave() override { saveScheduled++; }
    void SaveNow() override { saveNow++; }
    void NotifyUi(bool sendState) override {
        if (sendState) notifyStateCount++;
        else notifyStatusOnlyCount++;
    }

    bool OpenMediaFile(const std::wstring& path) override {
        openedMedia.push_back(path);
        if (sweepWhileOpening) sweepWhileOpening->SweepTemp();
        return openMediaResult;
    }
    void DeleteTempFile(const std::wstring& path) override { deletedTemp.push_back(path); }
    std::vector<std::wstring> ListTempFiles(const std::wstring& dir) override {
        return dir == extDir ? extTempFiles : tempFiles;
    }
    bool TryDeleteTempFile(const std::wstring& path) override {
        if (lockedFiles.count(path)) return false;
        deletedTemp.push_back(path);
        return true;
    }
    void SetTempTimer(bool on) override { tempTimerCalls.push_back(on); }
};

BeforeDownload MakeReq(unsigned id, const std::wstring& url, const std::wstring& name,
                       const std::wstring& mime, long long total, FakeBeforeCb** rawCb = nullptr) {
    BeforeDownload req;
    req.cefId = id;
    req.url = url;
    req.origUrl = url;
    req.suggestedName = name;
    req.mime = mime;
    req.knownTotal = total;
    auto cb = std::make_unique<FakeBeforeCb>();
    if (rawCb) *rawCb = cb.get();
    req.callback = std::move(cb);
    return req;
}

void DirectCefFallbackAndCompletion() {
    FakeHost host;
    host.fastEnabled = false;
    Jobs jobs(host);

    int cbDestroyed = 0;
    BeforeDownload req = MakeReq(1, L"https://example.com/a.zip", L"a.zip", L"application/zip", 1024);
    req.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req));

    // FallbackToCef called Continue synchronously and released BeforeCallback
    CHECK(cbDestroyed == 1);
    CHECK(host.store[1].state == StoreState::Active);
    CHECK(host.store[1].path == L"C:\\Downloads\\a.zip");
    CHECK(jobs.CurrentStatus().active);

    auto itemCb = std::make_unique<FakeItemCb>();
    const auto item = itemCb->calls;
    DownloadUpdate upd;
    upd.cefId = 1;
    upd.url = L"https://example.com/a.zip";
    upd.fullPath = L"C:\\Downloads\\a.zip";
    upd.totalBytes = 1000;
    upd.receivedBytes = 500;
    upd.percentComplete = 50;
    upd.inProgress = true;
    jobs.OnDownloadUpdated(upd, std::move(itemCb));

    CHECK(jobs.CurrentStatus().active);
    CHECK(jobs.CurrentStatus().pct == 50);
    CHECK(jobs.CurrentStatus().text == L"DOWNLOADING a.zip 50%");

    // Cancel via Jobs::Cancel asks CEF's ItemCallback
    CHECK(jobs.Cancel(1));
    CHECK(item->cancels == 1);

    upd.inProgress = false;
    upd.complete = true;
    upd.receivedBytes = 1000;
    jobs.OnDownloadUpdated(upd, nullptr);
    CHECK(host.store[1].state == StoreState::Complete);
    CHECK(!jobs.CurrentStatus().active);
    CHECK(jobs.CurrentStatus().pct == 100);
    CHECK(jobs.CurrentStatus().text == L"DOWNLOADED a.zip");
}

void SavePromptAndCancelDuringQuestion() {
    FakeHost host;
    host.askDownload = true;
    Jobs jobs(host);

    // 1. User cancels the save dialog (empty path)
    int cbDestroyed = 0;
    BeforeDownload req1 = MakeReq(10, L"https://example.com/f1.bin", L"f1.bin", L"application/octet-stream", 100);
    req1.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req1));
    CHECK(host.askedSaveIds.size() == 1 && host.askedSaveIds[0] == 10);
    CHECK(cbDestroyed == 0);

    auto item1 = std::make_unique<FakeItemCb>();
    const auto calls1 = item1->calls;
    DownloadUpdate upd1;
    upd1.cefId = 10;
    upd1.inProgress = true;
    jobs.OnDownloadUpdated(upd1, std::move(item1));
    CHECK(calls1->cancels == 0);

    jobs.SavePathChosen(10, L"", false);
    CHECK(cbDestroyed == 1);
    CHECK(calls1->cancels == 1);
    // Late OnDownloadUpdated for an owned/canceled id must cancel again
    auto late1 = std::make_unique<FakeItemCb>();
    const auto lateCalls = late1->calls;
    jobs.OnDownloadUpdated(upd1, std::move(late1));
    CHECK(lateCalls->cancels == 1);

    // 2. Jobs::Cancel during AskingSave
    int cb2Destroyed = 0;
    BeforeDownload req2 = MakeReq(11, L"https://example.com/f2.bin", L"f2.bin", L"application/octet-stream", 100);
    req2.callback = std::make_unique<FakeBeforeCb>(&cb2Destroyed);
    jobs.OnBeforeDownload(std::move(req2));
    CHECK(jobs.Cancel(11));
    CHECK(cb2Destroyed == 1);
    CHECK(host.store[11].state == StoreState::Canceled);
    // Late SavePathChosen does nothing
    jobs.SavePathChosen(11, L"C:\\Downloads\\f2.bin", false);
    CHECK(host.startedProbes.empty());
}

void ProbeToFastTransferAndCancel() {
    FakeHost host;
    Jobs jobs(host);

    int cbDestroyed = 0;
    BeforeDownload req = MakeReq(20, L"https://example.com/big.iso", L"big.iso", L"application/octet-stream", 1024 * 1024);
    req.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req));
    CHECK(host.startedProbes.size() == 1);
    CHECK(cbDestroyed == 0);

    auto itemCb = std::make_unique<FakeItemCb>();
    const auto item = itemCb->calls;
    DownloadUpdate upd;
    upd.cefId = 20;
    upd.inProgress = true;
    jobs.OnDownloadUpdated(upd, std::move(itemCb));
    CHECK(item->cancels == 0);   // still probing

    // 3xx redirect before complete is ignored
    jobs.OnProbeResponse(20, 302, L"", L"https://cdn.example.com/big.iso", false);
    CHECK(host.networks.empty());

    // 206 Content-Range >= SPLIT_FROM starts fast transfer
    jobs.OnProbeResponse(20, 206, L"bytes 0-0/1048576", L"https://cdn.example.com/big.iso", false);
    CHECK(host.probeCancels == 1);
    CHECK(cbDestroyed == 1);
    CHECK(item->cancels == 1);
    CHECK(host.networks.count(20) == 1);
    CHECK(host.disks.count(20) == 1);
    CHECK(!host.networks[20]->requests.empty());

    // Receive all bytes on part 1 (single request if we deliver 1MB)
    int reqId = host.networks[20]->requests[0].id;
    std::vector<char> chunk(1048576, 'x');
    // Actually Transfer splits into maxConns parts; cancel during transfer instead:
    CHECK(jobs.Cancel(20));
    CHECK(host.disks[20]->aborts == 1);
    CHECK(host.store[20].state == StoreState::Canceled);
    CHECK(!jobs.CurrentStatus().active);
    (void)reqId;
    (void)chunk;
}

void ProbeCancelAndProbeFallback() {
    FakeHost host;
    Jobs jobs(host);

    // Cancel during probe
    jobs.OnBeforeDownload(MakeReq(30, L"https://example.com/a.iso", L"a.iso", L"application/octet-stream", 1024 * 1024));
    CHECK(jobs.Cancel(30));
    CHECK(host.probeCancels == 1);
    CHECK(host.store[30].state == StoreState::Canceled);

    // Probe returns 200 (no range support) -> fallback to CEF
    int cbDestroyed = 0;
    BeforeDownload req = MakeReq(31, L"https://example.com/b.iso", L"b.iso", L"application/octet-stream", 1024 * 1024);
    req.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req));
    auto itemCb = std::make_unique<FakeItemCb>();
    const auto item = itemCb->calls;
    DownloadUpdate upd;
    upd.cefId = 31;
    upd.inProgress = true;
    jobs.OnDownloadUpdated(upd, std::move(itemCb));
    jobs.OnProbeResponse(31, 200, L"", L"", true);
    CHECK(cbDestroyed == 1);
    CHECK(item->resumes == 1);
    CHECK(host.networks.empty());
}

void FastTransferCompleteViaDiskWritten() {
    FakeHost host;
    host.fastConns = 2;
    Jobs jobs(host);

    const long long size = 512 * 1024;
    jobs.OnBeforeDownload(MakeReq(40, L"https://example.com/movie.bin", L"movie.bin", L"application/octet-stream", size));
    jobs.OnProbeResponse(40, 206, L"bytes 0-0/524288", L"", false);
    FakeNetwork* net = host.networks[40];
    const auto disk = host.disks[40];
    CHECK(net != nullptr && disk != nullptr);
    CHECK(net->requests.size() == 2);

    // Feed each part its half
    for (size_t i = 0; i < 2; i++) {
        auto r = net->requests[i];
        std::vector<char> buf((size_t)(r.to - r.from + 1), 'a');
        std::wstring cr = L"bytes " + std::to_wstring(r.from) + L"-" + std::to_wstring(r.to) + L"/524288";
        jobs.OnPartData(40, r.id, 206, cr, buf.data(), buf.size());
        jobs.OnPartDone(40, r.id);
    }
    CHECK(disk->finishes == 1);
    jobs.OnDiskWritten(40, true);
    CHECK(host.store[40].state == StoreState::Complete);
    CHECK(!jobs.CurrentStatus().active);
    CHECK(jobs.CurrentStatus().pct == 100);
    CHECK(jobs.CurrentStatus().text == L"DOWNLOADED movie.bin");

    // CloseAll while a transfer is Finishing waits for disk and records Complete
    jobs.OnBeforeDownload(MakeReq(41, L"https://example.com/fin.bin", L"fin.bin", L"application/octet-stream", size));
    jobs.OnProbeResponse(41, 206, L"bytes 0-0/524288", L"", false);
    FakeNetwork* net41 = host.networks[41];
    const auto disk41 = host.disks[41];
    for (size_t i = 0; i < 2; i++) {
        auto r = net41->requests[i];
        std::vector<char> buf((size_t)(r.to - r.from + 1), 'b');
        std::wstring cr = L"bytes " + std::to_wstring(r.from) + L"-" + std::to_wstring(r.to) + L"/524288";
        jobs.OnPartData(41, r.id, 206, cr, buf.data(), buf.size());
        jobs.OnPartDone(41, r.id);
    }
    CHECK(disk41->finishes == 1);
    jobs.CloseAll();
    CHECK(disk41->waits == 1);
    CHECK(host.store[41].state == StoreState::Complete);
}

void CloseAllCancelsProbingAndLeavesCef() {
    FakeHost host;
    Jobs jobs(host);

    // Job 50: Probing
    jobs.OnBeforeDownload(MakeReq(50, L"https://example.com/p.bin", L"p.bin", L"application/octet-stream", 1024 * 1024));
    // Job 51: AskingSave
    host.askDownload = true;
    jobs.OnBeforeDownload(MakeReq(51, L"https://example.com/q.bin", L"q.bin", L"application/octet-stream", 1024 * 1024));
    // Job 52: Fallback to CEF
    host.askDownload = false;
    jobs.OnBeforeDownload(MakeReq(52, L"https://example.com/c.bin", L"c.bin", L"application/octet-stream", 100));

    jobs.CloseAll();
    CHECK(host.store[50].state == StoreState::Canceled);
    CHECK(host.store[51].state == StoreState::Canceled);
    CHECK(host.store[52].state == StoreState::Active);   // CEF handles its own close
}

void TempMediaLifecycleAndSweep() {
    FakeHost host;
    Jobs jobs(host);

    // RequestPlayerCopy rules: http/https only, 5s cooldown, no active temp
    CHECK(!jobs.RequestPlayerCopy(L"file:///C:/a.mkv"));
    CHECK(jobs.RequestPlayerCopy(L"https://example.com/v.mkv"));
    CHECK(!jobs.RequestPlayerCopy(L"https://example.com/v2.mkv"));   // < 5s
    host.nowMs += 5000;
    CHECK(jobs.RequestPlayerCopy(L"https://example.com/v.mkv"));

    // OnBeforeDownload matches pendingPlayerUrl
    int cbDestroyed = 0;
    BeforeDownload req = MakeReq(60, L"https://cdn.example.com/v.mkv", L"v.mkv", L"video/x-matroska", 0);
    req.origUrl = L"https://example.com/v.mkv";
    req.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req));
    CHECK(cbDestroyed == 1);
    CHECK(jobs.HasActiveTemp());
    CHECK(host.store.find(60) == host.store.end());   // temp copies are not listed in store

    // While active, RequestPlayerCopy and SweepTemp do nothing
    host.nowMs += 10000;
    CHECK(!jobs.RequestPlayerCopy(L"https://example.com/other.mkv"));
    host.tempFiles = { L"C:\\Temp\\media\\old.mkv" };
    jobs.SweepTemp();
    CHECK(host.deletedTemp.empty());

    // Progress update
    DownloadUpdate upd;
    upd.cefId = 60;
    upd.fullPath = L"C:\\Temp\\media\\100_v.mkv";
    upd.inProgress = true;
    upd.percentComplete = 42;
    jobs.OnDownloadUpdated(upd, std::make_unique<FakeItemCb>());
    CHECK(jobs.CurrentStatus().text == L"PREPARING 100_v.mkv 42%");
    CHECK(!jobs.CurrentStatus().active);

    // Complete -> opens player, records tempOpened, arms timer
    upd.inProgress = false;
    upd.complete = true;
    jobs.OnDownloadUpdated(upd, nullptr);
    CHECK(!jobs.HasActiveTemp());
    CHECK(jobs.CurrentStatus().text.empty());
    CHECK(host.openedMedia.size() == 1 && host.openedMedia[0] == L"C:\\Temp\\media\\100_v.mkv");
    CHECK(!host.tempTimerCalls.empty() && host.tempTimerCalls.back() == true);

    // Sweep before 120s: keeps 100_v.mkv, deletes old.mkv
    host.tempFiles = { L"C:\\Temp\\media\\100_v.mkv", L"C:\\Temp\\media\\old.mkv" };
    host.nowMs += 60000;
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == L"C:\\Temp\\media\\old.mkv");
    CHECK(host.tempTimerCalls.back() == true);

    // Sweep after 120s: deletes 100_v.mkv and stops timer
    host.tempFiles = { L"C:\\Temp\\media\\100_v.mkv" };
    host.nowMs += 70000;
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 2);
    CHECK(host.tempTimerCalls.back() == false);
}

void UnplayableMediaPrompt() {
    FakeHost host;
    Jobs jobs(host);

    // Unplayable MIME and not attachment -> AskMedia
    jobs.OnBeforeDownload(MakeReq(70, L"https://example.com/clip.mkv", L"clip.mkv", L"video/x-matroska", 0));
    CHECK(host.askedMediaIds.size() == 1 && host.askedMediaIds[0] == 70);
    CHECK(host.heldMediaCb != nullptr);

    // User chooses Save (openInPlayer = false)
    jobs.MediaChoice(70, L"https://example.com/clip.mkv", L"clip.mkv", L"video/x-matroska", false, std::move(host.heldMediaCb));
    CHECK(host.startedProbes.size() == 1);

    // PrepareMediaDoc sets pendingPlayerUrl so next OnBeforeDownload skips AskMedia
    jobs.PrepareMediaDoc(L"https://example.com/doc.mkv", L"doc.mkv", L"video/x-matroska", true);
    jobs.OnBeforeDownload(MakeReq(71, L"https://example.com/doc.mkv", L"doc.mkv", L"video/x-matroska", 0));
    CHECK(host.askedMediaIds.size() == 1);
    CHECK(jobs.HasActiveTemp());
}

void TheStatusLineKeepsARunningDownload() {
    FakeHost host;
    host.fastEnabled = false;
    Jobs jobs(host);

    jobs.OnBeforeDownload(MakeReq(80, L"https://example.com/a.zip", L"a.zip", L"application/zip", 100));
    jobs.OnBeforeDownload(MakeReq(81, L"https://example.com/b.zip", L"b.zip", L"application/zip", 100));

    DownloadUpdate u;
    u.cefId = 80;
    u.fullPath = L"C:\\Downloads\\a.zip";
    u.inProgress = true;
    u.percentComplete = 50;
    jobs.OnDownloadUpdated(u, nullptr);
    CHECK(jobs.CurrentStatus().active);

    // 81 ends while 80 still runs: the line stays with 80
    DownloadUpdate u2;
    u2.cefId = 81;
    u2.fullPath = L"C:\\Downloads\\b.zip";
    u2.complete = true;
    jobs.OnDownloadUpdated(u2, nullptr);
    CHECK(jobs.CurrentStatus().active && jobs.CurrentStatus().pct == 50);
    CHECK(jobs.CurrentStatus().text == L"DOWNLOADING a.zip 50%");

    // so does a canceled one
    jobs.OnBeforeDownload(MakeReq(82, L"https://example.com/c.zip", L"c.zip", L"application/zip", 100));
    DownloadUpdate u3;
    u3.cefId = 82;
    u3.fullPath = L"C:\\Downloads\\c.zip";
    u3.canceled = true;
    jobs.OnDownloadUpdated(u3, nullptr);
    CHECK(jobs.CurrentStatus().active && jobs.CurrentStatus().text == L"DOWNLOADING a.zip 50%");

    // the last one ends as before
    u.inProgress = false;
    u.complete = true;
    jobs.OnDownloadUpdated(u, nullptr);
    CHECK(!jobs.CurrentStatus().active && jobs.CurrentStatus().pct == 100);
    CHECK(jobs.CurrentStatus().text == L"DOWNLOADED a.zip");
}

// A download handed back to Chromium can be canceled before Chromium reports it again.
void CancelRightAfterFallback() {
    FakeHost host;
    host.fastEnabled = false;
    Jobs jobs(host);

    auto itemCb = std::make_unique<FakeItemCb>();
    const auto item = itemCb->calls;
    DownloadUpdate first;   // Chromium may report a download before it asks where it goes
    first.cefId = 90;
    first.inProgress = true;
    jobs.OnDownloadUpdated(first, std::move(itemCb));
    jobs.OnBeforeDownload(MakeReq(90, L"https://example.com/a.zip", L"a.zip", L"application/zip", 100));
    CHECK(item->resumes == 1 && item->cancels == 0);
    CHECK(jobs.Cancel(90));
    CHECK(item->cancels == 1);
}

void SweepWhileTheCopyIsOpened() {
    FakeHost host;
    Jobs jobs(host);
    const std::wstring copy = L"C:\\Temp\\media\\100_v.mkv";
    host.tempFiles = { copy };
    host.sweepWhileOpening = &jobs;

    jobs.ExpectPlayerCopy(L"https://example.com/v.mkv");
    jobs.OnBeforeDownload(MakeReq(91, L"https://example.com/v.mkv", L"v.mkv", L"video/x-matroska", 0));
    DownloadUpdate done;
    done.cefId = 91;
    done.fullPath = copy;
    done.complete = true;
    jobs.OnDownloadUpdated(done, nullptr);
    CHECK(host.openedMedia.size() == 1 && host.deletedTemp.empty());

    // no player took it: nothing protects it any more
    host.sweepWhileOpening = nullptr;
    host.openMediaResult = false;
    jobs.ExpectPlayerCopy(L"https://example.com/w.mkv");
    jobs.OnBeforeDownload(MakeReq(92, L"https://example.com/w.mkv", L"w.mkv", L"video/x-matroska", 0));
    done.cefId = 92;
    done.fullPath = L"C:\\Temp\\media\\100_w.mkv";
    jobs.OnDownloadUpdated(done, nullptr);
    host.tempFiles = { done.fullPath };
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == done.fullPath);
}

// A Chrome Web Store extension is a download only Chromium sees: no row, no status line, no
// progress, and its package goes to a temporary file.
void WebStoreInstallKeepsOutOfTheList() {
    FakeHost host;
    Jobs jobs(host);
    const std::wstring id = L"abcdefghijklmnopabcdefghijklmnop";
    const std::wstring tmp = host.extDir + L"\\" + id + L".crx";

    int cbDestroyed = 0;
    BeforeDownload req = MakeReq(100, L"https://clients2.google.com/service/update2/crx?response=redirect",
                                 id, L"application/x-chrome-extension", 0);
    req.origUrl = L"https://chromewebstore.google.com/detail/x/" + id;
    req.callback = std::make_unique<FakeBeforeCb>(&cbDestroyed);
    jobs.OnBeforeDownload(std::move(req));

    CHECK(cbDestroyed == 1);
    CHECK(host.askedExtNames.size() == 1 && host.askedExtNames[0] == id + L".crx");
    CHECK(host.store.empty());
    CHECK(host.startedProbes.empty());
    CHECK(host.tempTimerCalls.empty());
    CHECK(jobs.CurrentStatus().text.empty() && !jobs.CurrentStatus().active);

    DownloadUpdate upd;
    upd.cefId = 100;
    upd.fullPath = tmp;
    upd.totalBytes = 5000;
    upd.receivedBytes = 2000;
    upd.percentComplete = 40;
    upd.inProgress = true;
    auto item = std::make_unique<FakeItemCb>();
    const auto calls = item->calls;
    jobs.OnDownloadUpdated(upd, std::move(item));
    CHECK(host.store.empty());
    CHECK(jobs.CurrentStatus().text.empty() && !jobs.CurrentStatus().active);
    CHECK(host.tempTimerCalls.empty());

    // an install can still be canceled while it runs
    CHECK(jobs.Cancel(100));
    CHECK(calls->cancels == 1);

    upd.inProgress = false;
    upd.complete = true;
    upd.receivedBytes = 5000;
    jobs.OnDownloadUpdated(upd, nullptr);
    CHECK(host.store.empty());
    CHECK(jobs.CurrentStatus().text.empty() && !jobs.CurrentStatus().active);
    CHECK(host.deletedTemp.empty());   // Chromium may still read the package
    CHECK(!host.tempTimerCalls.empty() && host.tempTimerCalls.back());
}

void ThePackageIsDeletedOnceChromiumIsDone() {
    FakeHost host;
    Jobs jobs(host);
    const std::wstring id = L"ponmlkjihgfedcbaponmlkjihgfedcba";
    const std::wstring tmp = host.extDir + L"\\" + id + L".crx";
    jobs.OnBeforeDownload(MakeReq(101, L"https://clients2.google.com/service/update2/crx", id, L"", 0));

    DownloadUpdate upd;
    upd.cefId = 101;
    upd.fullPath = tmp;
    upd.complete = true;
    jobs.OnDownloadUpdated(upd, nullptr);
    host.extTempFiles = { tmp };

    host.nowMs += 10000;   // Chromium may still be installing
    jobs.SweepTemp();
    CHECK(host.deletedTemp.empty());
    CHECK(host.tempTimerCalls.back() == true);

    host.nowMs += 25000;   // past the wait
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == tmp);
    CHECK(host.tempTimerCalls.back() == false);
}

void APackageWindowsHoldsIsDeletedLater() {
    FakeHost host;
    Jobs jobs(host);
    const std::wstring tmp = host.extDir + L"\\held.crx";
    jobs.OnBeforeDownload(MakeReq(102, L"https://clients2.googleusercontent.com/x.crx", L"held.crx", L"", 0));

    DownloadUpdate upd;
    upd.cefId = 102;
    upd.fullPath = tmp;
    upd.complete = true;
    jobs.OnDownloadUpdated(upd, nullptr);
    host.extTempFiles = { tmp };
    host.nowMs += 40000;
    host.lockedFiles.insert(tmp);
    jobs.SweepTemp();
    CHECK(host.deletedTemp.empty());
    CHECK(host.tempTimerCalls.back() == true);

    host.lockedFiles.clear();
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == tmp);
    CHECK(host.tempTimerCalls.back() == false);
}

void LeftoversFromAnEarlierRunAreSwept() {
    FakeHost host;
    Jobs jobs(host);
    host.extTempFiles = { host.extDir + L"\\stale.crx" };
    jobs.SweepTemp();
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == L"C:\\Temp\\crx\\stale.crx");
    CHECK(host.tempTimerCalls.back() == false);
}

void ACanceledInstallDropsItsPackage() {
    FakeHost host;
    Jobs jobs(host);
    const std::wstring tmp = host.extDir + L"\\gone.crx";
    jobs.OnBeforeDownload(MakeReq(103, L"https://clients2.google.com/service/update2/crx", L"gone.crx", L"", 0));

    DownloadUpdate upd;
    upd.cefId = 103;
    upd.fullPath = tmp;
    upd.canceled = true;
    jobs.OnDownloadUpdated(upd, nullptr);
    CHECK(host.deletedTemp.size() == 1 && host.deletedTemp[0] == tmp);
    CHECK(host.store.empty());
    CHECK(jobs.CurrentStatus().text.empty());
}

void ACrxFromAnywhereElseIsAnOrdinaryDownload() {
    FakeHost host;
    Jobs jobs(host);
    jobs.OnBeforeDownload(MakeReq(104, L"https://evil.example/a.crx", L"a.crx", L"application/x-chrome-extension", 0));
    jobs.OnBeforeDownload(MakeReq(105, L"http://clients2.google.com/service/update2/crx", L"b.crx", L"", 0));
    jobs.OnBeforeDownload(MakeReq(106, L"https://clients2.google.com.evil.example/service/update2/crx", L"c.crx", L"", 0));

    CHECK(host.askedExtNames.empty());
    CHECK(host.store.count(104) == 1 && host.store.count(105) == 1 && host.store.count(106) == 1);
    CHECK(host.store[104].state == StoreState::Active);
    CHECK(host.startedProbes.size() == 3);
}

void AnInstallFallsBackWhenThereIsNoTempFolder() {
    FakeHost host;
    host.allowExtPath = false;
    Jobs jobs(host);
    jobs.OnBeforeDownload(MakeReq(107, L"https://clients2.google.com/service/update2/crx", L"x.crx", L"", 0));
    CHECK(host.store.count(107) == 1);
    CHECK(!host.startedProbes.empty());
}

void SeqCounter() {
    FakeHost host;
    Jobs jobs(host);
    int s0 = jobs.Seq();
    jobs.BumpSeq();
    CHECK(jobs.Seq() == s0 + 1);
    CHECK(jobs.CurrentStatus().seq == s0 + 1);
}

}  // namespace

void DlJobsTests() {
    DirectCefFallbackAndCompletion();
    SavePromptAndCancelDuringQuestion();
    ProbeToFastTransferAndCancel();
    ProbeCancelAndProbeFallback();
    FastTransferCompleteViaDiskWritten();
    CloseAllCancelsProbingAndLeavesCef();
    TempMediaLifecycleAndSweep();
    UnplayableMediaPrompt();
    TheStatusLineKeepsARunningDownload();
    CancelRightAfterFallback();
    SweepWhileTheCopyIsOpened();
    WebStoreInstallKeepsOutOfTheList();
    ThePackageIsDeletedOnceChromiumIsDone();
    APackageWindowsHoldsIsDeletedLater();
    LeftoversFromAnEarlierRunAreSwept();
    ACanceledInstallDropsItsPackage();
    ACrxFromAnywhereElseIsAnOrdinaryDownload();
    AnInstallFallsBackWhenThereIsNoTempFolder();
    SeqCounter();
}
