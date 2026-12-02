// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// "Clear browsing data" (settings page): turning the page's range name into a cut-off, and running
// the steps in order (cache, cookies, site data, history) without a second run in between. No CEF
// and no window code: the DevTools, cookie and store work comes through the Eraser seam, which
// main.cpp implements with Win32 and CEF and tests replace with a fake. Tests: tests/clearing_test.cpp.
//
// A Run belongs to one thread (NeonNet's is used on the window thread), except Snapshot() and
// StatusJson(), which may be called from any thread.
#pragma once
#include <mutex>
#include <set>
#include <string>

namespace clearing {

// cutoffMs is the unix time (ms) from which data is removed; 0 removes everything.
struct Request {
    long long cutoffMs = 0;
    bool cookies = false, cache = false, history = false;
};

// The page sends a range NAME (never a time) and three flags. Ranges: hour, day, week, month
// (28 days), all (cutoff 0). False for an unknown range or when no flag is set (the old code
// answered 400 "invalid request"). Otherwise cutoffMs is nowMs - span, or 0 for all.
bool Parse(const std::wstring& range, bool cookies, bool cache, bool history, long long nowMs, Request& out);

struct Result {
    int cookies = 0, sites = 0, history = 0;
};

// Matches the numbers `api/cleardata/status` reports.
enum class State { Idle = 0, Running = 1, Done = 2 };

struct Status {
    State state = State::Idle;
    Result result;
};

// The seam: the Win32/CEF adapter stays in main.cpp, a fake is used in tests.
class Eraser {
public:
    virtual ~Eraser() = default;
    virtual void ClearCache() = 0;   // the DevTools Network.clearBrowserCache of the old StartClearData
    // Starts removing the cookies created since cutoffMs. True: started, the adapter will call
    // Run::CookiesDone(count, hosts) later (on the window thread). False: could not start.
    virtual bool ClearCookies(long long cutoffMs) = 0;
    virtual int ClearSiteData(long long cutoffMs, const std::set<std::wstring>& hosts) = 0;   // returns how many origins it cleared
    virtual int ClearHistory(long long cutoffMs) = 0;   // returns how many entries it removed
};

class Run {
public:
    explicit Run(Eraser& eraser);

    // False when one is already running (the old 409 "already running"); else counts back to 0,
    // state Running, and the steps below.
    bool Start(const Request& request);

    // After ClearCookies started: site data (ClearSiteData), then history when asked, then Finish
    // with the three numbers.
    void CookiesDone(int cookies, const std::set<std::wstring>& hosts);

    Status Snapshot() const;          // safe on any thread
    std::string StatusJson() const;   // exactly what the old ClearDataStatus built

private:
    void Finish(int cookies, int sites, int history);

    Eraser& eraser_;
    mutable std::mutex mutex_;
    State state_ = State::Idle;
    Result result_;
    Request request_;
};

}  // namespace clearing
