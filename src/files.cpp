// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "files.h"
#include <windows.h>
#include <algorithm>
#include <mutex>

namespace files {
namespace {

std::mutex g_mu;
std::vector<std::wstring> g_unreadable;

void NoteUnreadable(const std::wstring& path) {
    const std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    std::lock_guard<std::mutex> lock(g_mu);
    if (std::find(g_unreadable.begin(), g_unreadable.end(), name) == g_unreadable.end()) g_unreadable.push_back(name);
}

}  // namespace

bool Write(const std::wstring& path, const std::string& data) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    // without the flush, the new name can reach the disk before the new content does
    bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size() &&
              FlushFileBuffers(h);
    CloseHandle(h);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

Saved::State Saved::Load(std::string& data) {
    data.clear();
    blocked_ = copyFirst_ = false;
    HANDLE h = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD why = GetLastError();
        if (why == ERROR_FILE_NOT_FOUND || why == ERROR_PATH_NOT_FOUND) return State::Missing;
    } else {
        LARGE_INTEGER size{};
        bool ok = GetFileSizeEx(h, &size) && (unsigned long long)size.QuadPart < limit_;
        if (ok) {
            data.resize((size_t)size.QuadPart);
            DWORD got = 0;
            ok = data.empty() || (ReadFile(h, data.data(), (DWORD)data.size(), &got, nullptr) && got == data.size());
        }
        CloseHandle(h);
        if (ok) return State::Read;
        data.clear();
    }
    blocked_ = true;
    NoteUnreadable(path_);
    return State::Unreadable;
}

bool Saved::MayReplace() {
    if (blocked_) return false;
    if (!copyFirst_) return true;
    for (int n = 1; n < 100; n++) {
        const std::wstring copy = path_ + L".bad" + (n > 1 ? std::to_wstring(n) : std::wstring());
        if (CopyFileW(path_.c_str(), copy.c_str(), TRUE /* never over an earlier copy */) || GetLastError() == ERROR_FILE_NOT_FOUND) {
            copyFirst_ = false;
            return true;
        }
        if (GetLastError() != ERROR_FILE_EXISTS) break;
    }
    return false;   // no copy, so the file stays
}

bool Saved::Save(const std::string& data) { return MayReplace() && Write(path_, data); }

bool Saved::Remove() { return MayReplace() && (DeleteFileW(path_.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND); }

std::vector<std::wstring> Unreadable() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_unreadable;
}

}  // namespace files
