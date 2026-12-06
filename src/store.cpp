// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The owner of the history, the bookmarks and the downloads list (see store.h): the three lists
// behind one lock, their files, the incognito flag and the shared id counter. The rules themselves
// are in history.h, bookmarks.h and downloadlist.h, and so is the format of each file.

#include "store.h"
#include "bookmarks.h"
#include "downloadlist.h"
#include "downloads.h"
#include "files.h"
#include "history.h"
#include "listtext.h"
#include "suggest.h"

#include <windows.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace store {
namespace {

SRWLOCK lock = SRWLOCK_INIT;
struct Shared { Shared() { AcquireSRWLockShared(&lock); } ~Shared() { ReleaseSRWLockShared(&lock); } };
struct Excl { Excl() { AcquireSRWLockExclusive(&lock); } ~Excl() { ReleaseSRWLockExclusive(&lock); } };

long long nextId = 1;
history::List hist([] { return nextId++; });
bookmarks::List bms([] { return nextId++; });   // in the order they were added
downloadlist::List dls([] { return nextId++; });
bool histDirty = false, bmDirty = false, dlDirty = false;
bool incognito = false;        // nothing is recorded or saved (see LoadBookmarksReadOnly)
std::wstring histFile, bmFile, dlFile;
files::Saved histSaved, bmSaved, dlSaved;   // the same three, as they are read and written
// One save at a time, so an older copy of a list never lands on the disk after a newer one. It is
// taken before `lock`, never after, and it also guards the three files::Saved and the file names'
// readers in SaveIfDirty().
std::mutex saveMu;
std::atomic<bool> saving{ false };   // a SaveInBackground() thread is running
const size_t MAX_LIST_FILE = 256 * 1024 * 1024, MAX_DOWNLOADS_FILE = 64 * 1024 * 1024;

long long UnixMs() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return (long long)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000) - 11644473600000LL;
}

using listtext::Json;

void ReadHistory(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    if (!hist.Parse(data)) file.Unrecognised();
}

void ReadBookmarkList(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    if (!bms.Parse(data)) file.Unrecognised();
    bms.EnsureFolders();
}

void ReadDownloads(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    if (!dls.Parse(data)) file.Unrecognised();
}

}  // namespace

void Load(const std::wstring& dir) {
    std::lock_guard<std::mutex> one(saveMu);
    Excl x;
    histFile = dir + L"\\history.txt";
    bmFile = dir + L"\\bookmarks.txt";
    dlFile = dir + L"\\downloads.txt";
    hist.Clear(); bms.Clear(); dls.Clear();
    histSaved = files::Saved(histFile, MAX_LIST_FILE);
    bmSaved = files::Saved(bmFile, MAX_LIST_FILE);
    dlSaved = files::Saved(dlFile, MAX_DOWNLOADS_FILE);
    ReadHistory(histSaved);
    ReadBookmarkList(bmSaved);
    ReadDownloads(dlSaved);
    histDirty = hist.TrimOnLoad(UnixMs());
}

// Incognito: the bookmarks of the normal profile can be read (so they still show up in the
// address bar and on the new tab page), but nothing is ever written, and no history is kept.
void LoadBookmarksReadOnly(const std::wstring& dir) {
    std::lock_guard<std::mutex> one(saveMu);
    Excl x;
    incognito = true;
    histFile.clear(); bmFile.clear(); dlFile.clear();   // SaveIfDirty() writes nothing without a file name
    hist.Clear(); bms.Clear(); dls.Clear();
    files::Saved onlyRead(dir + L"\\bookmarks.txt", MAX_LIST_FILE);
    ReadBookmarkList(onlyRead);
}

