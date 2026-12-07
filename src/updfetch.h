// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// One update check, from the network to an installer ready to run (see "Auto update" in
// docs/ARCHITECTURE.md): asks GitHub for the latest release, remembers that it asked, decides whether
// the release is newer, and in download mode fetches the checksum and the installer, verifies both,
// and stores the installer under its final name. Every error message the user can see is decided here.
//
// Nothing in this module calls a Windows, CEF or registry function, or the network: updwin.cpp supplies
// a Host (WinHTTP, files, the LastUpdateCheck value, the reports to the window) and takes an Outcome
// back. The parsers are upd::ParseLatest() and upd::ParseShaFile() in updater.h, which are pure as
// well. tests/updfetch_test.cpp runs the whole sequence against a fake Host.
#pragma once
#include <cstddef>
#include <functional>
#include <string>

namespace updfetch {

// What Download() did. CannotCreate: the part file could not be created at all; Failed: the transfer
// started but did not finish.
enum class Downloaded { Ok, Failed, CannotCreate };

// Everything the sequence needs from outside itself.
class Host {
public:
    virtual ~Host() = default;
    // HTTPS GET into memory. True only for HTTP 200. `status` receives the HTTP code (0 when there was
    // no answer). A body longer than `maxBytes` is a failure.
    virtual bool GetText(const std::wstring& url, size_t maxBytes, std::string& body, unsigned long& status) = 0;
    // HTTPS GET into `partPath`, creating the file. Progress is called while it runs, with the bytes
    // received and the total (0 when the server did not say).
    virtual Downloaded Download(const std::wstring& url, const std::wstring& partPath,
                                const std::function<void(unsigned long long got, unsigned long long total)>& progress,
                                unsigned long& status) = 0;
    // Lower-case hex SHA-256 of a file. False when it cannot be read.
    virtual bool Sha256(const std::wstring& path, std::string& hex) = 0;
    // Whether the file ends with the installer's NEONPAK1 footer.
    virtual bool HasPayloadFooter(const std::wstring& path) = 0;
    // Creates the folder (and its parents) when it is not there. Failing is not an error: the download
    // then fails on its own.
    virtual void EnsureDir(const std::wstring& dir) = 0;
    virtual void Remove(const std::wstring& path) = 0;
    // Moves `from` over `to`, replacing it. False when it cannot.
    virtual bool Replace(const std::wstring& from, const std::wstring& to) = 0;
    // Keeps the time of the check that just succeeded (the LastUpdateCheck value).
    virtual void Checked(unsigned long long nowMs) = 0;
    virtual unsigned long long NowMs() = 0;
    // A download's percent changed; `version` is the release's.
    virtual void Progress(int percent, const std::wstring& version) = 0;
};

// What the check works with: the repository it asks (UPDATE_REPO), the version that runs now
// (APP_VERSION), and the folder the installer is stored in.
struct Config {
    std::wstring repo;
    std::wstring currentVersion;
    std::wstring updatesDir;
};

// How the check ended. Failed: `error` says why. UpToDate: `version` and `page` are the release's.
// Available: a newer release, `version` and `page`, nothing downloaded. Ready: `path` is the verified
// installer.
struct Outcome {
    enum class Kind { Failed, UpToDate, Available, Ready };
    Kind kind = Kind::Failed;
    std::wstring version;
    std::wstring page;
    std::wstring path;
    std::wstring error;
    std::string sha;   // Ready: the lower-case SHA-256 the installer was checked against
};

// Runs one check. `download` false stops after a newer release was found (Available); true also
// fetches and verifies the installer (Ready).
Outcome Run(Host& host, const Config& config, bool download);

}  // namespace updfetch
