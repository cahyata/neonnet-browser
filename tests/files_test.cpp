// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the files module (src/files.h), with real files in a folder under %TEMP%.
// Run with: build.ps1 -Test

#include "files.h"
#include "folder.h"
#include "store.h"
#include "test.h"
#include <windows.h>
#include <algorithm>

namespace {

void WritingReplacesTheWholeFile() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\list.txt";
    CHECK(files::Write(path, "a long first version\n"));
    CHECK(Content(path) == "a long first version\n");
    CHECK(files::Write(path, "short\n"));
    CHECK(Content(path) == "short\n");
    CHECK(files::Write(path, ""));
    CHECK(Content(path) == "");
    const std::string large(3 * 1024 * 1024, 'x');
    CHECK(files::Write(path, large));
    CHECK(Content(path) == large);
    CHECK(!Exists(path + L".tmp"));
}

void AWriteThatFailsLeavesTheOldFile() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\list.txt";
    CHECK(files::Write(path, "old\n"));
    {
        Held held(path);
        CHECK(held.h != INVALID_HANDLE_VALUE);
        CHECK(!files::Write(path, "new\n"));
    }
    CHECK(Content(path) == "old\n");
    CHECK(!Exists(path + L".tmp"));
    CHECK(!files::Write(dir + L"\\no such folder\\list.txt", "new\n"));
}

bool NotedUnreadable(const wchar_t* name) {
    const std::vector<std::wstring> names = files::Unreadable();
    return std::find(names.begin(), names.end(), name) != names.end();
}

using State = files::Saved::State;
const size_t LIMIT = 1024;

void LoadingTellsWhatIsThere() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\list.txt";
    std::string data = "left over";
    files::Saved file(path, LIMIT);
    CHECK(file.Load(data) == State::Missing && data.empty() && !file.Blocked());
    CHECK(files::Saved(dir + L"\\no such folder\\list.txt", LIMIT).Load(data) == State::Missing);
    CHECK(file.Save("one\n"));
    CHECK(file.Load(data) == State::Read && data == "one\n");
    CHECK(file.Save(""));
    CHECK(file.Load(data) == State::Read && data.empty());
    CHECK(file.Remove() && !Exists(path));
    CHECK(file.Remove());   // nothing to delete is no failure
}

void AFileThatCannotBeReadIsLeftAlone() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\held.dat";
    CHECK(files::Write(path, "old\n"));
    files::Saved file(path, LIMIT);
    std::string data;
    CHECK(!NotedUnreadable(L"held.dat"));
    {
        Held held(path);
        CHECK(file.Load(data) == State::Unreadable && data.empty() && file.Blocked());
    }
    CHECK(NotedUnreadable(L"held.dat"));
    CHECK(!file.Save("new\n"));   // also after the other program let go
    CHECK(!file.Remove());
    CHECK(Content(path) == "old\n" && !Exists(path + L".bad"));
    CHECK(file.Load(data) == State::Read && file.Save("new\n"));   // read after all: it may be replaced
    CHECK(Content(path) == "new\n");
    file.Refuse();
    CHECK(file.Blocked() && !file.Save("newer\n") && Content(path) == "new\n");
}

void AFileThatIsTooLargeCountsAsUnreadable() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\large.dat";
    CHECK(files::Write(path, std::string(LIMIT, 'x')));
    files::Saved file(path, LIMIT);
    std::string data;
    CHECK(file.Load(data) == State::Unreadable);
    CHECK(!file.Save("new\n") && Content(path).size() == LIMIT);
    CHECK(files::Write(path, std::string(LIMIT - 1, 'x')) && file.Load(data) == State::Read);
}

void WhatWasNotUnderstoodIsCopiedAsideFirst() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\list.txt";
    std::string data;
    files::Saved file(path, LIMIT);
    CHECK(files::Write(path, "garbled one\n") && file.Load(data) == State::Read);
    file.Unrecognised();
    CHECK(!Exists(path + L".bad"));   // only a save needs the copy: an incognito window never saves
    CHECK(file.Save("new\n"));
    CHECK(Content(path + L".bad") == "garbled one\n" && Content(path) == "new\n");
    CHECK(file.Save("newer\n") && !Exists(path + L".bad2"));   // once
    // the next time, the earlier copy stays
    CHECK(files::Write(path, "garbled two\n") && file.Load(data) == State::Read);
    file.Unrecognised();
    CHECK(file.Remove() && !Exists(path));
    CHECK(Content(path + L".bad") == "garbled one\n" && Content(path + L".bad2") == "garbled two\n");
}

void WithoutACopyTheFileStays() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\list.txt";
    std::string data;
    files::Saved file(path, LIMIT);
    CHECK(files::Write(path, "garbled\n") && file.Load(data) == State::Read);
    file.Unrecognised();
    {
        Held held(path);   // cannot be copied now
        CHECK(!file.Save("new\n"));
    }
    CHECK(Content(path) == "garbled\n");
    CHECK(file.Save("new\n") && Content(path + L".bad") == "garbled\n");
}

// The same rules through the lists store.cpp keeps.
void BookmarksThatCannotBeReadStay() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\bookmarks.txt";
    const std::string old = "1700000000000\thttps://old.example/\tOld\n";
    CHECK(files::Write(path, old));
    {
        Held held(path);
        store::Load(dir);
    }
    CHECK(store::AddBookmark(L"https://new.example/", L"New") != 0);
    CHECK(!store::SaveIfDirty());
    CHECK(Content(path) == old);

    CHECK(files::Write(path, "not a bookmark\n" + old));
    store::Load(dir);
    CHECK(store::FindBookmark(L"https://old.example/") != 0);
    CHECK(store::AddBookmark(L"https://new.example/", L"New") != 0 && store::SaveIfDirty());
    CHECK(Content(path + L".bad") == "not a bookmark\n" + old);
    CHECK(Content(path).find("https://new.example/") != std::string::npos);

    // what NeonNet wrote itself is understood: no further copy
    store::Load(dir);
    CHECK(store::AddBookmark(L"https://third.example/", L"Third") != 0 && store::SaveIfDirty());
    CHECK(!Exists(path + L".bad2"));
}

// A save on its own thread: a change made while it runs is not lost, and SaveIfDirty() waits for it.
void ABackgroundSaveLosesNothing() {
    const Folder folder;
    const std::wstring dir = folder.path, path = dir + L"\\history.txt";
    store::Load(dir);
    store::Visit(0, L"https://first.example/");
    CHECK(store::SaveInBackground());
    store::Visit(0, L"https://second.example/");   // while the first one may still be running
    CHECK(store::SaveIfDirty());
    const std::string text = Content(path);
    CHECK(text.find("https://first.example/") != std::string::npos);
    CHECK(text.find("https://second.example/") != std::string::npos);
    store::Load(dir);
    CHECK(store::HistoryJson(L"second.example", 10).find("https://second.example/") != std::string::npos);
}

}  // namespace

void FilesTests() {
    WritingReplacesTheWholeFile();
    AWriteThatFailsLeavesTheOldFile();
    LoadingTellsWhatIsThere();
    AFileThatCannotBeReadIsLeftAlone();
    AFileThatIsTooLargeCountsAsUnreadable();
    WhatWasNotUnderstoodIsCopiedAsideFirst();
    WithoutACopyTheFileStays();
    BookmarksThatCannotBeReadStay();
    ABackgroundSaveLosesNothing();
}
