// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// History and bookmarks storage (see store.h).
//
// File format, one record per line, UTF-8:  <unix time ms> TAB <url> TAB <title>
// Tabs, newlines and backslashes inside a field are escaped as \t, \n, \r and \\.

#include "store.h"
#include "bookmarks.h"
#include "downloads.h"
#include "files.h"
#include "listtext.h"
#include "suggest.h"

#include <windows.h>
#include <deque>
#include <vector>
#include <algorithm>

namespace store {
namespace {

struct Entry {
    long long id = 0;
    long long time = 0;   // unix ms
    std::wstring url, title;
};

const size_t MAX_HISTORY = 20000;
const long long HISTORY_DAYS = 90;

SRWLOCK lock = SRWLOCK_INIT;
struct Shared { Shared() { AcquireSRWLockShared(&lock); } ~Shared() { ReleaseSRWLockShared(&lock); } };
struct Excl { Excl() { AcquireSRWLockExclusive(&lock); } ~Excl() { ReleaseSRWLockExclusive(&lock); } };

std::deque<Entry> history;     // oldest first
long long nextId = 1;
bookmarks::List bms([] { return nextId++; });   // in the order they were added
bool histDirty = false, bmDirty = false, dlDirty = false;
bool incognito = false;        // nothing is recorded or saved (see LoadBookmarksReadOnly)
std::wstring histFile, bmFile, dlFile;
files::Saved histSaved, bmSaved, dlSaved;   // the same three, as they are read and written
const size_t MAX_LIST_FILE = 256 * 1024 * 1024, MAX_DOWNLOADS_FILE = 64 * 1024 * 1024;

struct Download {
    long long id = 0, time = 0, total = 0, received = 0, speed = 0;
    unsigned cefId = 0;   // CEF's id for a running download; 0 for entries loaded from disk
    int state = 0;
    int connections = 1;  // number of parallel connections (1 = single stream, >1 = Turbo Fast Download)
    std::wstring url, path, name, category;
    std::vector<int> segs; // per-segment progress 0..100 while active
};
const size_t MAX_DOWNLOADS = 500;
std::vector<Download> downloads;   // oldest first

long long UnixMs() {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return (long long)((((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000) - 11644473600000LL;
}

using listtext::Clean;
using listtext::Esc;
using listtext::Json;
using listtext::Lower;
using listtext::Unesc;

// One visit, as the history page reads it. The folder and parent fields are always empty here;
// the page uses the same reader for the bookmarks list, which supplies them.
void EntryJson(std::string& o, const Entry& e) {
    o += "{\"id\":" + std::to_string(e.id) + ",\"time\":" + std::to_string(e.time) +
         ",\"folder\":false,\"url\":";
    Json(o, e.url);
    o += ",\"title\":";
    Json(o, e.title);
    o += ",\"parent\":\"\"}";
}

void ReadHistory(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) nl = data.size();
        std::string line = data.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty()) continue;
        size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) { file.Unrecognised(); continue; }
        Entry e;
        e.time = _atoi64(line.substr(0, t1).c_str());
        e.url = Unesc(line.substr(t1 + 1, t2 - t1 - 1));
        e.title = Unesc(line.substr(t2 + 1));
        if (e.url.empty() || e.time <= 0) { file.Unrecognised(); continue; }
        e.id = nextId++;
        history.push_back(std::move(e));
    }
}

bool WriteHistory(files::Saved& file, const std::deque<Entry>& items) {
    std::string data;
    for (const Entry& e : items) {
        data += std::to_string(e.time) + '\t' + Esc(e.url) + '\t' + Esc(e.title);
        data += '\n';
    }
    return file.Save(data);
}

void ReadBookmarkList(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    if (!bms.Parse(data)) file.Unrecognised();
    bms.EnsureFolders();
}

// downloads.txt: time TAB url TAB name TAB path TAB total TAB state
void ReadDownloads(files::Saved& file) {
    std::string data;
    if (file.Load(data) != files::Saved::State::Read) return;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) nl = data.size();
        std::string line = data.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty()) continue;
        std::vector<std::string> p;
        for (size_t s = 0;;) {
            size_t t = line.find('\t', s);
            p.push_back(line.substr(s, t == std::string::npos ? std::string::npos : t - s));
            if (t == std::string::npos) break;
            s = t + 1;
        }
        if (p.size() < 6) { file.Unrecognised(); continue; }
        Download d;
        d.time = _atoi64(p[0].c_str());
        d.url = Unesc(p[1]); d.name = Unesc(p[2]); d.path = Unesc(p[3]);
        d.total = _atoi64(p[4].c_str());
        d.state = atoi(p[5].c_str());
        if (p.size() >= 7) d.connections = std::max(1, atoi(p[6].c_str()));
        if (p.size() >= 8) d.category = Unesc(p[7]);
        if (d.category.empty()) d.category = ::downloads::Category(d.name);
        if (d.state == DL_ACTIVE) d.state = DL_INTERRUPTED;
        if (d.state < DL_ACTIVE || d.state > DL_INTERRUPTED || d.time <= 0 || d.name.empty()) { file.Unrecognised(); continue; }
        d.received = d.state == DL_COMPLETE ? d.total : 0;
        d.id = nextId++;
        downloads.push_back(std::move(d));
    }
}

