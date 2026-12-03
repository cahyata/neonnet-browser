// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "dljobs.h"
#include "extdl.h"
#include <algorithm>
#include <cwctype>

namespace dljobs {

namespace {

// How long a finished extension package is left alone: Chromium reads it after the download ends.
constexpr uint64_t EXT_KEEP_MS = 30000;

std::wstring FileNameOf(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool IsHttpScheme(const std::wstring& url) {
    std::wstring low = url;
    for (auto& c : low) c = (wchar_t)towlower(c);
    return low.rfind(L"https://", 0) == 0 || low.rfind(L"http://", 0) == 0;
}

}  // namespace

Jobs::Jobs(Host& host) : host_(host) {}
Jobs::~Jobs() = default;

bool Jobs::ConsumePending(std::wstring& pending, const std::wstring& url, const std::wstring& origUrl) {
    if (pending.empty() || (pending != url && pending != origUrl)) return false;
    pending.clear();
    return true;
}

void Jobs::OnBeforeDownload(BeforeDownload req) {
    // An extension from the Chrome Web Store: Chromium installs the package once this download
    // finishes, so it goes to a temporary file of its own and never into the downloads list.
    if (!req.closing && extdl::IsWebStoreInstall(req.url, req.origUrl, req.mime)) {
        const std::wstring tmp = host_.TempExtPath(extdl::TempName(req.suggestedName));
        if (!tmp.empty()) {
            StartExtInstall(req.cefId, tmp, std::move(req.callback));
            return;
        }
    }
    const bool forPlayer = ConsumePending(pendingPlayerUrl_, req.url, req.origUrl);
    const bool forSave = ConsumePending(pendingSaveUrl_, req.url, req.origUrl);
    if (!forPlayer && !forSave && !req.closing &&
        downloads::Unplayable(req.mime) && !downloads::Attachment(req.contentDisposition)) {
        if (host_.AskMedia(req.cefId, req.url, req.suggestedName, req.mime, req.callback)) return;
    }
    if (forPlayer) {
        std::wstring tmp = host_.TempMediaPath(req.suggestedName, req.mime);
        if (!tmp.empty()) {
            StartTempMedia(req.cefId, tmp, std::move(req.callback));
            return;
        }
    }
    StartSaveJob(req.cefId, req.url, req.origUrl, req.suggestedName, req.mime,
                 req.knownTotal, std::move(req.callback));
}

void Jobs::MediaChoice(unsigned cefId, const std::wstring& url, const std::wstring& name,
                       const std::wstring& mime, bool openInPlayer, std::unique_ptr<BeforeCallback> cb) {
    if (openInPlayer) {
        std::wstring tmp = host_.TempMediaPath(name, mime);
        if (!tmp.empty()) {
            StartTempMedia(cefId, tmp, std::move(cb));
            return;
        }
    }
    StartSaveJob(cefId, url, url, name, mime, 0, std::move(cb));
}

void Jobs::PrepareMediaDoc(const std::wstring& url, const std::wstring& name,
                           const std::wstring& mime, bool openInPlayer) {
    if (openInPlayer && host_.TempMediaPath(name, mime).empty()) openInPlayer = false;
    (openInPlayer ? pendingPlayerUrl_ : pendingSaveUrl_) = url;
}

bool Jobs::RequestPlayerCopy(const std::wstring& url) {
    if (!IsHttpScheme(url) || HasActiveTemp()) return false;
    const uint64_t now = host_.NowMs();
    if (hasPlayerReq_ && now - lastPlayerReqMs_ < 5000) return false;
    hasPlayerReq_ = true;
    lastPlayerReqMs_ = now;
    pendingPlayerUrl_ = url;
    return true;
}

void Jobs::ExpectPlayerCopy(const std::wstring& url) {
    pendingPlayerUrl_ = url;
}

void Jobs::StartTempMedia(unsigned cefId, const std::wstring& tmpPath, std::unique_ptr<BeforeCallback> cb) {
    auto job = std::make_shared<Job>();
    job->cefId = cefId;
    job->driver = Driver::TempMedia;
    job->targetPath = tmpPath;
    auto early = earlyItemCbs_.find(cefId);
    if (early != earlyItemCbs_.end()) {
        job->itemCb = std::move(early->second);
        earlyItemCbs_.erase(early);
    }
    jobs_[cefId] = job;
    if (cb) cb->Continue(tmpPath, false);
}

void Jobs::StartExtInstall(unsigned cefId, const std::wstring& tmpPath, std::unique_ptr<BeforeCallback> cb) {
    auto job = std::make_shared<Job>();
    job->cefId = cefId;
    job->driver = Driver::ExtInstall;
    job->targetPath = tmpPath;
    auto early = earlyItemCbs_.find(cefId);
    if (early != earlyItemCbs_.end()) {
        job->itemCb = std::move(early->second);
        earlyItemCbs_.erase(early);
    }
    jobs_[cefId] = job;
    extIds_.insert(cefId);
    if (cb) cb->Continue(tmpPath, false);
}

void Jobs::StartSaveJob(unsigned cefId, const std::wstring& url, const std::wstring& origUrl,
                        const std::wstring& suggestedName, const std::wstring& mime,
                        long long knownTotal, std::unique_ptr<BeforeCallback> cb) {
    const std::wstring cleanName = downloads::CleanName(suggestedName);

    auto job = std::make_shared<Job>();
    job->cefId = cefId;
    job->driver = Driver::AskingSave;
    job->url = url;
    job->origUrl = origUrl;
    job->name = cleanName;
    job->mime = mime;
    job->category = downloads::Category(cleanName, mime);
    job->knownTotal = knownTotal;
    job->beforeCb = std::move(cb);
    auto early = earlyItemCbs_.find(cefId);
    if (early != earlyItemCbs_.end()) {
        job->itemCb = std::move(early->second);
        earlyItemCbs_.erase(early);
    }
    jobs_[cefId] = job;

    if (host_.AskDownload()) {
        if (host_.AskSavePath(cefId, job->name, job->mime)) return;
    }
    job->targetPath = host_.DefaultSavePath(cleanName, mime);
    StartFastOrCef(job);
}

void Jobs::SavePathChosen(unsigned cefId, const std::wstring& chosenPath, bool closing) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) return;
    std::shared_ptr<Job> job = it->second;
    if (job->over || job->driver != Driver::AskingSave) return;

