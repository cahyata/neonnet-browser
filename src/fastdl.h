// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The adapters between dljobs::Jobs and what actually fetches, writes and reports a fast
// download: CEF's URL requests (a probe for the file's size, then one per part), a PartFile
// writing the file on its own thread, and the host that answers Jobs' questions from the
// settings, the downloads folder and the window.
//
// Nothing here reaches into main.cpp's global state: the app services the host needs arrive in Env, and
// the events the CEF clients produce go back through Reporter (main.cpp forwards them to
// dljobs::Jobs, which is built after the host).
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "include/cef_request_context.h"
#include "dljobs.h"

namespace fastdl {

// What the host takes from the app. Every field must be set before the host is used; the
// ones that depend on runtime state are functions so the window and the settings are read
// when a download runs, not when the host is built.
struct Env {
    std::function<HWND()> window;   // the main window (progress posts, the temp-file timer)
    UINT msgFastDl = 0;             // posted with a disk event (wParam 3/4) or a save prompt (2)
    UINT msgMedia = 0;              // posted with a new media prompt
    UINT_PTR timerTemp = 0;         // the timer that sweeps the temporary media copies

    std::function<CefRefPtr<CefRequestContext>()> requestContext;   // the context the pages use
    std::function<std::wstring(const std::wstring& name, const std::wstring& mime)> defaultSavePath;
    std::function<std::wstring(const std::wstring& name, const std::wstring& mime)> tempMediaPath;
    std::function<std::wstring()> mediaDir;
    // Where a Chrome Web Store extension package is kept until Chromium has installed it (see extdl.h).
    std::function<std::wstring(const std::wstring& name)> tempExtPath;
    std::function<std::wstring()> extTempDir;
    // Queue the prompt; the app takes ownership of `callback` when it returns true.
    std::function<bool(unsigned cefId, const std::wstring& url, const std::wstring& name,
                       const std::wstring& mime, std::unique_ptr<dljobs::BeforeCallback>& callback)> askMedia;
    std::function<bool(unsigned cefId, const std::wstring& name, const std::wstring& mime)> askSavePath;
    std::function<void()> scheduleSave;
    std::function<void(bool sendState)> notifyUi;
    std::function<bool(const std::wstring& path)> openMediaFile;
};

// What the CEF clients report back to the running downloads.
struct Reporter {
    virtual ~Reporter() = default;
    virtual void OnProbeResponse(unsigned cefId, int status, const std::wstring& contentRange,
                                 const std::wstring& finalUrl, bool fromComplete) = 0;
    virtual void OnPartData(unsigned cefId, int request, int status, const std::wstring& contentRange,
                            const char* data, size_t length) = 0;
    virtual void OnPartDone(unsigned cefId, int request) = 0;
};

// dljobs::Host over CEF and the app's services.
class Host : public dljobs::Host {
public:
    Host(Env env, Reporter& reporter);

    uint64_t NowMs() override;
    bool AskDownload() override;
    void FastSettings(bool& enabled, int& connections) override;
    bool IsInternalUrl(const std::wstring& url) override;
    std::wstring DefaultSavePath(const std::wstring& cleanName, const std::wstring& mime) override;
    std::wstring TempMediaPath(const std::wstring& name, const std::wstring& mime) override;
    std::wstring MediaDir() override;
    std::wstring TempExtPath(const std::wstring& name) override;
    std::wstring ExtTempDir() override;
    bool AskMedia(unsigned cefId, const std::wstring& url, const std::wstring& name,
                  const std::wstring& mime, std::unique_ptr<dljobs::BeforeCallback>& callback) override;
    bool AskSavePath(unsigned cefId, const std::wstring& name, const std::wstring& mime) override;
    std::unique_ptr<dljobs::Probe> StartProbe(unsigned cefId, const std::wstring& url) override;
    std::unique_ptr<downloads::Network> CreateNetwork(unsigned cefId, const std::wstring& url) override;
    std::unique_ptr<dljobs::DiskHandle> CreateDisk(unsigned cefId, const std::wstring& targetPath) override;
    bool UpdateStore(unsigned cefId, const std::wstring& url, const std::wstring& path,
                     const std::wstring& name, long long total, long long received,
                     long long speed, dljobs::StoreState state, int connections,
                     const std::wstring& category, const std::vector<int>* segs) override;
    void ScheduleSave() override;
    void SaveNow() override;
    void NotifyUi(bool sendState) override;
    bool OpenMediaFile(const std::wstring& path) override;
    void DeleteTempFile(const std::wstring& path) override;
    std::vector<std::wstring> ListTempFiles(const std::wstring& dir) override;
    bool TryDeleteTempFile(const std::wstring& path) override;
    void SetTempTimer(bool on) override;

private:
    Env env_;
    Reporter& reporter_;
};

}  // namespace fastdl
