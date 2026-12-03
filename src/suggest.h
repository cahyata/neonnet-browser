// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The address-bar ranking: which bookmarks and history entries the toolbar should offer, best
// first. This is the rule `store::SuggestJson()` used to hold, with the clock passed in.
//
// A candidate must contain every word of the query, case-insensitive, in its address or its title.
// Bookmarks and visits of the same address (trailing slashes ignored) become one row. The score
// favours an address that starts with the typed text, then a host that starts with or contains the
// first word, then a word of the title, then bookmarks, visits and recency. The module keeps no
// list and has no lock: the caller passes a snapshot of both lists.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace suggest {

// One bookmark or one visit, as the caller read it. A bookmark's `time` is not used.
struct Item {
    std::wstring url, title;
    long long time = 0;   // unix ms
};

// One row of the list.
struct Hit {
    std::wstring url, title;
    bool bookmark = false;
};

// Up to `limit` rows, best first. An empty query, more than 5 words, or a query over 200
// characters gives no rows.
std::vector<Hit> Rank(const std::wstring& query, size_t limit, const std::vector<Item>& bookmarks,
                      const std::vector<Item>& history, long long nowMs);

}  // namespace suggest