    if (chosenPath.empty() || closing) {
        ownedByFast_.insert(cefId);
        jobs_.erase(it);
        job->over = true;
        job->beforeCb.reset();
        if (job->itemCb) { job->itemCb->Cancel(); job->itemCb.reset(); }
        return;
    }
    job->targetPath = chosenPath;
    job->name = FileNameOf(chosenPath);
    job->category = downloads::Category(job->name, job->mime);
    StartFastOrCef(job);
}

void Jobs::StartFastOrCef(const std::shared_ptr<Job>& job) {
    if (!job || job->over) return;
    if (host_.UpdateStore(job->cefId, job->url, job->targetPath, job->name,
                          job->knownTotal, 0, 0, StoreState::Active, 1, job->category, nullptr))
        host_.ScheduleSave();
    dlActive_ = true;
    dlPct_ = 0;
    seq_.fetch_add(1);
    host_.NotifyUi(true);

    bool fastEnabled = false;
    int conns = 0;
    host_.FastSettings(fastEnabled, conns);
    job->maxConns = conns;

    const bool isHttp = IsHttpScheme(job->url) && !host_.IsInternalUrl(job->url);
    const bool tooSmall = (job->knownTotal > 0 && job->knownTotal < downloads::SPLIT_FROM);

    if (!fastEnabled || conns <= 1 || !isHttp || tooSmall) {
        FallbackToCef(job);
        return;
    }

    job->driver = Driver::Probing;
    job->probe = host_.StartProbe(job->cefId, job->url);
    if (!job->probe) {
        FallbackToCef(job);
    }
}

void Jobs::OnProbeResponse(unsigned cefId, int status, const std::wstring& contentRange,
                           const std::wstring& finalUrl, bool fromComplete) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) return;
    std::shared_ptr<Job> job = it->second;
    if (job->probeDone || job->over || job->driver != Driver::Probing) return;
    if (!fromComplete && (status == 0 || (status >= 300 && status < 400))) return;

    job->probeDone = true;
    const long long total = status > 0 ? downloads::SizeInParts(status, contentRange, job->knownTotal) : 0;
    job->finalUrl = finalUrl.empty() ? job->url : finalUrl;
    std::unique_ptr<Probe> probe = std::move(job->probe);
    if (!fromComplete && probe) probe->Cancel();

    if (total >= downloads::SPLIT_FROM) {
        StartTurboSegments(job, total);
    } else {
        FallbackToCef(job);
    }
}

void Jobs::FallbackToCef(const std::shared_ptr<Job>& job) {
    if (!job || job->over || job->transfer) return;
    job->over = true;
    job->driver = Driver::Cef;
    if (job->beforeCb) {
        job->beforeCb->Continue(job->targetPath, false);
        job->beforeCb.reset();
    }
    if (job->itemCb) job->itemCb->Resume();   // kept: it also cancels the download
}

