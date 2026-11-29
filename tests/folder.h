// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Real files for the tests that need them: a folder of their own under %TEMP%.
#pragma once
#include <windows.h>
#include <string>

inline std::string Content(const std::wstring& path) {
    std::string data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "(no file)";
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(h, buffer, sizeof(buffer), &got, nullptr) && got) data.append(buffer, got);
    CloseHandle(h);
    return data;
}

inline bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Empty at the start; the files in it are deleted with it.
struct Folder {
    std::wstring path;
    Folder() {
        static int n = 0;
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        path = std::wstring(temp) + L"neonnet-files-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++n);
        CreateDirectoryW(path.c_str(), nullptr);
    }
    ~Folder() {
        WIN32_FIND_DATAW found;
        HANDLE f = FindFirstFileW((path + L"\\*").c_str(), &found);
        if (f != INVALID_HANDLE_VALUE) {
            do DeleteFileW(File(found.cFileName).c_str());
            while (FindNextFileW(f, &found));
            FindClose(f);
        }
        RemoveDirectoryW(path.c_str());
    }
    Folder(const Folder&) = delete;
    std::wstring File(const std::wstring& name) const { return path + L"\\" + name; }
};

// Another program holds the file for as long as this lives.
struct Held {
    HANDLE h;
    explicit Held(const std::wstring& path) : h(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr)) {}
    ~Held() { CloseHandle(h); }
};
