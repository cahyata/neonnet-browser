// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The WinHTTP/file host of the update check and its thread. See updwin.h and "Auto update" in
// docs/ARCHITECTURE.md.

#include "updwin.h"

#include <shlobj.h>

#include <cstring>
#include <memory>

#include "updater.h"

namespace updwin {
namespace {

// The mark of the web: what Windows looks at before it runs a file from the internet (SmartScreen, the
// "this file came from another computer" prompt). The same stream downloads.cpp writes for a download.
void MarkFromInternet(const std::wstring& path) {
    HANDLE h = CreateFileW((path + L":Zone.Identifier").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;   // a drive that cannot hold the mark (FAT32)
    static const char ZONE[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    DWORD written = 0;
    WriteFile(h, ZONE, sizeof(ZONE) - 1, &written, nullptr);
    CloseHandle(h);
}

class Host : public updfetch::Host {
public:
    explicit Host(const Env& env) : env_(env) {}

    bool GetText(const std::wstring& url, size_t maxBytes, std::string& body, unsigned long& status) override {
        DWORD code = 0;
        const bool ok = upd::HttpGet(url, &body, nullptr, maxBytes, nullptr, env_.cancel, &code);
        status = code;
        return ok;
    }
    updfetch::Downloaded Download(const std::wstring& url, const std::wstring& partPath,
                                  const std::function<void(unsigned long long, unsigned long long)>& progress,
                                  unsigned long& status) override {
        HANDLE f = CreateFileW(partPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return updfetch::Downloaded::CannotCreate;
        DWORD code = 0;
        const bool ok = upd::HttpGet(url, nullptr, f, 0, progress, env_.cancel, &code);
        CloseHandle(f);
        status = code;
        return ok ? updfetch::Downloaded::Ok : updfetch::Downloaded::Failed;
    }
    bool Sha256(const std::wstring& path, std::string& hex) override { return upd::Sha256File(path, hex); }
    // The installer ends with the footer build.ps1 appends to the setup stub and its payload.
    bool HasPayloadFooter(const std::wstring& path) override {
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{}; GetFileSizeEx(f, &size);
        char magic[8] = {}; DWORD rd = 0;
        LARGE_INTEGER pos; pos.QuadPart = size.QuadPart - 8;
        bool ok = size.QuadPart > 16 && SetFilePointerEx(f, pos, nullptr, FILE_BEGIN) && ReadFile(f, magic, 8, &rd, nullptr) && rd == 8;
        CloseHandle(f);
        return ok && memcmp(magic, "NEONPAK1", 8) == 0;
    }
    void EnsureDir(const std::wstring& dir) override { SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr); }
    void Remove(const std::wstring& path) override { DeleteFileW(path.c_str()); }
    bool Replace(const std::wstring& from, const std::wstring& to) override {
        MarkFromInternet(from);   // before the installer appears under its name, as for every other download
        return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }
    void Checked(unsigned long long nowMs) override { env_.checked(nowMs); }
    unsigned long long NowMs() override { return env_.nowMs(); }
    void Progress(int percent, const std::wstring& version) override {
        Msg m; m.event = Event::Progress; m.percent = percent; m.version = version;
        env_.report(m);
    }

private:
    const Env& env_;
};

struct StartCtx {
    Env env;
    bool download = false;
};

DWORD WINAPI ThreadMain(LPVOID arg) {
    std::unique_ptr<StartCtx> ctx(static_cast<StartCtx*>(arg));
    Worker(ctx->env, ctx->download);
    return 0;
}

}  // namespace

void Worker(const Env& env, bool download) {
    Host host(env);
    updfetch::Config cfg;
    cfg.repo = env.repo;
    cfg.currentVersion = env.currentVersion;
    cfg.updatesDir = env.updatesDir;
    const updfetch::Outcome o = updfetch::Run(host, cfg, download);
    Msg m;
    m.version = o.version; m.page = o.page; m.path = o.path; m.error = o.error; m.sha = o.sha;
    switch (o.kind) {
    case updfetch::Outcome::Kind::Failed: m.event = Event::Failed; break;
    case updfetch::Outcome::Kind::UpToDate: m.event = Event::UpToDate; break;
    case updfetch::Outcome::Kind::Available: m.event = Event::Available; break;
    case updfetch::Outcome::Kind::Ready: m.event = Event::Ready; break;
    }
    env.report(m);
}

HANDLE Start(const Env& env, bool download) {
    auto* ctx = new StartCtx{ env, download };
    HANDLE h = CreateThread(nullptr, 0, ThreadMain, ctx, 0, nullptr);
    if (!h) delete ctx;
    return h;
}

}  // namespace updwin