void Jobs::StartTurboSegments(const std::shared_ptr<Job>& job, long long total) {
    if (!job || job->over || job->transfer) return;

    ownedByFast_.insert(job->cefId);
    job->driver = Driver::Fast;
    job->beforeCb.reset();
    if (job->itemCb) {
        job->itemCb->Cancel();
        job->itemCb.reset();
    }
    earlyItemCbs_.erase(job->cefId);

    const std::wstring& url = job->finalUrl.empty() ? job->url : job->finalUrl;
    job->network = host_.CreateNetwork(job->cefId, url);
    job->disk = host_.CreateDisk(job->cefId, job->targetPath);
    if (!job->network || !job->disk) {
        FinalizeFast(job, StoreState::Interrupted);
        return;
    }

    const std::weak_ptr<Job> weak = job;
    job->transfer = std::make_unique<downloads::Transfer>(
        *job->network, *job->disk, total, job->maxConns,
        [this, weak](bool now) {
            if (auto j = weak.lock()) ReportFastProgress(j, now);
        },
        [this, weak](downloads::State state) {
            if (auto j = weak.lock()) {
                FinalizeFast(j, state == downloads::State::Complete ? StoreState::Complete :
                                state == downloads::State::Canceled ? StoreState::Canceled :
                                StoreState::Interrupted);
            }
        });
    job->lastUiTick = job->lastSpeedTick = host_.NowMs();
    job->transfer->Start();
}

void Jobs::OnPartData(unsigned cefId, int request, int status, const std::wstring& contentRange,
                      const char* data, size_t length) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) return;
    std::shared_ptr<Job> job = it->second;
    if (job->transfer) job->transfer->Data(request, status, contentRange, data, length);
}

void Jobs::OnPartDone(unsigned cefId, int request) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) return;
    std::shared_ptr<Job> job = it->second;
    if (job->transfer) job->transfer->Done(request);
}

void Jobs::OnDiskWritten(unsigned cefId, bool inPlace) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) return;
    std::shared_ptr<Job> job = it->second;
    if (!job->transfer) return;
    if (inPlace) job->transfer->Written(true);
    else job->transfer->DiskFailed();
}

void Jobs::ReportFastProgress(const std::shared_ptr<Job>& job, bool force) {
    if (!job || job->over || !job->transfer || job->transfer->state() != downloads::State::Running) return;
    const uint64_t now = host_.NowMs();
    if (!force && now - job->lastUiTick < 120) return;
    job->lastUiTick = now;

    const downloads::Transfer& transfer = *job->transfer;
    const long long total = transfer.size();
    const long long received = transfer.received();

    const uint64_t dt = now - job->lastSpeedTick;
    if (dt >= 400) {
        const long long db = received - job->lastSpeedBytes;
        const long long inst = (db > 0 && dt > 0) ? (db * 1000LL) / (long long)dt : 0;
        job->curSpeed = job->curSpeed > 0 ? (job->curSpeed * 2 + inst * 3) / 5 : inst;
        job->lastSpeedBytes = received;
        job->lastSpeedTick = now;
    }

    const std::vector<int> segPct = transfer.PartPercents();
    const int conns = transfer.connections();
    host_.UpdateStore(job->cefId, job->url, job->targetPath, job->name,
                      total, received, job->curSpeed, StoreState::Active, conns, job->category, &segPct);
    const int pct = total > 0 ? (int)std::min(100LL, (received * 100) / total) : 0;
    dlActive_ = true;
    dlPct_ = pct;
    statusText_ = (conns > 1 ? (L"TURBO [" + std::to_wstring(conns) + L"x] ") : L"DOWNLOADING ") +
                  job->name + L" " + std::to_wstring(pct) + L"%";
    job->progressText = statusText_;
    job->progressPct = pct;
    seq_.fetch_add(1);
    host_.NotifyUi(true);
}

void Jobs::FinalizeFast(const std::shared_ptr<Job>& job, StoreState finalState) {
    if (!job) return;
    const downloads::Transfer* transfer = job->transfer.get();
    const long long total = transfer ? transfer->size() : 0;
    const long long received = transfer ? transfer->received() : 0;
    host_.UpdateStore(job->cefId, job->url, job->targetPath, job->name,
                      total, finalState == StoreState::Complete ? total : received, 0,
                      finalState, transfer ? transfer->connections() : 1, job->category, nullptr);
    jobs_.erase(job->cefId);
    if (finalState == StoreState::Complete) {
        dlActive_ = false;
        dlPct_ = 100;
        statusText_ = L"DOWNLOADED " + job->name;
    } else {
        dlActive_ = false;
        dlPct_ = 0;
        statusText_.clear();
    }
    ShowRunning();
    seq_.fetch_add(1);
    host_.SaveNow();
    host_.ScheduleSave();
    host_.NotifyUi(true);
}