bool SaveIfDirty() {
    std::lock_guard<std::mutex> one(saveMu);
    bool wantH, wantB, wantD;
    {
        // Cleared before the copy is taken: a change made from here on marks its list again and
        // is saved the next time, so nothing is lost.
        Excl x;
        wantH = histDirty; wantB = bmDirty; wantD = dlDirty;
        histDirty = bmDirty = dlDirty = false;
    }
    if (!wantH && !wantB && !wantD) return true;
    std::string h, b, dl;
    {
        Shared s;   // the readers (the pages, the address bar) are not held up while the text is made
        if (wantH) h = hist.Serialize();
        if (wantB) b = bms.Serialize();
        if (wantD) dl = dls.Serialize();
    }
    bool ok = true;
    if (wantD && !dlFile.empty()) {
        CreateDirectoryW(dlFile.substr(0, dlFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!dlSaved.Save(dl)) { ok = false; Excl x; dlDirty = true; }
    }
    if (wantH && !histFile.empty()) {
        CreateDirectoryW(histFile.substr(0, histFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!histSaved.Save(h)) { ok = false; Excl x; histDirty = true; }
    }
    if (wantB && !bmFile.empty()) {
        CreateDirectoryW(bmFile.substr(0, bmFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!bmSaved.Save(b)) { ok = false; Excl x; bmDirty = true; }
    }
    return ok;
}

bool SaveInBackground() {
    if (saving.exchange(true)) return false;
    std::thread([] {
        SaveIfDirty();
        saving.store(false);
    }).detach();
    return true;
}

bool Recordable(const std::wstring& url) {
    return bookmarks::Recordable(url);
}

long long Visit(long long prevId, const std::wstring& url) {
    if (incognito || !Recordable(url)) return 0;
    Excl x;
    histDirty = true;
    return hist.Visit(prevId, url, UnixMs());
}

void SetTitle(long long id, const std::wstring& title) {
    if (!id) return;
    Excl x;
    if (hist.SetTitle(id, title)) histDirty = true;
}

void Forget(long long id, const std::wstring& url) {
    if (!id) return;
    Excl x;
    if (hist.Forget(id, url)) histDirty = true;
}

int ClearHistorySince(long long sinceMs) {
    Excl x;
    int removed = hist.ClearSince(sinceMs);
    if (removed) histDirty = true;
    return removed;
}

std::vector<std::wstring> OriginsSince(long long sinceMs, size_t max) {
    Shared s;
    return hist.OriginsSince(sinceMs, max);
}

std::string HistoryJson(const std::wstring& query, size_t limit) {
    Shared s;
    return hist.Json(query, limit);
}

bool DeleteHistory(long long id) {
    Excl x;
    if (hist.Delete(id)) { histDirty = true; return true; }
    return false;
}

void ClearHistory() {
    Excl x;
    hist.Clear();
    histDirty = true;
}

long long FindBookmark(const std::wstring& url) {
    Shared s;
    return bms.Find(url);
}

long long AddBookmark(const std::wstring& url, const std::wstring& title, const std::wstring& parent) {
    if (incognito) return 0;
    Excl x;
    size_t before = bms.Size();
    long long id = bms.Add(url, title, parent, UnixMs());
    if (bms.Size() != before) bmDirty = true;
    return id;
}

long long AddFolder(const std::wstring& name, const std::wstring& parent) {
    if (incognito) return 0;
    Excl x;
    long long id = bms.AddFolder(name, parent, UnixMs());
    if (id) bmDirty = true;
    return id;
}

bool DeleteBookmark(long long id) {
    Excl x;
    if (incognito) return false;
    if (bms.Delete(id)) { bmDirty = true; return true; }
    return false;
}

bool EditBookmark(long long id, const std::wstring& title, const std::wstring& url,
                  const std::wstring& parent, bool updateParent) {
    if (incognito) return false;
    Excl x;
    if (bms.Edit(id, title, url, parent, updateParent, UnixMs())) { bmDirty = true; return true; }
    return false;
}

bool EditBookmark(long long id, const std::wstring& title, const std::wstring& url) {
    return EditBookmark(id, title, url, L"", false);
}

std::string BookmarksJson() {
    Shared s;
    return bms.Json();
}

std::string BookmarksBarJson(const std::wstring& parent) {
    Shared s;
    return bms.BarJson(parent);
}

std::string ExportBookmarksHtml() {
    Shared s;
    return bms.ExportHtml(UnixMs());
}

bool ImportBookmarksHtml(const std::string& html, int& addedBookmarks, int& addedFolders) {
    addedBookmarks = 0; addedFolders = 0;
    if (incognito) return false;
    Excl x;
    bool ok = bms.ImportHtml(html, UnixMs(), addedBookmarks, addedFolders);
    if (addedBookmarks > 0 || addedFolders > 0) bmDirty = true;
    return ok;
}

// Address bar suggestions: bookmarks and history entries that contain every word of the
// query in their address or title, one row per address, best first. suggest.cpp ranks them; the
// lists are walked under the lock and only borrowed, so a large history is not copied.
std::string SuggestJson(const std::wstring& query, size_t limit) {
    std::vector<suggest::Hit> hits;
    {
        Shared s;
        suggest::Source bmSource = [&](const std::function<void(const suggest::Item&)>& visit) {
            for (const bookmarks::Item& e : bms.Items())
                if (!e.folder) visit(suggest::Item{ e.url, e.title, 0 });
        };
        suggest::Source histSource = [&](const std::function<void(const suggest::Item&)>& visit) {
            for (const history::Entry& e : hist.Items()) visit(suggest::Item{ e.url, e.title, e.time });
        };
        hits = suggest::Rank(query, limit, bmSource, histSource, UnixMs());
    }

    std::string o = "[";
    for (size_t i = 0; i < hits.size(); i++) {
        if (i) o += ',';
        o += "{\"bookmark\":";
        o += hits[i].bookmark ? "true" : "false";
        o += ",\"url\":";
        Json(o, hits[i].url);
        o += ",\"title\":";
        Json(o, hits[i].title);
        o += '}';
    }
    return o + "]";
}

bool DownloadUpdate(unsigned cefId, const std::wstring& url, const std::wstring& path, const std::wstring& name,
                    long long total, long long received, long long speed, int state,
                    int connections, const std::wstring& category,
                    const std::vector<int>* segs) {
    Excl x;
    bool mustSave = false;
    bool changed = dls.Update(cefId, url, path, name, total, received, speed, state, connections, category,
                              segs, UnixMs(), mustSave);
    if (mustSave) dlDirty = true;
    return changed;
}

bool DownloadGet(long long id, std::wstring& path, int& state, unsigned& cefId, std::wstring* urlOut) {
    Shared s;
    return dls.Get(id, path, state, cefId, urlOut);
}

bool DownloadPathActive(const std::wstring& path) {
    Shared s;
    return dls.PathActive(path);
}

std::string DownloadsJson() {
    Shared s;
    return dls.Json([](const std::wstring& path, bool& openable) {
        bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        openable = exists && ::downloads::Openable(path);
        return exists;
    });
}

bool DownloadRemove(long long id) {
    Excl x;
    if (dls.Remove(id)) { dlDirty = true; return true; }
    return false;
}

void DownloadsClear() {
    Excl x;
    dls.ClearFinished();
    dlDirty = true;
}

}  // namespace store
