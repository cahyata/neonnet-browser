// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "clearing.h"

namespace clearing {

namespace {

constexpr long long MINUTE_MS = 60LL * 1000;
constexpr long long HOUR_MS = 60 * MINUTE_MS;
constexpr long long DAY_MS = 24 * HOUR_MS;

// The span of a range name from the settings page, -1 for a name it never sends.
long long SpanOf(const std::wstring& range) {
    if (range == L"hour") return HOUR_MS;
    if (range == L"day") return DAY_MS;
    if (range == L"week") return 7 * DAY_MS;
    if (range == L"month") return 28 * DAY_MS;   // not a calendar month
    if (range == L"all") return 0;
    return -1;
}

}  // namespace

bool Parse(const std::wstring& range, bool cookies, bool cache, bool history, long long nowMs, Request& out) {
    const long long span = SpanOf(range);
    if (span < 0 || (!cookies && !cache && !history)) return false;
    out.cutoffMs = span ? nowMs - span : 0;
    out.cookies = cookies;
    out.cache = cache;
    out.history = history;
    return true;
}

Run::Run(Eraser& eraser) : eraser_(eraser) {}

bool Run::Start(const Request& request) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::Running) return false;
        state_ = State::Running;
        result_ = Result{};
        request_ = request;
    }
    if (request.cache) eraser_.ClearCache();
    if (!request.cookies) {
        Finish(0, 0, request.history ? eraser_.ClearHistory(request.cutoffMs) : 0);
        return true;
    }
    // The adapter posts a window message once the visit is over (also when there were no cookies);
    // CookiesDone then goes on with the site data.
    if (!eraser_.ClearCookies(request.cutoffMs)) Finish(0, 0, request.history ? eraser_.ClearHistory(request.cutoffMs) : 0);
    return true;
}

void Run::CookiesDone(int cookies, const std::set<std::wstring>& hosts) {
    long long cutoffMs = 0;
    bool history = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::Running) return;
        cutoffMs = request_.cutoffMs;
        history = request_.history;
    }
    // The site data first: history is what names the visited sites while they still have stored data.
    const int sites = eraser_.ClearSiteData(cutoffMs, hosts);
    const int removed = history ? eraser_.ClearHistory(cutoffMs) : 0;
    Finish(cookies, sites, removed);
}

Status Run::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Status status;
    status.state = state_;
    status.result = result_;
    return status;
}

std::string Run::StatusJson() const {
    const Status status = Snapshot();
    return "{\"state\":" + std::to_string(static_cast<int>(status.state)) +
           ",\"cookies\":" + std::to_string(status.result.cookies) +
           ",\"sites\":" + std::to_string(status.result.sites) +
           ",\"history\":" + std::to_string(status.result.history) + "}";
}

void Run::Finish(int cookies, int sites, int history) {
    std::lock_guard<std::mutex> lock(mutex_);
    result_.cookies = cookies;
    result_.sites = sites;
    result_.history = history;
    state_ = State::Done;
}

}  // namespace clearing
