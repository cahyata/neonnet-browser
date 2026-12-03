// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The downloads list and its rules: the records, the states, the file NeonNet keeps, the create or
// update of the entry a running download reports to, removing and clearing, the cap, and the JSON
// the downloads page reads.
//
// The list owns the order (oldest first) and the rules; the caller owns the clock and the id
// counter, because the ids are shared with the history and the bookmarks. Nothing here touches a
// file, a lock, CEF or a window: store.cpp keeps the list behind its lock and passes `UnixMs()` in.
// The question "is the file still there, may NeonNet open it" comes in as a callback, so the tests
// do not need the disk.
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace downloadlist {

// The states of a download. store.h's public `DownloadState` takes its values from here, so the two
// cannot drift apart.
enum State { Active = 0, Complete = 1, Canceled = 2, Interrupted = 3 };

const size_t MAX_DOWNLOADS = 500;

struct Download {
    long long id = 0, time = 0, total = 0, received = 0, speed = 0;
    unsigned cefId = 0;   // CEF's id for a running download; 0 for entries loaded from disk
    int state = Active;
    int connections = 1;  // number of parallel connections (1 = single stream, >1 = Turbo Fast Download)
    std::wstring url, path, name, category;
    std::vector<int> segs; // per-segment progress 0..100 while active
};

// Answers for one path: whether the file is there, and whether NeonNet may open it.
using FileProbe = std::function<bool(const std::wstring& path, bool& openable)>;

class List {
public:
    // `nextId` gives the id of each new entry; it is shared with the other saved lists.
    explicit List(std::function<long long()> nextId) : nextId_(std::move(nextId)) {}

    const std::vector<Download>& Items() const { return items_; }
    size_t Size() const { return items_.size(); }
    void Clear() { items_.clear(); }

    // downloads.txt: `time TAB url TAB name TAB path TAB total TAB state [TAB connections
    // [TAB category]]`, one line each. Replaces the list. An entry that was Active on disk becomes
    // Interrupted, and a missing category falls back to downloads::Category(name). False: a line
    // was not understood and was skipped.
    bool Parse(const std::string& text);
    std::string Serialize() const;

    // Creates the entry for cefId on first use, then updates it. Empty strings keep the old value.
    // True when the entry is new or its state changed; `mustSave` says the list should be written
    // (the same two moments today).
    bool Update(unsigned cefId, const std::wstring& url, const std::wstring& path,
                const std::wstring& name, long long total, long long received, long long speed,
                int state, int connections, const std::wstring& category,
                const std::vector<int>* segs, long long now, bool& mustSave);

    bool Get(long long id, std::wstring& path, int& state, unsigned& cefId,
             std::wstring* urlOut = nullptr) const;
    // A running download is going to write this file (the path compared without case).
    bool PathActive(const std::wstring& path) const;
    bool Remove(long long id);   // false while it is running
    int ClearFinished();         // removes everything that is not running; the count removed

    // Newest first, at most 300 rows. `file` answers for each path whether it still exists and
    // whether it can be opened.
    std::string Json(const FileProbe& file) const;

private:
    long long NewId() { return nextId_(); }
    void Trim();

    std::function<long long()> nextId_;
    std::vector<Download> items_;   // oldest first
};

}  // namespace downloadlist