void Jobs::OnDownloadUpdated(const DownloadUpdate& upd, std::unique_ptr<ItemCallback> cb) {
    if (extIds_.count(upd.cefId)) {
        auto it = jobs_.find(upd.cefId);
        if (it != jobs_.end() && it->second) {
            if (cb) it->second->itemCb = std::move(cb);
            HandleExtUpdate(it->second, upd);
        }
        return;
    }

    if (ownedByFast_.count(upd.cefId)) {
        if (cb && !upd.canceled) cb->Cancel();
        earlyItemCbs_.erase(upd.cefId);
        return;
    }

    auto it = jobs_.find(upd.cefId);
    if (it != jobs_.end() && it->second) {
        std::shared_ptr<Job> job = it->second;
        if (job->driver == Driver::AskingSave || job->driver == Driver::Probing || job->driver == Driver::Fast) {
            if (cb) {
                job->itemCb = std::move(cb);
                if (job->driver == Driver::Fast) {
                    if (!upd.canceled) job->itemCb->Cancel();
                    job->itemCb.reset();
                }
            }
            return;
        }
        if (job->driver == Driver::TempMedia) {
            HandleTempUpdate(job, upd, std::move(cb), FileNameOf(upd.fullPath));
            return;
        }
    }

    if (cb) {
        if (it != jobs_.end() && it->second) it->second->itemCb = std::move(cb);
        else earlyItemCbs_[upd.cefId] = std::move(cb);
    }

    if (upd.fullPath.empty() && upd.inProgress) return;

    const std::wstring name = FileNameOf(upd.fullPath);
    const StoreState state = upd.complete ? StoreState::Complete :
                             upd.canceled ? StoreState::Canceled :
                             upd.interrupted ? StoreState::Interrupted : StoreState::Active;
    if (state != StoreState::Active) {
        if (it != jobs_.end()) jobs_.erase(it);
        earlyItemCbs_.erase(upd.cefId);
    }

    if (host_.UpdateStore(upd.cefId, upd.url, upd.fullPath, L"", upd.totalBytes, upd.receivedBytes,
                          upd.currentSpeed, state, 0, L"", nullptr))
        host_.ScheduleSave();

    if (upd.complete) {
        statusText_ = L"DOWNLOADED " + name;
        dlActive_ = false;
        dlPct_ = 100;
        ShowRunning();
    } else if (upd.canceled || upd.interrupted) {
        statusText_.clear();
        dlActive_ = false;
        dlPct_ = 0;
        ShowRunning();
    } else if (upd.inProgress && !name.empty()) {
        const int pct = std::max(0, upd.percentComplete);
        dlActive_ = true;
        dlPct_ = pct;
        statusText_ = L"DOWNLOADING " + name + L" " + std::to_wstring(pct) + L"%";
        auto running = jobs_.find(upd.cefId);
        if (running != jobs_.end() && running->second) {
            running->second->progressText = statusText_;
            running->second->progressPct = pct;
        }
    }
    seq_.fetch_add(1);
    host_.NotifyUi(true);
}

void Jobs::HandleTempUpdate(const std::shared_ptr<Job>& job, const DownloadUpdate& upd,
                            std::unique_ptr<ItemCallback> cb, const std::wstring& name) {
    const std::wstring tmpPath = job->targetPath;
    if (upd.complete) {
        jobs_.erase(upd.cefId);
        statusText_.clear();
        ShowRunning();
        const std::wstring openPath = upd.fullPath.empty() ? tmpPath : upd.fullPath;
        // noted first: opening can run the message loop, and with it a sweep
        tempOpened_[openPath] = host_.NowMs();
        host_.SetTempTimer(true);
        if (!host_.OpenMediaFile(openPath)) tempOpened_.erase(openPath);
    } else if (upd.canceled || upd.interrupted) {
        jobs_.erase(upd.cefId);
        statusText_.clear();
        ShowRunning();
        host_.DeleteTempFile(tmpPath);
    } else {
        if (cb) job->itemCb = std::move(cb);
        statusText_ = L"PREPARING " + name + L" " + std::to_wstring(std::max(0, upd.percentComplete)) + L"%";
    }
    host_.NotifyUi(false);
}

