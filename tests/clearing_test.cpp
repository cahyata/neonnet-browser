// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of "clear browsing data" (clearing.h): the range names turned into a cut-off, and the order
// of the steps behind a fake Eraser. No browsers, windows or CEF are involved.
// Run with: build.ps1 -Test
#include "clearing.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

using clearing::Request;
using clearing::State;

constexpr long long NOW = 1800000000000LL;   // an instant well after the epoch, for the ranges
constexpr long long HOUR = 60LL * 60 * 1000;
constexpr long long DAY = 24 * HOUR;

// Records each Eraser call in order, with the cut-off it was given, and answers with what it was told to.
class FakeEraser : public clearing::Eraser {
public:
    std::vector<std::wstring> calls;
    std::vector<long long> cutoffs;   // one per call, in the same order
    std::set<std::wstring> siteHosts;
    bool cookiesStart = true;
    int sitesReturn = 2;
    int historyReturn = 3;

    void ClearCache() override {
        calls.push_back(L"cache");
        cutoffs.push_back(0);
    }
    bool ClearCookies(long long cutoffMs) override {
        calls.push_back(L"cookies");
        cutoffs.push_back(cutoffMs);
        return cookiesStart;
    }
    int ClearSiteData(long long cutoffMs, const std::set<std::wstring>& hosts) override {
        calls.push_back(L"sites");
        cutoffs.push_back(cutoffMs);
        siteHosts = hosts;
        return sitesReturn;
    }
    int ClearHistory(long long cutoffMs) override {
        calls.push_back(L"history");
        cutoffs.push_back(cutoffMs);
        return historyReturn;
    }
};

Request All(long long cutoffMs) { return Request{ cutoffMs, true, true, true }; }
Request CookiesAndSites(long long cutoffMs) { return Request{ cutoffMs, true, false, false }; }

std::vector<std::wstring> Order(const FakeEraser& e) { return e.calls; }

void ParseTurnsRangesIntoCutoffs() {
    Request r;
    CHECK(clearing::Parse(L"hour", true, false, false, NOW, r));
    CHECK(r.cutoffMs == NOW - HOUR && r.cookies && !r.cache && !r.history);
    CHECK(clearing::Parse(L"day", false, true, false, NOW, r));
    CHECK(r.cutoffMs == NOW - DAY);
    CHECK(clearing::Parse(L"week", false, true, false, NOW, r));
    CHECK(r.cutoffMs == NOW - 7 * DAY);
    CHECK(clearing::Parse(L"month", false, true, false, NOW, r));
    CHECK(r.cutoffMs == NOW - 28 * DAY);   // 28 days, not a calendar month
    CHECK(clearing::Parse(L"all", false, true, false, NOW, r));
    CHECK(r.cutoffMs == 0 && !r.cookies && r.cache && !r.history);
}

void ParseRejectsWhatThePageNeverSends() {
    Request r;
    r.cutoffMs = 7;   // a refused parse leaves the request as it was
    CHECK(!clearing::Parse(L"year", true, false, false, NOW, r));
    CHECK(!clearing::Parse(L"", true, false, false, NOW, r));
    CHECK(!clearing::Parse(L"hour", false, false, false, NOW, r));   // no flag set
    CHECK(r.cutoffMs == 7);
    // history alone is enough, for any range
    CHECK(clearing::Parse(L"all", false, false, true, NOW, r));
    CHECK(r.cutoffMs == 0 && !r.cookies && !r.cache && r.history);
    CHECK(clearing::Parse(L"day", false, false, true, NOW, r));
    CHECK(r.cutoffMs == NOW - DAY && r.history);
}

void EverythingIsClearedInTheOldOrder() {
    FakeEraser e;
    clearing::Run run(e);
    const Request req = All(1234567890123LL);
    CHECK(run.Start(req));
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies" }));
    CHECK(run.Snapshot().state == State::Running);

    run.CookiesDone(7, { L"a.example", L"b.example" });
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies", L"sites", L"history" }));
    CHECK(e.siteHosts == (std::set<std::wstring>{ L"a.example", L"b.example" }));
    // the cut-off reaches every step unchanged
    CHECK((e.cutoffs == std::vector<long long>{ 0, req.cutoffMs, req.cutoffMs, req.cutoffMs }));

    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 7 && s.result.sites == e.sitesReturn && s.result.history == e.historyReturn);
}

