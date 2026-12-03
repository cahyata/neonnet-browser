// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The bookmark list and its rules: bookmarks and folders, the parent paths ("Work/News"), adding,
// editing, moving, deleting a folder with everything under it, the JSON the pages read, the
// Netscape HTML Chrome and Firefox export and import, and the text file NeonNet itself keeps.
//
// The list owns the order (as added) and the rules; the caller owns the clock and the id counter,
// because the ids are shared with the history and the downloads. Nothing here touches a file, a
// lock, CEF or a window: store.cpp keeps the list behind its lock and passes `UnixMs()` in.
//
// No function changes anything while the caller says the window is incognito: store.cpp checks
// that before it calls in. `List::Parse()` and `List::ImportHtml()` report what they did not
// understand, so the owner can call `files::Saved::Unrecognised()`.
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace bookmarks {

struct Item {
    long long id = 0;
    long long time = 0;   // unix ms
    bool folder = false;  // saved on disk as url = "folder://"
    std::wstring url, title, parent;
};

// The address rule the lists share: http, https and file, never NeonNet's own pages, under 8192.
bool Recordable(const std::wstring& url);

std::wstring CleanFolderName(const std::wstring& raw);
std::wstring CleanParentPath(const std::wstring& raw);
std::wstring JoinPath(const std::wstring& parent, const std::wstring& name);

class List {
public:
    // `nextId` gives the id of each new entry; it is shared with the other saved lists.
    explicit List(std::function<long long()> nextId) : nextId_(std::move(nextId)) {}

    const std::vector<Item>& Items() const { return items_; }
    size_t Size() const { return items_.size(); }
    void Clear() { items_.clear(); }

    // bookmarks.txt: `time TAB url-or-folder:// TAB title [TAB parent]`, one line each. Replaces
    // the list. False: a line was not understood and was skipped.
    bool Parse(const std::string& text);
    std::string Serialize() const;
    // Adds a folder entry for every parent path that has none (after a load, or an import that
    // left one out).
    void EnsureFolders();
    // Adds the folders of `path` that are missing; the count of those it added.
    int EnsureFolder(const std::wstring& path, long long time);

    bool FolderExists(const std::wstring& parent, const std::wstring& name, long long ignoreId = 0) const;
    long long Find(const std::wstring& url) const;   // 0 when not bookmarked
    // 0: not recordable. The id of the existing bookmark of that address in that parent, else the
    // new one.
    long long Add(const std::wstring& url, const std::wstring& title, const std::wstring& parent,
                  long long time);
    // 0: empty name, a folder of that name in that parent, or a parent that cannot be made.
    long long AddFolder(const std::wstring& name, const std::wstring& parent, long long time);
    // A folder takes its whole subtree with it.
    bool Delete(long long id);
    // A folder is renamed or moved (its children's paths follow); a bookmark is changed. A folder
    // cannot move into itself or under a name its new parent already has.
    bool Edit(long long id, const std::wstring& title, const std::wstring& url,
              const std::wstring& parent, bool updateParent, long long time);
    bool Edit(long long id, const std::wstring& title, const std::wstring& url, long long time);

    std::string Json() const;
    std::string BarJson(const std::wstring& parent) const;
    std::string ExportHtml(long long nowMs) const;
    bool ImportHtml(const std::string& html, long long nowMs, int& addedBookmarks, int& addedFolders);

private:
    long long NewId() { return nextId_(); }
    bool HasBookmark(const std::wstring& url, const std::wstring& parent) const;

    std::function<long long()> nextId_;
    std::vector<Item> items_;
};

}  // namespace bookmarks
