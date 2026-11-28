// Tests for the files module (src/files.h), with real files in a folder under %TEMP%.
// Run with: build.ps1 -Test

#include "files.h"
#include "store.h"
#include "test.h"
#include <windows.h>
#include <algorithm>

namespace {

std::wstring NewDir() {
    static int n = 0;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring dir = std::wstring(temp) + L"neonnet-files-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++n);
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

void RemoveDir(const std::wstring& dir) {
    WIN32_FIND_DATAW found;
    HANDLE f = FindFirstFileW((dir + L"\\*").c_str(), &found);
    if (f != INVALID_HANDLE_VALUE) {
        do DeleteFileW((dir + L"\\" + found.cFileName).c_str());
        while (FindNextFileW(f, &found));
        FindClose(f);
    }
    RemoveDirectoryW(dir.c_str());
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string Content(const std::wstring& path) {
    std::string data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "(no file)";
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(h, buffer, sizeof(buffer), &got, nullptr) && got) data.append(buffer, got);
    CloseHandle(h);
    return data;
}

// Another program holds the file for as long as this lives.
struct Held {
    HANDLE h;
    explicit Held(const std::wstring& path) : h(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr)) {}
    ~Held() { CloseHandle(h); }
};

void WritingReplacesTheWholeFile() {
    const std::wstring dir = NewDir(), path = dir + L"\\list.txt";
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
    RemoveDir(dir);
}

void AWriteThatFailsLeavesTheOldFile() {
    const std::wstring dir = NewDir(), path = dir + L"\\list.txt";
    CHECK(files::Write(path, "old\n"));
    {
        Held held(path);
        CHECK(held.h != INVALID_HANDLE_VALUE);
        CHECK(!files::Write(path, "new\n"));
    }
    CHECK(Content(path) == "old\n");
    CHECK(!Exists(path + L".tmp"));
    CHECK(!files::Write(dir + L"\\no such folder\\list.txt", "new\n"));
    RemoveDir(dir);
}

bool NotedUnreadable(const wchar_t* name) {
    const std::vector<std::wstring> names = files::Unreadable();
    return std::find(names.begin(), names.end(), name) != names.end();
}

using State = files::Saved::State;
const size_t LIMIT = 1024;

void LoadingTellsWhatIsThere() {
    const std::wstring dir = NewDir(), path = dir + L"\\list.txt";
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
    RemoveDir(dir);
}

void AFileThatCannotBeReadIsLeftAlone() {
    const std::wstring dir = NewDir(), path = dir + L"\\held.dat";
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
    RemoveDir(dir);
}

void AFileThatIsTooLargeCountsAsUnreadable() {
    const std::wstring dir = NewDir(), path = dir + L"\\large.dat";
    CHECK(files::Write(path, std::string(LIMIT, 'x')));
    files::Saved file(path, LIMIT);
    std::string data;
    CHECK(file.Load(data) == State::Unreadable);
    CHECK(!file.Save("new\n") && Content(path).size() == LIMIT);
    CHECK(files::Write(path, std::string(LIMIT - 1, 'x')) && file.Load(data) == State::Read);
    RemoveDir(dir);
}

void WhatWasNotUnderstoodIsCopiedAsideFirst() {
    const std::wstring dir = NewDir(), path = dir + L"\\list.txt";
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
    RemoveDir(dir);
}

void WithoutACopyTheFileStays() {
    const std::wstring dir = NewDir(), path = dir + L"\\list.txt";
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
    RemoveDir(dir);
}

// The same rules through the lists store.cpp keeps.
void BookmarksThatCannotBeReadStay() {
    const std::wstring dir = NewDir(), path = dir + L"\\bookmarks.txt";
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
    RemoveDir(dir);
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
}
