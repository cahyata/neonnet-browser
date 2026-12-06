// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The Windows side of the auto update: the host that gives updfetch::Run its network, its file
// calls, the LastUpdateCheck value and the reports, and the thread it runs on. What each answer
// means is decided in updstate.h, and main.cpp turns a Msg into the state machine and the window.
//
// Nothing here reaches into main.cpp's g: the cancel flag, the registry write and the reports
// arrive in Env.
#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <string>

#include "updfetch.h"

namespace updwin {

// What the updater thread reports (WM_APP_UPDATE carries a new one).
enum class Event { Progress, Ready, Available, UpToDate, Failed };

struct Msg {
    Event event = Event::Failed;
    int percent = 0;
    std::wstring version, path, page, error;
    std::string sha;   // Ready: the SHA-256 the installer was verified against
};

// What one check takes from the app. Every field must be set before Start() or Worker().
struct Env {
    std::wstring repo;             // UPDATE_REPO
    std::wstring currentVersion;   // APP_VERSION
    std::wstring updatesDir;       // where the installer is stored
    std::atomic<bool>* cancel = nullptr;   // set when NeonNet closes, read by the transfer

    std::function<void(unsigned long long nowMs)> checked;   // keep the LastUpdateCheck value
    std::function<unsigned long long()> nowMs;               // wall clock, ms since 1601
    std::function<void(const Msg&)> report;                  // to the window
};

// Runs one check on the calling (updater) thread and reports the outcome.
void Worker(const Env& env, bool download);

// Starts the updater thread. Returns its handle, or nullptr when it could not start.
HANDLE Start(const Env& env, bool download);

}  // namespace updwin
