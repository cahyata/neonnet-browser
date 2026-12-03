// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The address-bar ranking: which bookmarks and history entries the toolbar should offer, best
// first. This is the rule `store::SuggestJson()` used to hold, with the clock passed in.
//
// A candidate must contain every word of the query, case-insensitive, in its address or its title.
// Bookmarks and visits of the same address (trailing slashes ignored) become one row. The score
// favours an address that starts with the typed text, then a host that starts with or contains the
// first word, then a word of the title, then bookmarks, visits and recency. The module keeps no
// list and has no lock: the caller walks its lists through `Source`, and the candidates are only
// borrowed for the call, so a history of 20,000 visits is not copied.
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace suggest {

// One bookmark or one visit, as the caller read it. The text is only borrowed: the caller keeps it
// alive (under its lock) for the whole Rank() call, so 20,000 visits cost no copy. A bookmark's
// `time` is not used.
struct Item {
    std::wstring_view url, title;
    long long time = 0;   // unix ms
};

// One row of the list.
struct Hit {
    std::wstring url, title;
    bool bookmark = false;
};

// Where the candidates come from: Rank calls it with a function that walks the caller's list. That
// way a caller does not have to build a second list of views.
using Source = std::function<void(const std::function<void(const Item&)>&)>;

// Up to `limit` rows, best first. An empty query, more than 5 words, or a query over 200
// characters gives no rows.
std::vector<Hit> Rank(const std::wstring& query, size_t limit, const Source& bookmarks,
                      const Source& history, long long nowMs);

}  // namespace suggest
