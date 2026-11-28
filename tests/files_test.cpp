// Tests for the files module (src/files.h), with real files in a folder under %TEMP%.
// Run with: build.ps1 -Test

#include "files.h"
#include "test.h"
#include <windows.h>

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
    HANDLE held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);   // another program holds it
    CHECK(held != INVALID_HANDLE_VALUE);
    CHECK(!files::Write(path, "new\n"));
    CloseHandle(held);
    CHECK(Content(path) == "old\n");
    CHECK(!Exists(path + L".tmp"));
    CHECK(!files::Write(dir + L"\\no such folder\\list.txt", "new\n"));
    RemoveDir(dir);
}

}  // namespace

void FilesTests() {
    WritingReplacesTheWholeFile();
    AWriteThatFailsLeavesTheOldFile();
}
