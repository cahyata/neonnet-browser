// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The auto-update state machine (see "Auto update" in docs/ARCHITECTURE.md): what state the updater
// is in, what it knows (the version found, the download's percent, the installer, the release page,
// the last check's result), what the window shows about it, and whether a check is due. The window
// sends events, the updater thread's reports included, and carries out what each transition returns.
// The machine does no I/O, starts no threads and draws nothing, so tests/updstate_test.cpp can run it.
//
// A machine belongs to one thread (NeonNet's is the window thread). Snap() gives a copy for others.
#pragma once
#include <string>

namespace updstate {

// Where the updater is. A check starts from Idle or Available. Downloading and Ready are the way to an
// update that was found and waits for the next close; Available is an update this copy only reports.
enum class State { Idle, Checking, Downloading, Ready, Available };

// How the last check ended. None while a check runs, and after an update was found.
enum class Result { None, UpToDate, Failed };

// The part of the state that the settings page reads (on the IO thread, under a lock).
struct Snapshot {
    State state = State::Idle;
    int percent = 0;               // of the download
    std::wstring version;          // of the update found
    Result result = Result::None;
    std::wstring error;            // why the last check failed
};

// What the status bar notice does. The window owns the notice and its timer.
enum class Notice {
    Keep,       // stays as it is
    Clear,      // goes away
    Checking,   // "CHECKING FOR UPDATES...": stays until the check ends (no timer, no toast)
    Show,       // a timed notice, also shown as a toast
};

// What the window must do after a transition. The machine keeps none of it.
struct Effects {
    bool publish = false;          // the state changed: copy Snap() for the settings page
    Notice notice = Notice::Keep;
    std::wstring text;             // the notice's text, for Checking and Show
    bool startWorker = false;      // StartCheck() accepted: start the updater thread
};

// The update item of the menu.
struct MenuItem {
    enum class Kind { None, Restart, Download };
    Kind kind = Kind::None;
    std::wstring label;
};

// How often the installed copy checks by itself.
constexpr unsigned long long CHECK_INTERVAL_MS = 24ull * 60 * 60 * 1000;

// Whether the hourly timer should start an automatic check: only the installed copy, only while
// automatic updates are on, and only when the last successful check (0: never) is a day old or more.
// A last check in the future (the clock was set back) does not hold the next one off.
bool AutoCheckDue(bool installedCopy, bool autoUpdate, unsigned long long nowMs, unsigned long long lastCheckMs);

// The words the settings page shows for the state and for the last result ("" for none).
const char* StateName(State s);
const wchar_t* ResultName(Result r);

class Machine {
public:
    // `currentVersion` is the version that runs now; the up-to-date notice names it.
    explicit Machine(std::wstring currentVersion);

    // ---- what the window reads
    State state() const { return state_; }
    const std::wstring& version() const { return version_; }   // the update found, if any
    const std::wstring& path() const { return path_; }         // the installer, when Ready
    const std::wstring& page() const { return page_; }         // the release page, when Available
    Snapshot Snap() const;
    // The menu's update item: Restart when Ready, Download when Available, none otherwise and in incognito.
    MenuItem MenuOffer(bool incognito) const;
    // The status bar's line about the update ("" when there is none).
    std::wstring StatusText() const;

    // ---- transitions. `closing` and `incognito` belong to the window: nothing starts while closing,
    // and an incognito window never checks.
    // A check may start: none is running or downloading, and no update waits for a restart.
    [[nodiscard]] bool CanStartCheck(bool closing, bool incognito) const;
    // The user asked for a check (manual), or the timer did. Ready: nothing starts, and a manual
    // request is told that the update is already waiting.
    [[nodiscard]] Effects StartCheck(bool manual, bool closing, bool incognito);
    // The window could not start the worker thread that StartCheck() asked for.
    [[nodiscard]] Effects StartFailed(const std::wstring& error);
    // Reports from the worker thread.
    [[nodiscard]] Effects OnProgress(int percent, const std::wstring& version);
    [[nodiscard]] Effects OnReady(const std::wstring& version, const std::wstring& path);
    [[nodiscard]] Effects OnAvailable(const std::wstring& version, const std::wstring& page);
    [[nodiscard]] Effects OnUpToDate();
    [[nodiscard]] Effects OnFailed(const std::wstring& error);

private:
    Effects EndFailed(const std::wstring& error);   // shared by OnFailed() and StartFailed()

    std::wstring currentVersion_;
    State state_ = State::Idle;
    int percent_ = 0;
    std::wstring version_, path_, page_;
    Result result_ = Result::None;
    std::wstring error_;
    bool manual_ = false;   // the check under way was asked for by the user
};

}  // namespace updstate
