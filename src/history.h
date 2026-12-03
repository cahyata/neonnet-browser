// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The history list and its rules: the visits, the reload rule, the title, forgetting a failed load,
// deleting, clearing by period, the distinct origins, the JSON the history page reads, and the text
// file NeonNet itself keeps.
//
// The list owns the order (oldest first) and the rules; the caller owns the clock and the id
// counter, because the ids are shared with the bookmarks and the downloads. Nothing here touches a
// file, a lock, CEF or a window: store.cpp keeps the list behind its lock and passes `UnixMs()` in.
//
// No function changes anything while the caller says the window is incognito: store.cpp checks that
// before it calls in. `List::Parse()` reports the lines it did not understand, so the owner can call
// `files::Saved::Unrecognised()`.
#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace history {

struct Entry {
    long long id = 0;
    long long time = 0;   // unix ms
    std::wstring url, title;
};

// The cap on the list, and the age of a visit that is dropped when NeonNet starts.
const size_t MAX_HISTORY = 20000;
const long long HISTORY_DAYS = 90;

class List {
public:
    // `nextId` gives the id of each new entry; it is shared with the other saved lists.
    explicit List(std::function<long long()> nextId) : nextId_(std::move(nextId)) {}

    const std::deque<Entry>& Items() const { return items_; }
    size_t Size() const { return items_.size(); }
    void Clear() { items_.clear(); }

    // history.txt: `time TAB url TAB title`, one line each. Replaces the list. False: a line was
    // not understood and was skipped (fewer than two tabs, an empty url, a time that is not > 0).
    bool Parse(const std::string& text);
    std::string Serialize() const;

    // The id of the visit. When the newest entry has the same url and `prevId` is its id (or 0, a
    // new tab), that entry's time is refreshed instead of adding a row.
    long long Visit(long long prevId, const std::wstring& url, long long now);
    // The title cut to 500 characters, control characters as spaces. True when it changed.
    bool SetTitle(long long id, const std::wstring& title);
    // Drops the visit that failed to load: only when both the id and the url match.
    bool Forget(long long id, const std::wstring& url);
    bool Delete(long long id);
    // The entries from `sinceMs` on; 0 removes all. The count removed.
    int ClearSince(long long sinceMs);
    // Distinct http(s) origins (scheme://host[:port]) of the pages visited since `sinceMs`, newest
    // first, at most `max`. The list is oldest first, so the first older entry ends the walk.
    std::vector<std::wstring> OriginsSince(long long sinceMs, size_t max) const;
    // Newest first, at most `limit`, filtered by a case-insensitive match on the url or the title.
    std::string Json(const std::wstring& query, size_t limit) const;

    // The 90-day and MAX_HISTORY rule of a load, with the time passed in. True when it dropped
    // anything, so the caller should save.
    bool TrimOnLoad(long long nowMs);

private:
    long long NewId() { return nextId_(); }

    std::function<long long()> nextId_;
    std::deque<Entry> items_;
};

}  // namespace history