bool WriteDownloads(files::Saved& file, const std::vector<Download>& items) {
    std::string data;
    for (const Download& d : items)
        data += std::to_string(d.time) + '\t' + Esc(d.url) + '\t' + Esc(d.name) + '\t' + Esc(d.path) + '\t' +
                std::to_string(d.total) + '\t' + std::to_string(d.state) + '\t' +
                std::to_string(std::max(1, d.connections)) + '\t' + Esc(d.category) + '\n';
    return file.Save(data);
}

std::wstring FileName(const std::wstring& path) {
    size_t s = path.find_last_of(L"\\/");
    return s == std::wstring::npos ? path : path.substr(s + 1);
}

void TrimDownloads() {
    while (downloads.size() > MAX_DOWNLOADS) {
        auto it = std::find_if(downloads.begin(), downloads.end(), [](const Download& d) { return d.state != DL_ACTIVE; });
        if (it == downloads.end()) break;
        downloads.erase(it);
    }
}

}  // namespace

void Load(const std::wstring& dir) {
    Excl x;
    histFile = dir + L"\\history.txt";
    bmFile = dir + L"\\bookmarks.txt";
    dlFile = dir + L"\\downloads.txt";
    history.clear(); bms.Clear(); downloads.clear();
    histSaved = files::Saved(histFile, MAX_LIST_FILE);
    bmSaved = files::Saved(bmFile, MAX_LIST_FILE);
    dlSaved = files::Saved(dlFile, MAX_DOWNLOADS_FILE);
    ReadHistory(histSaved);
    ReadBookmarkList(bmSaved);
    ReadDownloads(dlSaved);
    long long cutoff = UnixMs() - HISTORY_DAYS * 24 * 60 * 60 * 1000;
    size_t before = history.size();
    while (!history.empty() && (history.front().time < cutoff || history.size() > MAX_HISTORY)) history.pop_front();
    histDirty = history.size() != before;
}

// Incognito: the bookmarks of the normal profile can be read (so they still show up in the
// address bar and on the new tab page), but nothing is ever written, and no history is kept.
void LoadBookmarksReadOnly(const std::wstring& dir) {
    Excl x;
    incognito = true;
    histFile.clear(); bmFile.clear(); dlFile.clear();   // SaveIfDirty() writes nothing without a file name
    history.clear(); bms.Clear(); downloads.clear();
    files::Saved onlyRead(dir + L"\\bookmarks.txt", MAX_LIST_FILE);
    ReadBookmarkList(onlyRead);
}

