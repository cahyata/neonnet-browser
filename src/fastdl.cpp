// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The CEF and Windows half of the fast download, and the host that answers dljobs::Jobs.
// See fastdl.h for the seam and docs/ARCHITECTURE.md for how a fast download runs.

#include "fastdl.h"

#include <cwctype>
#include <map>

#include "include/cef_request.h"
#include "include/cef_response.h"
#include "include/cef_urlrequest.h"
#include "requests.h"
#include "settings.h"
#include "store.h"

namespace fastdl {
namespace {

CefRefPtr<CefRequest> FastRequest(const std::wstring& url, long long from, long long to) {
    CefRefPtr<CefRequest> req = CefRequest::Create();
    req->SetURL(url);
    req->SetMethod("GET");
    req->SetFlags(UR_FLAG_SKIP_CACHE | UR_FLAG_DISABLE_CACHE | UR_FLAG_ALLOW_STORED_CREDENTIALS);
    CefRequest::HeaderMap hm;
    hm.insert(std::make_pair("Range", "bytes=" + std::to_string(from) + "-" + std::to_string(to)));
    hm.insert(std::make_pair("Accept", "*/*"));
    req->SetHeaderMap(hm);
    return req;
}

class FastProbeClient : public CefURLRequestClient {
public:
    FastProbeClient(unsigned cefId, Reporter& reporter) : cefId_(cefId), reporter_(reporter) {}
    void CheckResponse(CefRefPtr<CefURLRequest> request, bool fromComplete) {
        CefRefPtr<FastProbeClient> self(this);
        CefRefPtr<CefResponse> resp = request->GetResponse();
        int status = resp ? resp->GetStatus() : 0;
        std::wstring cr = resp ? resp->GetHeaderByName("Content-Range").ToWString() : std::wstring();
        std::wstring rurl = resp ? resp->GetURL().ToWString() : std::wstring();
        reporter_.OnProbeResponse(cefId_, status, cr, rurl, fromComplete);
    }
    void OnRequestComplete(CefRefPtr<CefURLRequest> request) override { CheckResponse(request, true); }
    void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
    void OnDownloadProgress(CefRefPtr<CefURLRequest> request, int64_t, int64_t) override { CheckResponse(request, false); }
    void OnDownloadData(CefRefPtr<CefURLRequest> request, const void*, size_t) override { CheckResponse(request, false); }
    bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override {
        return false;
    }
private:
    unsigned cefId_;
    Reporter& reporter_;
    IMPLEMENT_REFCOUNTING(FastProbeClient);
};

class CefProbeAdapter : public dljobs::Probe {
public:
    explicit CefProbeAdapter(CefRefPtr<CefURLRequest> req) : req_(std::move(req)) {}
    void Cancel() override { if (req_) { req_->Cancel(); req_ = nullptr; } }
private:
    CefRefPtr<CefURLRequest> req_;
};

// The network of a transfer: one CEF request per part, in the context the pages use.
class FastNetwork : public downloads::Network {
public:
    // The requests in flight, by number. A client sees them only as long as the network lives: CEF
    // reports a canceled request later, when its download may be gone.
    using Open = std::map<int, CefRefPtr<CefURLRequest>>;
    FastNetwork(unsigned cefId, std::wstring url, Reporter& reporter, CefRefPtr<CefRequestContext> ctx)
        : cefId_(cefId), url_(std::move(url)), reporter_(reporter), ctx_(std::move(ctx)) {}
    int Request(long long from, long long to) override;
    void Cancel(int request) override {
        auto it = open_->find(request);
        if (it == open_->end()) return;
        CefRefPtr<CefURLRequest> r = it->second;
        open_->erase(it);
        r->Cancel();
    }
private:
    unsigned cefId_;
    std::wstring url_;
    Reporter& reporter_;
    CefRefPtr<CefRequestContext> ctx_;
    std::shared_ptr<Open> open_ = std::make_shared<Open>();
    int last_ = 0;
};

// Hands what one request of a transfer receives on to it.
class FastPartClient : public CefURLRequestClient {
public:
    FastPartClient(std::weak_ptr<FastNetwork::Open> open, unsigned cefId, int request, Reporter& reporter)
        : open_(std::move(open)), cefId_(cefId), request_(request), reporter_(reporter) {}
    void OnRequestComplete(CefRefPtr<CefURLRequest>) override {
        CefRefPtr<FastPartClient> self(this);   // forgetting the request may drop the last reference
        if (auto open = open_.lock()) open->erase(request_);
        reporter_.OnPartDone(cefId_, request_);
    }
    void OnUploadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
    void OnDownloadProgress(CefRefPtr<CefURLRequest>, int64_t, int64_t) override {}
    void OnDownloadData(CefRefPtr<CefURLRequest> request, const void* data, size_t length) override {
        CefRefPtr<FastPartClient> self(this);
        CefRefPtr<CefResponse> resp = request->GetResponse();
        reporter_.OnPartData(cefId_, request_, resp ? resp->GetStatus() : 0,
                             resp ? resp->GetHeaderByName("Content-Range").ToWString() : std::wstring(),
                             static_cast<const char*>(data), length);
    }
    bool GetAuthCredentials(bool, const CefString&, int, const CefString&, const CefString&, CefRefPtr<CefAuthCallback>) override {
        return false;
    }
private:
    std::weak_ptr<FastNetwork::Open> open_;
    unsigned cefId_;
    int request_;
    Reporter& reporter_;
    IMPLEMENT_REFCOUNTING(FastPartClient);
};

int FastNetwork::Request(long long from, long long to) {
    const int id = ++last_;
    CefRefPtr<CefURLRequest> r = CefURLRequest::Create(FastRequest(url_, from, to),
                                                       new FastPartClient(open_, cefId_, id, reporter_), ctx_);
    if (!r) return 0;
    (*open_)[id] = r;
    return id;
}

// Reports the disk to the window, which is where the transfer hears about it.
class WinDiskHandle : public dljobs::DiskHandle {
public:
    WinDiskHandle(unsigned cefId, const std::wstring& targetPath, std::function<HWND()> window, UINT msg)
        : file_(targetPath,
                [window, msg, cefId] { if (HWND w = window()) PostMessageW(w, msg, 4, (LPARAM)cefId); },
                [window, msg, cefId](bool inPlace) {
                    if (HWND w = window()) PostMessageW(w, msg, inPlace ? 3 : 4, (LPARAM)cefId);
                }) {}
    void Write(long long offset, std::vector<char> data) override { file_.Write(offset, std::move(data)); }
    void Finish() override { file_.Finish(); }
    void Abort() override { file_.Abort(); }
    bool Wait() override { return file_.Wait(); }
private:
    downloads::PartFile file_;
};

}  // namespace

Host::Host(Env env, Reporter& reporter) : env_(std::move(env)), reporter_(reporter) {}

uint64_t Host::NowMs() { return GetTickCount64(); }

bool Host::AskDownload() { return settings::Flag(settings::Id::AskDownload); }

void Host::FastSettings(bool& enabled, int& connections) {
    enabled = settings::Flag(settings::Id::FastDownload);
    connections = settings::Number(settings::Id::FastConnections);
}

bool Host::IsInternalUrl(const std::wstring& url) {
    std::wstring low = url;
    for (auto& c : low) c = (wchar_t)towlower(c);
    return low.rfind(requests::PAGES_ADDRESS, 0) == 0 || low.rfind(requests::TOOLBAR_ADDRESS, 0) == 0;
}

std::wstring Host::DefaultSavePath(const std::wstring& cleanName, const std::wstring& mime) {
    return env_.defaultSavePath(cleanName, mime);
}

std::wstring Host::TempMediaPath(const std::wstring& name, const std::wstring& mime) {
    return env_.tempMediaPath(name, mime);
}

std::wstring Host::MediaDir() { return env_.mediaDir(); }

std::wstring Host::TempExtPath(const std::wstring& name) { return env_.tempExtPath(name); }

std::wstring Host::ExtTempDir() { return env_.extTempDir(); }

bool Host::AskMedia(unsigned cefId, const std::wstring& url, const std::wstring& name,
                    const std::wstring& mime, std::unique_ptr<dljobs::BeforeCallback>& callback) {
    return env_.askMedia(cefId, url, name, mime, callback);
}

bool Host::AskSavePath(unsigned cefId, const std::wstring& name, const std::wstring& mime) {
    return env_.askSavePath(cefId, name, mime);
}

std::unique_ptr<dljobs::Probe> Host::StartProbe(unsigned cefId, const std::wstring& url) {
    CefRefPtr<CefURLRequest> r = CefURLRequest::Create(FastRequest(url, 0, 0),
                                                       new FastProbeClient(cefId, reporter_),
                                                       env_.requestContext());
    return r ? std::make_unique<CefProbeAdapter>(std::move(r)) : nullptr;
}

std::unique_ptr<downloads::Network> Host::CreateNetwork(unsigned cefId, const std::wstring& url) {
    return std::make_unique<FastNetwork>(cefId, url, reporter_, env_.requestContext());
}

std::unique_ptr<dljobs::DiskHandle> Host::CreateDisk(unsigned cefId, const std::wstring& targetPath) {
    return std::make_unique<WinDiskHandle>(cefId, targetPath, env_.window, env_.msgFastDl);
}

bool Host::UpdateStore(unsigned cefId, const std::wstring& url, const std::wstring& path,
                       const std::wstring& name, long long total, long long received,
                       long long speed, dljobs::StoreState state, int connections,
                       const std::wstring& category, const std::vector<int>* segs) {
    return store::DownloadUpdate(cefId, url, path, name, total, received, speed,
                                 static_cast<int>(state), connections, category, segs);
}

void Host::ScheduleSave() { env_.scheduleSave(); }

void Host::SaveNow() { store::SaveIfDirty(); }

void Host::NotifyUi(bool sendState) { env_.notifyUi(sendState); }

bool Host::OpenMediaFile(const std::wstring& path) { return env_.openMediaFile(path); }

void Host::DeleteTempFile(const std::wstring& path) { DeleteFileW(path.c_str()); }

std::vector<std::wstring> Host::ListTempFiles(const std::wstring& dir) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                out.push_back(dir + L"\\" + fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return out;
}

bool Host::TryDeleteTempFile(const std::wstring& path) { return DeleteFileW(path.c_str()) != 0; }

void Host::SetTempTimer(bool on) {
    HWND w = env_.window();
    if (!w) return;
    if (on) SetTimer(w, env_.timerTemp, 20000, nullptr);
    else KillTimer(w, env_.timerTemp);
}

}  // namespace fastdl