void HistoryOnlyClearsOnlyTheHistory() {
    FakeEraser e;
    clearing::Run run(e);
    const Request req = Request{ 999LL, false, false, true };
    CHECK(run.Start(req));
    CHECK((Order(e) == std::vector<std::wstring>{ L"history" }));
    CHECK((e.cutoffs == std::vector<long long>{ req.cutoffMs }));
    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 0 && s.result.sites == 0 && s.result.history == e.historyReturn);
}

void CacheOnlyClearsOnlyTheCache() {
    FakeEraser e;
    clearing::Run run(e);
    CHECK(run.Start(Request{ 0, false, true, false }));
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache" }));
    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 0 && s.result.sites == 0 && s.result.history == 0);
}

void CookiesThatCannotStartEndTheRunAtOnce() {
    FakeEraser e;
    e.cookiesStart = false;
    clearing::Run run(e);
    CHECK(run.Start(All(5000)));
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies", L"history" }));   // no site data, no wait
    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 0 && s.result.sites == 0 && s.result.history == e.historyReturn);
}

void ASecondStartWhileRunningIsRefused() {
    FakeEraser e;
    clearing::Run run(e);
    CHECK(run.Start(All(1000)));
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies" }));

    CHECK(!run.Start(Request{ 2000, false, true, false }));   // nothing is touched, not even the cache
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies" }));
    run.CookiesDone(1, {});
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies", L"sites", L"history" }));
    CHECK((e.cutoffs == std::vector<long long>{ 0, 1000, 1000, 1000 }));   // still the first request's cut-off
}

void ARunAfterDoneStartsFresh() {
    FakeEraser e;
    clearing::Run run(e);
    CHECK(run.Start(All(1000)));
    run.CookiesDone(4, {});
    CHECK(run.Snapshot().state == State::Done);

    CHECK(run.Start(Request{ 0, false, true, false }));
    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 0 && s.result.sites == 0 && s.result.history == 0);   // the counts restart at 0
    CHECK((Order(e) == std::vector<std::wstring>{ L"cache", L"cookies", L"sites", L"history", L"cache" }));
}

void StatusJsonIsTheOldStatusBody() {
    FakeEraser e;
    clearing::Run run(e);
    CHECK(run.StatusJson() == "{\"state\":0,\"cookies\":0,\"sites\":0,\"history\":0}");   // idle

    CHECK(run.Start(All(2000)));
    CHECK(run.StatusJson() == "{\"state\":1,\"cookies\":0,\"sites\":0,\"history\":0}");   // running

    run.CookiesDone(3, {});
    CHECK(run.StatusJson() == "{\"state\":2,\"cookies\":3,\"sites\":2,\"history\":3}");   // done
}

// An Eraser that answers CookiesDone from inside ClearCookies, the way a synchronous visit would.
class EagerEraser : public FakeEraser {
public:
    clearing::Run* run = nullptr;
    bool ClearCookies(long long cutoffMs) override {
        const bool started = FakeEraser::ClearCookies(cutoffMs);
        if (started && run) run->CookiesDone(1, {});
        return started;
    }
};

void CookiesDoneMayArriveBeforeClearCookiesReturns() {
    EagerEraser e;
    clearing::Run run(e);
    e.run = &run;
    CHECK(run.Start(CookiesAndSites(0)));
    const clearing::Status s = run.Snapshot();
    CHECK(s.state == State::Done);
    CHECK(s.result.cookies == 1 && s.result.sites == e.sitesReturn && s.result.history == 0);
    CHECK((Order(e) == std::vector<std::wstring>{ L"cookies", L"sites" }));   // no history asked, so none cleared
}

}  // namespace

void ClearingTests() {
    ParseTurnsRangesIntoCutoffs();
    ParseRejectsWhatThePageNeverSends();
    EverythingIsClearedInTheOldOrder();
    HistoryOnlyClearsOnlyTheHistory();
    CacheOnlyClearsOnlyTheCache();
    CookiesThatCannotStartEndTheRunAtOnce();
    ASecondStartWhileRunningIsRefused();
    ARunAfterDoneStartsFresh();
    StatusJsonIsTheOldStatusBody();
    CookiesDoneMayArriveBeforeClearCookiesReturns();
}