bool SaveIfDirty() {
    std::deque<Entry> h; std::string b; std::vector<Download> dl;
    bool wantH, wantB, wantD;
    {
        Excl x;
        wantH = histDirty; wantB = bmDirty; wantD = dlDirty;
        if (wantH) h = history;
        if (wantB) b = bms.Serialize();
        if (wantD) dl = downloads;
        histDirty = bmDirty = dlDirty = false;
    }
    bool ok = true;
    if (wantD && !dlFile.empty()) {
        CreateDirectoryW(dlFile.substr(0, dlFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!WriteDownloads(dlSaved, dl)) { ok = false; Excl x; dlDirty = true; }
    }
    if (wantH && !histFile.empty()) {
        CreateDirectoryW(histFile.substr(0, histFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!WriteHistory(histSaved, h)) { ok = false; Excl x; histDirty = true; }
    }
    if (wantB && !bmFile.empty()) {
        CreateDirectoryW(bmFile.substr(0, bmFile.find_last_of(L'\\')).c_str(), nullptr);
        if (!bmSaved.Save(b)) { ok = false; Excl x; bmDirty = true; }
    }
    return ok;
}

bool Recordable(const std::wstring& url) {
    return bookmarks::Recordable(url);
}

long long Visit(long long prevId, const std::wstring& url) {
    if (incognito || !Recordable(url)) return 0;
    Excl x;
    histDirty = true;
    if (!history.empty() && history.back().url == url && (prevId == history.back().id || prevId == 0)) {
        history.back().time = UnixMs();
        return history.back().id;
    }
    Entry e; e.id = nextId++; e.time = UnixMs(); e.url = url;
    history.push_back(std::move(e));
    while (history.size() > MAX_HISTORY) history.pop_front();
    return history.back().id;
}

void SetTitle(long long id, const std::wstring& title) {
    if (!id) return;
    Excl x;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        if (it->id == id) {
            std::wstring t = Clean(title, 500);
            if (it->title != t) { it->title = t; histDirty = true; }
            return;
        }
    }
}

void Forget(long long id, const std::wstring& url) {
    if (!id) return;
    Excl x;
    for (auto it = history.begin(); it != history.end(); ++it)
        if (it->id == id && it->url == url) { history.erase(it); histDirty = true; return; }
}

// Delete the history entries from sinceMs on (0 = all of it). Returns how many were removed.
int ClearHistorySince(long long sinceMs) {
    Excl x;
    size_t before = history.size();
    history.erase(std::remove_if(history.begin(), history.end(), [&](const Entry& e) { return !sinceMs || e.time >= sinceMs; }), history.end());
    int removed = (int)(before - history.size());
    if (removed) histDirty = true;
    return removed;
}

// Distinct http(s) origins (scheme://host[:port]) of the pages visited since sinceMs, newest first.
std::vector<std::wstring> OriginsSince(long long sinceMs, size_t max) {
    Shared s;
    std::vector<std::wstring> out;
    for (auto it = history.rbegin(); it != history.rend() && out.size() < max; ++it) {
        if (it->time < sinceMs) break;   // oldest first, so everything before this is older too
        const std::wstring& u = it->url;
        if (u.rfind(L"http://", 0) != 0 && u.rfind(L"https://", 0) != 0) continue;
        size_t slash = u.find(L'/', u.find(L"://") + 3);
        std::wstring origin = slash == std::wstring::npos ? u : u.substr(0, slash);
        if (std::find(out.begin(), out.end(), origin) == out.end()) out.push_back(std::move(origin));
    }
    return out;
}

std::string HistoryJson(const std::wstring& query, size_t limit) {
    std::wstring q = Lower(query);
    std::string o = "[";
    size_t n = 0;
    Shared s;
    for (auto it = history.rbegin(); it != history.rend() && n < limit; ++it) {
        if (!q.empty() && Lower(it->url).find(q) == std::wstring::npos && Lower(it->title).find(q) == std::wstring::npos) continue;
        if (n++) o += ',';
        EntryJson(o, *it);
    }
    return o + "]";
}

bool DeleteHistory(long long id) {
    Excl x;
    for (auto it = history.begin(); it != history.end(); ++it)
        if (it->id == id) { history.erase(it); histDirty = true; return true; }
    return false;
}

void ClearHistory() {
    Excl x;
    history.clear();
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
// query in their address or title, one row per address, best first. suggest.cpp ranks them.
std::string SuggestJson(const std::wstring& query, size_t limit) {
    std::vector<suggest::Item> bmItems, histItems;
    {
        Shared s;
        for (const bookmarks::Item& e : bms.Items())
            if (!e.folder) bmItems.push_back({ e.url, e.title, 0 });
        for (const Entry& e : history) histItems.push_back({ e.url, e.title, e.time });
    }
    std::vector<suggest::Hit> hits = suggest::Rank(query, limit, bmItems, histItems, UnixMs());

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
    if (!cefId) return false;
    Excl x;
    Download* d = nullptr;
    for (auto it = downloads.rbegin(); it != downloads.rend(); ++it)
        if (it->cefId == cefId && it->state == DL_ACTIVE) { d = &*it; break; }
    bool changed = false;
    if (!d) {
        downloads.emplace_back();
        d = &downloads.back();
        d->id = nextId++; d->time = UnixMs(); d->cefId = cefId; d->state = DL_ACTIVE; d->connections = 1;
        changed = true; dlDirty = true;
        TrimDownloads();
        d = &downloads.back();
    }
    if (!url.empty() && d->url.empty()) d->url = Clean(url, 4096);
    if (!path.empty()) { d->path = path; d->name = Clean(FileName(path), 260); }
    if (!name.empty() && d->name.empty()) d->name = Clean(name, 260);
    if (d->name.empty()) d->name = L"download";
    if (connections > 0) d->connections = connections;
    if (!category.empty()) d->category = category;
    if (d->category.empty()) d->category = ::downloads::Category(d->name);
    if (segs) d->segs = *segs;
    if (total > 0) d->total = total;
    d->received = received;
    d->speed = speed;
    if (d->state != state) { d->state = state; changed = true; dlDirty = true; }
    if (state != DL_ACTIVE) { d->cefId = 0; d->segs.clear(); }
    return changed;
}

bool DownloadGet(long long id, std::wstring& path, int& state, unsigned& cefId, std::wstring* urlOut) {
    Shared s;
    for (const Download& d : downloads) {
        if (d.id != id) continue;
        path = d.path; state = d.state; cefId = d.cefId;
        if (urlOut) *urlOut = d.url;
        return true;
    }
    return false;
}

bool DownloadPathActive(const std::wstring& path) {
    Shared s;
    for (const Download& d : downloads)
        if (d.state == DL_ACTIVE && _wcsicmp(d.path.c_str(), path.c_str()) == 0) return true;
    return false;
}

std::string DownloadsJson() {
    std::string o = "[";
    Shared s;
    size_t n = 0;
    for (auto it = downloads.rbegin(); it != downloads.rend() && n < 300; ++it, ++n) {
        const Download& d = *it;
        if (n) o += ',';
        bool exists = d.state == DL_COMPLETE && !d.path.empty() && GetFileAttributesW(d.path.c_str()) != INVALID_FILE_ATTRIBUTES;
        o += "{\"id\":" + std::to_string(d.id) + ",\"time\":" + std::to_string(d.time) + ",\"state\":" + std::to_string(d.state) +
             ",\"total\":" + std::to_string(d.total) + ",\"received\":" + std::to_string(d.received) +
             ",\"speed\":" + std::to_string(d.speed) + ",\"connections\":" + std::to_string(std::max(1, d.connections)) +
             ",\"exists\":" + (exists ? "true" : "false") +
             ",\"openable\":" + (exists && ::downloads::Openable(d.path) ? "true" : "false") + ",\"category\":";
        Json(o, d.category.empty() ? L"General" : d.category);
        o += ",\"segs\":[";
        for (size_t si = 0; si < d.segs.size(); si++) {
            if (si) o += ',';
            o += std::to_string(d.segs[si]);
        }
        o += "],\"name\":";
        Json(o, d.name);
        o += ",\"url\":";
        Json(o, d.url);
        o += '}';
    }
    return o + "]";
}

bool DownloadRemove(long long id) {
    Excl x;
    for (auto it = downloads.begin(); it != downloads.end(); ++it)
        if (it->id == id && it->state != DL_ACTIVE) { downloads.erase(it); dlDirty = true; return true; }
    return false;
}

void DownloadsClear() {
    Excl x;
    downloads.erase(std::remove_if(downloads.begin(), downloads.end(), [](const Download& d) { return d.state != DL_ACTIVE; }), downloads.end());
    dlDirty = true;
}

}  // namespace store
