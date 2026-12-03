// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the history list and its rules (history.h): the reload rule, the cap, the title,
// forgetting, clearing by period, the origins, the JSON, the text file and the 90-day trim.
// Run with: build.ps1 -Test
#include "history.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

const long long T = 1600000000000LL;

struct Fixture {
    long long next = 1;
    history::List list{ [this] { return next++; } };
};

void ReloadingTheNewestVisitRefreshesIt() {
    Fixture f;
    const long long a = f.list.Visit(0, L"https://a.test/", T);
    CHECK(a != 0 && f.list.Size() == 1);

    // The newest entry, the same address, its own id: refreshed, not added.
    CHECK(f.list.Visit(a, L"https://a.test/", T + 5) == a);
    CHECK(f.list.Size() == 1 && f.list.Items().back().time == T + 5);

    // 0 also means "the tab I am on": the newest entry with that address is refreshed.
    CHECK(f.list.Visit(0, L"https://a.test/", T + 9) == a);
    CHECK(f.list.Size() == 1 && f.list.Items().back().time == T + 9);

    // Some other id: a new row.
    const long long b = f.list.Visit(999, L"https://a.test/", T + 10);
    CHECK(b != a && f.list.Size() == 2);

    // A different address: a new row.
    const long long c = f.list.Visit(b, L"https://b.test/", T + 20);
    CHECK(c != b && f.list.Size() == 3);

    // The newest is b.test now, and its reload refreshes it.
    CHECK(f.list.Visit(c, L"https://b.test/", T + 30) == c);
    CHECK(f.list.Size() == 3 && f.list.Items().back().time == T + 30);

    // A reload of an older entry is a new visit, not a refresh.
    CHECK(f.list.Visit(b, L"https://a.test/", T + 40) != b);
    CHECK(f.list.Size() == 4);
    CHECK(f.list.Items().back().url == L"https://a.test/" && f.list.Items().back().time == T + 40);
}

void TheCapDropsTheOldest() {
    Fixture f;
    std::string text;
    for (int i = 1; i <= (int)history::MAX_HISTORY + 1; i++)
        text += std::to_string(T) + "\thttps://x.test/" + std::to_string(i) + "\tT\n";
    CHECK(f.list.Parse(text));
    CHECK(f.list.Size() == history::MAX_HISTORY + 1);
    CHECK(f.list.TrimOnLoad(T));
    CHECK(f.list.Size() == history::MAX_HISTORY);
    CHECK(f.list.Items().front().url == L"https://x.test/2");

    const long long newest = f.list.Visit(0, L"https://new.test/", T);
    CHECK(newest != 0);
    CHECK(f.list.Size() == history::MAX_HISTORY);
    CHECK(f.list.Items().front().url == L"https://x.test/3");   // the oldest went again
    CHECK(f.list.Items().back().url == L"https://new.test/");
}

void TheTitleIsCleanedAndCut() {
    Fixture f;
    const long long id = f.list.Visit(0, L"https://a.test/", T);
    CHECK(!f.list.SetTitle(0, L"x"));   // no id: nothing to do
    CHECK(!f.list.SetTitle(999, L"x"));

    CHECK(f.list.SetTitle(id, L"New"));
    CHECK(f.list.Items().back().title == L"New");
    CHECK(!f.list.SetTitle(id, L"New"));   // unchanged: nothing to save
    CHECK(f.list.SetTitle(id, L"a\tb\nc"));
    CHECK(f.list.Items().back().title == L"a b c");
    CHECK(f.list.SetTitle(id, std::wstring(600, L'x')));
    CHECK(f.list.Items().back().title.size() == 500);
}

void ForgettingNeedsTheIdAndTheAddress() {
    Fixture f;
    const long long id = f.list.Visit(0, L"https://a.test/", T);
    CHECK(!f.list.Forget(0, L"https://a.test/"));
    CHECK(!f.list.Forget(id, L"https://other.test/"));
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Forget(id, L"https://a.test/"));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Forget(id, L"https://a.test/"));
}

void ClearingSinceATimeKeepsTheOlderVisits() {
    Fixture f;
    f.list.Visit(0, L"https://a.test/", T);
    f.list.Visit(0, L"https://b.test/", T + 10);
    f.list.Visit(0, L"https://c.test/", T + 20);
    CHECK(f.list.ClearSince(T + 10) == 2);   // the exact time and newer
    CHECK(f.list.Size() == 1 && f.list.Items().front().url == L"https://a.test/");
    CHECK(f.list.ClearSince(T + 1000) == 0);
    CHECK(f.list.ClearSince(0) == 1);        // 0 removes all of it
    CHECK(f.list.Size() == 0);
}

