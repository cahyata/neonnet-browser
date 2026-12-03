// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the address-bar ranking (suggest.h), with the clock passed in. Run with: build.ps1 -Test
#include "suggest.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

using suggest::Hit;
using suggest::Item;

Item B(const wchar_t* url, const wchar_t* title = L"") { return { url, title, 0 }; }
Item H(const wchar_t* url, long long time, const wchar_t* title = L"") { return { url, title, time }; }

void EmptyOrTooMuchQueryGivesNothing() {
    const std::vector<Item> bm = { B(L"https://x.test/") };
    CHECK(suggest::Rank(L"", 8, bm, {}, 0).empty());
    CHECK(suggest::Rank(L"   ", 8, bm, {}, 0).empty());
    CHECK(suggest::Rank(L"a b c d e f", 8, bm, {}, 0).empty());
    const std::wstring longQuery(201, L'a');
    CHECK(suggest::Rank(longQuery, 8, bm, {}, 0).empty());
}

void TheTypedAddressComesFirst() {
    const std::vector<Item> bm = { B(L"https://sub.example.com/x"), B(L"https://example.com/x") };
    const std::vector<Hit> hits = suggest::Rank(L"example", 8, bm, {}, 0);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://example.com/x");
}

void AHostThatStartsWithTheWordBeatsOneThatOnlyContainsIt() {
    const std::vector<Item> bm = { B(L"https://sub.example.com/foo"), B(L"https://example.com/foo") };
    const std::vector<Hit> hits = suggest::Rank(L"example foo", 8, bm, {}, 0);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://example.com/foo");
}

void ABookmarkBeatsAFewVisits() {
    const std::vector<Item> bm = { B(L"https://a.test/zebra") };
    const std::vector<Item> hist = { H(L"https://b.test/zebra", 0) };
    const std::vector<Hit> hits = suggest::Rank(L"zebra", 8, bm, hist, 1000);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://a.test/zebra" && hits[0].bookmark);
}

void VisitCountStopsAtTwentyFive() {
    // 100 visits are worth 30, not 120: a bookmark with 20 visits (49) is then ahead.
    std::vector<Item> hist;
    for (int i = 0; i < 100; i++) hist.push_back(H(L"https://a.test/zebra", 0));
    for (int i = 0; i < 20; i++) hist.push_back(H(L"https://b.test/zebra", 0));
    const std::vector<Item> bm = { B(L"https://b.test/zebra") };
    const std::vector<Hit> hits = suggest::Rank(L"zebra", 8, bm, hist, 1000);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://b.test/zebra");
}

void RecencyDecaysAgainstTheClockPassedIn() {
    const long long now = 1000000000000LL;
    const std::vector<Item> hist = { H(L"https://old.test/zebra", now - 10 * 86400000LL), H(L"https://recent.test/zebra", now) };
    const std::vector<Hit> hits = suggest::Rank(L"zebra", 8, {}, hist, now);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://recent.test/zebra");
    // The same list a year later keeps the order, but with a smaller difference (both are old).
    const std::vector<Hit> later = suggest::Rank(L"zebra", 8, {}, hist, now + 365LL * 86400000LL);
    CHECK(later.size() == 2);
    if (later.size() == 2) CHECK(later[0].url == L"https://recent.test/zebra");
}

void OneRowPerAddressAndTheSlashDoesNotMatter() {
    const std::vector<Item> bm = { B(L"https://x.test/page/") };
    const std::vector<Item> hist = { H(L"https://x.test/page", 10), H(L"https://x.test/page//", 20) };
    const std::vector<Hit> hits = suggest::Rank(L"page", 8, bm, hist, 1000);
    CHECK(hits.size() == 1);
    if (hits.size() == 1) CHECK(hits[0].url == L"https://x.test/page/" && hits[0].bookmark);
}

void EveryWordMustMatchSomewhere() {
    std::vector<Item> bm = { B(L"https://x.test/alpha", L"beta"), B(L"https://y.test/alpha", L"gamma") };
    const std::vector<Hit> hits = suggest::Rank(L"alpha beta", 8, bm, {}, 0);
    CHECK(hits.size() == 1);
    if (hits.size() == 1) CHECK(hits[0].url == L"https://x.test/alpha");
    CHECK(suggest::Rank(L"ALPHA", 8, { B(L"https://alpha.test/") }, {}, 0).size() == 1);
}

void AWordAtTheStartOfTheTitleScores() {
    const std::vector<Item> bm = { B(L"https://b.test/1", L"renews"), B(L"https://a.test/1", L"News today") };
    const std::vector<Hit> hits = suggest::Rank(L"news", 8, bm, {}, 0);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) CHECK(hits[0].url == L"https://a.test/1");
}

void TheBookmarkTitleWinsAndHistoryFillsAnEmptyOne() {
    {
        const std::vector<Item> bm = { B(L"https://x.test/", L"") };
        const std::vector<Item> hist = { H(L"https://x.test/", 1000, L"Visited") };
        const std::vector<Hit> hits = suggest::Rank(L"x", 8, bm, hist, 2000);
        CHECK(hits.size() == 1);
        if (hits.size() == 1) CHECK(hits[0].title == L"Visited");
    }
    {
        const std::vector<Item> bm = { B(L"https://y.test/", L"Saved") };
        const std::vector<Item> hist = { H(L"https://y.test/", 0, L"Visited") };
        const std::vector<Hit> hits = suggest::Rank(L"y", 8, bm, hist, 1000);
        CHECK(hits.size() == 1);
        if (hits.size() == 1) CHECK(hits[0].title == L"Saved");
    }
}

void TheLimitIsRespected() {
    const std::vector<Item> bm = { B(L"https://a.test/word"), B(L"https://b.test/word"), B(L"https://c.test/word") };
    CHECK(suggest::Rank(L"word", 1, bm, {}, 0).size() == 1);
    CHECK(suggest::Rank(L"word", 8, bm, {}, 0).size() == 3);
}

}  // namespace

void SuggestTests() {
    EmptyOrTooMuchQueryGivesNothing();
    TheTypedAddressComesFirst();
    AHostThatStartsWithTheWordBeatsOneThatOnlyContainsIt();
    ABookmarkBeatsAFewVisits();
    VisitCountStopsAtTwentyFive();
    RecencyDecaysAgainstTheClockPassedIn();
    OneRowPerAddressAndTheSlashDoesNotMatter();
    EveryWordMustMatchSomewhere();
    AWordAtTheStartOfTheTitleScores();
    TheBookmarkTitleWinsAndHistoryFillsAnEmptyOne();
    TheLimitIsRespected();
}