// An extension package is not a download the list shows: on completion Chromium still has to read
// it, so the file is left for the sweep to delete once it is old enough and no longer held open.
void Jobs::HandleExtUpdate(const std::shared_ptr<Job>& job, const DownloadUpdate& upd) {
    const std::wstring tmpPath = job->targetPath;
    if (upd.complete) {
        jobs_.erase(upd.cefId);
        extFinished_[tmpPath] = host_.NowMs();
        host_.SetTempTimer(true);
    } else if (upd.canceled || upd.interrupted) {
        jobs_.erase(upd.cefId);
        host_.DeleteTempFile(tmpPath);
        host_.SetTempTimer(true);   // Windows may still have held it: the sweep retries
    }
}

// A copy for the system player has no progress text here: it is not a download the list shows.
void Jobs::ShowRunning() {
    for (const auto& kv : jobs_) {
        if (!kv.second || kv.second->progressText.empty()) continue;
        statusText_ = kv.second->progressText;
        dlActive_ = true;
        dlPct_ = kv.second->progressPct;
        return;
    }
}

bool Jobs::Cancel(unsigned cefId) {
    auto it = jobs_.find(cefId);
    if (it == jobs_.end() || !it->second) {
        auto early = earlyItemCbs_.find(cefId);
        if (early == earlyItemCbs_.end()) return false;
        if (early->second) early->second->Cancel();
        earlyItemCbs_.erase(early);
        return true;
    }
    std::shared_ptr<Job> job = it->second;
    if (job->driver == Driver::Cef || job->driver == Driver::TempMedia || job->driver == Driver::ExtInstall) {
        if (job->itemCb) job->itemCb->Cancel();
        return true;
    }
    ownedByFast_.insert(cefId);
    job->beforeCb.reset();
    if (job->itemCb) {
        job->itemCb->Cancel();
        job->itemCb.reset();
    }
    earlyItemCbs_.erase(cefId);
    if (job->transfer) {
        job->transfer->Cancel();
        return true;
    }
    job->over = true;
    if (job->probe) {
        job->probe->Cancel();
        job->probe.reset();
    }
    FinalizeFast(job, StoreState::Canceled);
    return true;
}

void Jobs::CloseAll() {
    auto copy = jobs_;
    for (auto& kv : copy) {
        const std::shared_ptr<Job>& job = kv.second;
        if (!job) continue;
        if (job->driver != Driver::AskingSave && job->driver != Driver::Probing && job->driver != Driver::Fast)
            continue;
        if (job->transfer && job->transfer->state() == downloads::State::Finishing) {
            job->transfer->Written(job->disk ? job->disk->Wait() : false);
        } else {
            Cancel(kv.first);
            if (job->disk) job->disk->Wait();
        }
    }
}

void Jobs::SweepTemp() {
    host_.SetTempTimer(SweepMediaDir() + SweepExtDir() > 0);
}

int Jobs::SweepMediaDir() {
    const std::wstring dir = host_.MediaDir();
    if (dir.empty() || HasActiveTemp()) return 0;
    const uint64_t now = host_.NowMs();
    int left = 0;
    for (const std::wstring& p : host_.ListTempFiles(dir)) {
        auto it = tempOpened_.find(p);
        if (it != tempOpened_.end() && now - it->second < 120000) {
            left++;
            continue;
        }
        if (host_.TryDeleteTempFile(p)) {
            if (it != tempOpened_.end()) tempOpened_.erase(it);
        } else {
            left++;
        }
    }
    return left;
}

// The folder of extension packages is NeonNet's own: anything in it that is not being downloaded
// belongs to an install that is over, or to a run that has ended.
int Jobs::SweepExtDir() {
    const std::wstring dir = host_.ExtTempDir();
    if (dir.empty() || HasActiveExt()) return 0;
    const uint64_t now = host_.NowMs();
    int left = 0;
    for (const std::wstring& p : host_.ListTempFiles(dir)) {
        auto it = extFinished_.find(p);
        if (it != extFinished_.end() && now - it->second < EXT_KEEP_MS) {
            left++;
            continue;
        }
        if (host_.TryDeleteTempFile(p)) {
            if (it != extFinished_.end()) extFinished_.erase(it);
        } else {
            left++;
        }
    }
    return left;
}

Status Jobs::CurrentStatus() const {
    return { statusText_, dlActive_, dlPct_, seq_.load() };
}

bool Jobs::HasActiveTemp() const {
    for (const auto& kv : jobs_) {
        if (kv.second && kv.second->driver == Driver::TempMedia) return true;
    }
    return false;
}

bool Jobs::HasActiveExt() const {
    for (const auto& kv : jobs_) {
        if (kv.second && kv.second->driver == Driver::ExtInstall) return true;
    }
    return false;
}

}  // namespace dljobs
