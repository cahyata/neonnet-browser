// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "extscan.h"
#include <windows.h>
#include <map>

namespace extscan {
namespace {

// Chromium and the page read these while NeonNet runs, so a huge file is not one of theirs.
constexpr DWORD MAX_FILE = 8u << 20;

bool ReadText(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart >= 0 && size.QuadPart < MAX_FILE;
    if (ok) {
        out.resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

// Sub-folders of `dir`, by name.
std::vector<std::wstring> Folders(const std::wstring& dir) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return names;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return names;
}

// Chromium keeps one version of an extension at a time, but an update leaves the old folder until it
// is cleaned up: the greatest name is the newest one for the names Chromium gives ("1.2.3_0").
std::wstring NewestVersion(const std::wstring& idDir) {
    std::wstring best;
    for (const auto& v : Folders(idDir))
        if (CompareStringOrdinal(v.c_str(), -1, best.c_str(), -1, FALSE) == CSTR_GREATER_THAN) best = v;
    return best;
}

// The messages of the language the page most likely wants, else any the extension ships.
bool ReadMessages(const std::wstring& root, std::string& out) {
    const std::wstring base = root + L"\\_locales\\";
    for (const wchar_t* lang : { L"en", L"en_US", L"en_GB" })
        if (ReadText(base + lang + L"\\messages.json", out)) return true;
    for (const auto& l : Folders(root + L"\\_locales"))
        if (ReadText(base + l + L"\\messages.json", out)) return true;
    return false;
}

}  // namespace

std::vector<extlist::Entry> Installed(const std::wstring& profileDir) {
    const std::wstring def = profileDir + L"\\Default";
    std::string prefs;
    // Chromium keeps the extensions' state in Secure Preferences; the plain file only as a fallback.
    if (!ReadText(def + L"\\Secure Preferences", prefs) && !ReadText(def + L"\\Preferences", prefs)) return {};

    std::vector<extlist::Source> sources;
    std::map<std::wstring, std::wstring> versions;   // id -> newest version folder
    for (const auto& id : Folders(def + L"\\Extensions")) {
        const std::wstring idDir = def + L"\\Extensions\\" + id;
        const std::wstring ver = NewestVersion(idDir);
        if (ver.empty()) continue;
        extlist::Source s;
        s.id = id;
        if (!ReadText(idDir + L"\\" + ver + L"\\manifest.json", s.manifestJson)) continue;
        ReadMessages(idDir + L"\\" + ver, s.messagesJson);
        versions[id] = ver;
        sources.push_back(std::move(s));
    }
    std::vector<extlist::Entry> entries = extlist::Build(prefs, sources);
    for (auto& e : entries) {
        if (e.iconPath.empty()) continue;
        const auto it = versions.find(e.id);
        if (it == versions.end()) continue;
        std::wstring rel = e.iconPath;
        for (auto& c : rel) {
            if (c == L'/') c = L'\\';
        }
        std::string bytes;
        if (ReadText(def + L"\\Extensions\\" + e.id + L"\\" + it->second + L"\\" + rel, bytes)) {
            e.icon = extlist::PngDataUrl(bytes);
        }
    }
    return entries;
}

}  // namespace extscan