void OriginsAreDistinctNewestFirst() {
    Fixture f;
    f.list.Visit(0, L"https://a.test/one", T);
    f.list.Visit(0, L"https://b.test/two", T + 1);
    f.list.Visit(0, L"https://a.test/three", T + 2);
    f.list.Visit(0, L"http://c.test:8080/x", T + 3);
    f.list.Visit(0, L"file:///C:/x.html", T + 4);   // not http(s): skipped

    const std::vector<std::wstring> got = f.list.OriginsSince(T, 10);
    CHECK(got.size() == 3);
    CHECK(got.size() == 3 && got[0] == L"http://c.test:8080");
    CHECK(got.size() == 3 && got[1] == L"https://a.test");
    CHECK(got.size() == 3 && got[2] == L"https://b.test");

    CHECK(f.list.OriginsSince(T, 2).size() == 2);
    CHECK(f.list.OriginsSince(T + 2, 10).size() == 2);   // a.test and c.test
    CHECK(f.list.OriginsSince(T + 3, 10).size() == 1);   // the walk stops at the first older entry
    CHECK(f.list.OriginsSince(T + 5, 10).empty());
    CHECK(f.list.OriginsSince(T, 0).empty());
}

void JsonFiltersLimitsAndEscapes() {
    Fixture f;
    const long long a = f.list.Visit(0, L"https://a.test/", T);
    f.list.SetTitle(a, L"Hello <World>");
    const long long b = f.list.Visit(0, L"https://b.test/", T + 1);
    f.list.SetTitle(b, L"plain");

    const std::string json = f.list.Json(L"", 10);
    CHECK(json.rfind("[{\"id\":" + std::to_string(b), 0) == 0);   // newest first
    CHECK(json.find("\"folder\":false") != std::string::npos);
    CHECK(json.find("\"parent\":\"\"") != std::string::npos);
    CHECK(json.find("\"title\":\"Hello \\u003cWorld>\"") != std::string::npos);
    CHECK(f.list.Json(L"HELLO", 10).find("https://a.test/") != std::string::npos);   // title, other case
    CHECK(f.list.Json(L"A.TEST", 10).find("\"title\":\"Hello") != std::string::npos); // url, other case
    CHECK(f.list.Json(L"nomatch", 10) == "[]");
    CHECK(f.list.Json(L"", 1).find("https://b.test/") != std::string::npos);
    CHECK(f.list.Json(L"", 1).find("https://a.test/") == std::string::npos);

    // A quote, a backslash and a control character, as a file line can carry them.
    Fixture g;
    CHECK(g.list.Parse("1600000000000\thttps://q.test/\tq\"uote\\\\slash\x01\n"));
    const std::string odd = g.list.Json(L"", 10);
    CHECK(odd.find("q\\\"uote\\\\slash\\u0001") != std::string::npos);
}

void ParseAndSerializeRoundTrip() {
    const std::string text = "1600000000000\thttps://a.test/\ta\\tb\\nc\\\\d\n";
    Fixture a;
    CHECK(a.list.Parse(text));
    CHECK(a.list.Size() == 1);
    CHECK(a.list.Items().front().title == L"a\tb\nc\\d");
    CHECK(a.list.Serialize() == text);

    Fixture b;
    CHECK(b.list.Parse(a.list.Serialize()));
    CHECK(b.list.Size() == 1);
    CHECK(b.list.Items().front().title == L"a\tb\nc\\d");
    CHECK(b.list.Items().front().time == 1600000000000LL);
}

void ParseReportsWhatItDoesNotUnderstand() {
    Fixture f;
    CHECK(!f.list.Parse("no tabs\n"));
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("1600000000000\tone-tab\n"));   // fewer than two tabs
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("0\thttps://x.test/\tT\n"));    // time not > 0
    CHECK(f.list.Size() == 0);
    CHECK(!f.list.Parse("1600000000000\t\tT\n"));       // empty url
    CHECK(f.list.Size() == 0);

    // A bad line is skipped, the good ones stay.
    CHECK(!f.list.Parse("bad\n1600000000000\thttps://ok.test/\tOK\n"));
    CHECK(f.list.Size() == 1);
    CHECK(f.list.Items().front().url == L"https://ok.test/");
    CHECK(f.list.Parse(""));   // an empty file is not an error
}

void LoadingDropsOldAndExtraVisits() {
    const long long day = 24 * 60 * 60 * 1000LL;
    Fixture f;
    f.list.Visit(0, L"https://old.test/", T);
    f.list.Visit(0, L"https://edge.test/", T + 90 * day);
    f.list.Visit(0, L"https://new.test/", T + 91 * day);
    CHECK(f.list.TrimOnLoad(T + 90 * day + 1));
    CHECK(f.list.Size() == 2);
    CHECK(f.list.Items().front().url == L"https://edge.test/");   // exactly 90 days old: kept
    CHECK(!f.list.TrimOnLoad(T + 90 * day + 1));                  // nothing more to drop

    Fixture g;
    g.list.Visit(0, L"https://edge.test/", T);
    CHECK(!g.list.TrimOnLoad(T + 90 * day));
    CHECK(g.list.Size() == 1);
    CHECK(g.list.TrimOnLoad(T + 90 * day + 1));
    CHECK(g.list.Size() == 0);
}

}  // namespace

void HistoryTests() {
    ReloadingTheNewestVisitRefreshesIt();
    TheCapDropsTheOldest();
    TheTitleIsCleanedAndCut();
    ForgettingNeedsTheIdAndTheAddress();
    ClearingSinceATimeKeepsTheOlderVisits();
    OriginsAreDistinctNewestFirst();
    JsonFiltersLimitsAndEscapes();
    ParseAndSerializeRoundTrip();
    ParseReportsWhatItDoesNotUnderstand();
    LoadingDropsOldAndExtraVisits();
}
