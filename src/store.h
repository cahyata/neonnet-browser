// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// History, bookmarks and the downloads list: the owner. They are kept in memory and saved as UTF-8
// text files in the NeonNet data folder. Every function is thread-safe (the UI thread records visits
// and downloads, the IO thread serves the neonnet.ui pages that list and edit them).
//
// The rules themselves are in history.h, bookmarks.h and downloadlist.h. This file keeps the three
// lists, the lock, the files, the incognito flag, the shared id counter and the clock.
#pragma once
#include "downloadlist.h"
#include <string>
#include <vector>

namespace store {

void Load(const std::wstring& dir);   // dir = %LOCALAPPDATA%\NeonNet
bool SaveIfDirty();                   // returns false if a file could not be written
// SaveIfDirty() on a thread of its own, so the caller does not wait for the text or the disk.
// False, and nothing started, while the previous one is still running: try again later. A
// SaveIfDirty() called meanwhile waits for it, so the last save before exit is complete.
bool SaveInBackground();
// Incognito window: reads the bookmarks only. History is not recorded, bookmarks cannot be
// changed, and nothing is written to disk (downloads are listed in memory until the window closes).
void LoadBookmarksReadOnly(const std::wstring& dir);

// http, https and file URLs; never NeonNet's own pages.
bool Recordable(const std::wstring& url);

// History. Visit() returns the entry id. When prevId is the newest entry and has the
// same URL (a reload), that entry is refreshed instead of adding a new one.
long long Visit(long long prevId, const std::wstring& url);
void SetTitle(long long id, const std::wstring& title);
void Forget(long long id, const std::wstring& url);       // drop a visit that failed to load
std::string HistoryJson(const std::wstring& query, size_t limit);
bool DeleteHistory(long long id);
void ClearHistory();

// Bookmarks (including folders: url is empty and folder is true; parent is a slash-separated path, "" = root)
long long FindBookmark(const std::wstring& url);         // 0 when not bookmarked
long long AddBookmark(const std::wstring& url, const std::wstring& title, const std::wstring& parent = L"");
long long AddFolder(const std::wstring& name, const std::wstring& parent = L"");
bool DeleteBookmark(long long id);
bool EditBookmark(long long id, const std::wstring& title, const std::wstring& url);
bool EditBookmark(long long id, const std::wstring& title, const std::wstring& url,
                  const std::wstring& parent, bool updateParent);
std::string BookmarksJson();
std::string BookmarksBarJson(const std::wstring& parent = L"");
std::string ExportBookmarksHtml();
bool ImportBookmarksHtml(const std::string& html, int& addedBookmarks, int& addedFolders);

// Delete the history entries from sinceMs (unix ms) on; 0 deletes all. Returns how many were removed.
int ClearHistorySince(long long sinceMs);

// Distinct http(s) origins of the pages visited since sinceMs (unix ms), newest first, at most max.
std::vector<std::wstring> OriginsSince(long long sinceMs, size_t max);

// Address bar suggestions for the toolbar: JSON [{url, title, bookmark}], best first.
std::string SuggestJson(const std::wstring& query, size_t limit);

// Downloads. The list is saved like the others; a download that was still running when
// NeonNet closed is listed as interrupted next time.
// The values are the ones downloadlist.h uses, so the two cannot drift apart.
enum DownloadState {
    DL_ACTIVE = downloadlist::Active,
    DL_COMPLETE = downloadlist::Complete,
    DL_CANCELED = downloadlist::Canceled,
    DL_INTERRUPTED = downloadlist::Interrupted
};
// Creates the entry for cefId on first use, then updates it. Empty strings keep the old value.
// Returns true when the entry is new or its state changed (so the caller should save).
bool DownloadUpdate(unsigned cefId, const std::wstring& url, const std::wstring& path, const std::wstring& name,
                    long long total, long long received, long long speed, int state,
                    int connections = 0, const std::wstring& category = L"",
                    const std::vector<int>* segs = nullptr);
bool DownloadGet(long long id, std::wstring& path, int& state, unsigned& cefId, std::wstring* urlOut = nullptr);
bool DownloadPathActive(const std::wstring& path);       // a running download is going to write this file
std::string DownloadsJson();                              // newest first
bool DownloadRemove(long long id);                        // not while it is running
void DownloadsClear();                                    // removes everything that is not running

}  // namespace store
