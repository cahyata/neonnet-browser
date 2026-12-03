// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Running downloads: who drives each one (Chromium or the fast transfer), state transitions,
// cancel, fallback to Chromium, shutdown, the status line summary, temporary media copies for the
// system player, and temporary packages for extension installs. No CEF and no window code: CEF
// callbacks, prompts, the store and UI notifications come through seams. Tests: tests/dljobs_test.cpp.
//
// A Jobs belongs to one thread (NeonNet's is used on the window thread), except BumpSeq() and
// Seq() which may be called from the IO thread.
#pragma once
#include "downloads.h"
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace dljobs {

// Matches store::DownloadState.
enum class StoreState { Active = 0, Complete = 1, Canceled = 2, Interrupted = 3 };

// Summary shown in the status bar and sent to the toolbar.
struct Status {
    std::wstring text;
    bool active = false;
    int pct = 0;
    int seq = 0;
};

// ---- seams to CEF, the disk/network adapters, and the browser host

struct BeforeCallback {
    virtual ~BeforeCallback() = default;
    virtual void Continue(const std::wstring& path, bool showDialog) = 0;
};

struct ItemCallback {
    virtual ~ItemCallback() = default;
    virtual void Cancel() = 0;
    virtual void Resume() = 0;
};

struct Probe {
    virtual ~Probe() = default;
    virtual void Cancel() = 0;
};

struct DiskHandle : public downloads::Disk {
    virtual bool Wait() = 0;
};

struct Host {
    virtual ~Host() = default;
    virtual uint64_t NowMs() = 0;

    virtual bool AskDownload() = 0;
    virtual void FastSettings(bool& enabled, int& connections) = 0;
    virtual bool IsInternalUrl(const std::wstring& url) = 0;
    virtual std::wstring DefaultSavePath(const std::wstring& cleanName, const std::wstring& mime) = 0;
    virtual std::wstring TempMediaPath(const std::wstring& name, const std::wstring& mime) = 0;
    virtual std::wstring MediaDir() = 0;
    // One temporary extension package, and the folder it lives in. `name` is already a file name
    // (extdl::TempName), not a path; empty when the folder cannot be made.
    virtual std::wstring TempExtPath(const std::wstring& name) = 0;
    virtual std::wstring ExtTempDir() = 0;

    // Return true when the prompt was queued and took ownership of `callback`.
    virtual bool AskMedia(unsigned cefId, const std::wstring& url, const std::wstring& name,
                          const std::wstring& mime, std::unique_ptr<BeforeCallback>& callback) = 0;
    // Return true when the save dialog was queued (SavePathChosen will follow).
    virtual bool AskSavePath(unsigned cefId, const std::wstring& name, const std::wstring& mime) = 0;

    virtual std::unique_ptr<Probe> StartProbe(unsigned cefId, const std::wstring& url) = 0;
    virtual std::unique_ptr<downloads::Network> CreateNetwork(unsigned cefId, const std::wstring& url) = 0;
    virtual std::unique_ptr<DiskHandle> CreateDisk(unsigned cefId, const std::wstring& targetPath) = 0;

    virtual bool UpdateStore(unsigned cefId, const std::wstring& url, const std::wstring& path,
                             const std::wstring& name, long long total, long long received,
                             long long speed, StoreState state, int connections,
                             const std::wstring& category, const std::vector<int>* segs) = 0;
    virtual void ScheduleSave() = 0;
    virtual void SaveNow() = 0;
    virtual void NotifyUi(bool sendState) = 0;

    // Open a finished temporary media file in the system player. Return true when opened;
    // false if no player was found (the host handles moving/alerting).
    virtual bool OpenMediaFile(const std::wstring& path) = 0;
    virtual void DeleteTempFile(const std::wstring& path) = 0;
    virtual std::vector<std::wstring> ListTempFiles(const std::wstring& dir) = 0;
    virtual bool TryDeleteTempFile(const std::wstring& path) = 0;
    virtual void SetTempTimer(bool on) = 0;
};

struct BeforeDownload {
    unsigned cefId = 0;
    std::wstring url;
    std::wstring origUrl;
    std::wstring suggestedName;
    std::wstring mime;
    std::wstring contentDisposition;
    long long knownTotal = 0;
    bool closing = false;
    std::unique_ptr<BeforeCallback> callback;
};

struct DownloadUpdate {
    unsigned cefId = 0;
    std::wstring url;
    std::wstring fullPath;
    long long totalBytes = 0;
    long long receivedBytes = 0;
    long long currentSpeed = 0;
    int percentComplete = -1;
    bool inProgress = false;
    bool complete = false;
    bool canceled = false;
    bool interrupted = false;
};

class Jobs {
public:
    explicit Jobs(Host& host);
    ~Jobs();

    // ---- download lifecycle
    void OnBeforeDownload(BeforeDownload req);
    void OnDownloadUpdated(const DownloadUpdate& upd, std::unique_ptr<ItemCallback> cb);

    // ---- prompt answers
    void SavePathChosen(unsigned cefId, const std::wstring& chosenPath, bool closing);
    void MediaChoice(unsigned cefId, const std::wstring& url, const std::wstring& name,
                     const std::wstring& mime, bool openInPlayer, std::unique_ptr<BeforeCallback> cb);
    // For a media document (no BeforeCallback): remembers the choice by URL before StartDownload.
    void PrepareMediaDoc(const std::wstring& url, const std::wstring& name,
                         const std::wstring& mime, bool openInPlayer);

    // ---- temporary player copy requests
    bool RequestPlayerCopy(const std::wstring& url);
    void ExpectPlayerCopy(const std::wstring& url);

    // ---- fast transfer & probe events
    void OnProbeResponse(unsigned cefId, int status, const std::wstring& contentRange,
                         const std::wstring& finalUrl, bool fromComplete);
    void OnPartData(unsigned cefId, int request, int status, const std::wstring& contentRange,
                    const char* data, size_t length);
    void OnPartDone(unsigned cefId, int request);
    void OnDiskWritten(unsigned cefId, bool inPlace);

    // ---- actions & shutdown
    bool Cancel(unsigned cefId);
    void CloseAll();
    void SweepTemp();

    // ---- status summary
    Status CurrentStatus() const;
    int Seq() const { return seq_.load(); }
    void BumpSeq() { seq_.fetch_add(1); }
    bool HasActiveTemp() const;

private:
    enum class Driver { AskingSave, Probing, Fast, Cef, TempMedia, ExtInstall };

    struct Job {
        unsigned cefId = 0;
        Driver driver = Driver::AskingSave;
        std::wstring url;
        std::wstring origUrl;
        std::wstring finalUrl;
        std::wstring targetPath;
        std::wstring name;
        std::wstring mime;
        std::wstring category;
        long long knownTotal = 0;
        int maxConns = 8;
        std::unique_ptr<BeforeCallback> beforeCb;
        std::unique_ptr<ItemCallback> itemCb;
        std::unique_ptr<Probe> probe;
        std::unique_ptr<downloads::Network> network;
        std::unique_ptr<DiskHandle> disk;
        std::unique_ptr<downloads::Transfer> transfer;   // declared after the two it uses
        uint64_t lastUiTick = 0;
        uint64_t lastSpeedTick = 0;
        long long lastSpeedBytes = 0;
        long long curSpeed = 0;
        std::wstring progressText;   // its last status line while running; empty: nothing to show yet
        int progressPct = 0;
        bool probeDone = false;
        bool over = false;
    };

    void StartSaveJob(unsigned cefId, const std::wstring& url, const std::wstring& origUrl,
                      const std::wstring& suggestedName, const std::wstring& mime,
                      long long knownTotal, std::unique_ptr<BeforeCallback> cb);
    void StartTempMedia(unsigned cefId, const std::wstring& tmpPath, std::unique_ptr<BeforeCallback> cb);
    void StartExtInstall(unsigned cefId, const std::wstring& tmpPath, std::unique_ptr<BeforeCallback> cb);
    void StartFastOrCef(const std::shared_ptr<Job>& job);
    void StartTurboSegments(const std::shared_ptr<Job>& job, long long total);
    void FallbackToCef(const std::shared_ptr<Job>& job);
    void ReportFastProgress(const std::shared_ptr<Job>& job, bool force);
    void FinalizeFast(const std::shared_ptr<Job>& job, StoreState finalState);
    void ShowRunning();   // after one ended: the status line goes back to a download that still runs
    void HandleTempUpdate(const std::shared_ptr<Job>& job, const DownloadUpdate& upd,
                          std::unique_ptr<ItemCallback> cb, const std::wstring& name);
    void HandleExtUpdate(const std::shared_ptr<Job>& job, const DownloadUpdate& upd);
    int SweepMediaDir();
    int SweepExtDir();
    bool HasActiveExt() const;
    bool ConsumePending(std::wstring& pending, const std::wstring& url, const std::wstring& origUrl);

    Host& host_;
    std::map<unsigned, std::shared_ptr<Job>> jobs_;
    std::unordered_set<unsigned> ownedByFast_;
    std::unordered_set<unsigned> extIds_;   // download ids that are an extension install
    std::map<unsigned, std::unique_ptr<ItemCallback>> earlyItemCbs_;
    std::map<std::wstring, uint64_t> tempOpened_;
    std::map<std::wstring, uint64_t> extFinished_;   // temporary extension package -> when it finished
    std::wstring pendingPlayerUrl_;
    std::wstring pendingSaveUrl_;
    uint64_t lastPlayerReqMs_ = 0;
    bool hasPlayerReq_ = false;
    std::wstring statusText_;
    bool dlActive_ = false;
    int dlPct_ = 0;
    std::atomic<int> seq_{ 0 };
};

}  // namespace dljobs
