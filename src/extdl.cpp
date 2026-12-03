// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "extdl.h"
#include <cwctype>

namespace extdl {

namespace {

constexpr size_t NONE = std::wstring::npos;

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

// The scheme, host and path of an address, when it is one this module will look at. A login and a
// port are refused: a store host is the host itself, not a name in front of another one.
struct Url {
    bool ok = false;
    std::wstring host;
    std::wstring path;
};

Url Parse(const std::wstring& url) {
    Url out;
    const size_t sep = url.find(L"://");
    if (sep == NONE || Lower(url.substr(0, sep)) != L"https") return out;

    const size_t start = sep + 3;
    const size_t authorityEnd = url.find_first_of(L"/?#", start);
    const std::wstring authority = url.substr(start, authorityEnd == NONE ? NONE : authorityEnd - start);
    if (authority.empty() || authority.find_first_of(L"@:") != NONE) return out;
    for (wchar_t c : authority) {
        if (c <= L' ' || c == L'\\') return out;
    }

    out.host = Lower(authority);
    if (authorityEnd != NONE) {
        const size_t pathEnd = url.find_first_of(L"?#", authorityEnd);
        out.path = url.substr(authorityEnd, pathEnd == NONE ? NONE : pathEnd - authorityEnd);
    }
    out.ok = true;
    return out;
}

bool StoreHost(const std::wstring& host) {
    static const wchar_t* const hosts[] = {
        L"clients2.google.com", L"clients2.googleusercontent.com", L"chromewebstore.google.com",
    };
    for (const wchar_t* h : hosts) if (host == h) return true;
    return false;
}

// The update service's path, or a package named with the store's extension.
bool CrxPath(const std::wstring& path) {
    static const std::wstring service = L"/service/update2/crx";
    const std::wstring low = Lower(path);
    const size_t at = low.find(service);
    if (at != NONE && (at + service.size() == low.size() || low[at + service.size()] == L'/')) return true;
    return low.size() >= 4 && low.compare(low.size() - 4, 4, L".crx") == 0;
}

bool ChromeExtensionMime(const std::wstring& mime) {
    const size_t first = mime.find_first_not_of(L" \t");
    if (first == NONE) return false;
    const size_t last = mime.find_last_not_of(L" \t");
    return Lower(mime.substr(first, last - first + 1)) == L"application/x-chrome-extension";
}

bool ReservedName(const std::wstring& stem) {
    const std::wstring low = Lower(stem);
    static const wchar_t* const names[] = { L"con", L"prn", L"aux", L"nul" };
    for (const wchar_t* n : names) if (low == n) return true;
    if (low.size() == 4) {
        const std::wstring head = low.substr(0, 3);
        const wchar_t digit = low[3];
        if ((head == L"com" || head == L"lpt") && digit >= L'1' && digit <= L'9') return true;
    }
    return false;
}

}  // namespace

bool IsWebStoreInstall(const std::wstring& url, const std::wstring& origUrl, const std::wstring& mime) {
    const Url request = Parse(url);
    if (!request.ok || !StoreHost(request.host)) return false;

    Url origin;
    if (!origUrl.empty()) {
        origin = Parse(origUrl);
        if (!origin.ok || !StoreHost(origin.host)) return false;
    }
    return CrxPath(request.path) || (origin.ok && CrxPath(origin.path)) || ChromeExtensionMime(mime);
}

std::wstring TempName(const std::wstring& suggestedName) {
    std::wstring base = suggestedName;
    const size_t slash = base.find_last_of(L"\\/");
    if (slash != NONE) base = base.substr(slash + 1);

    const size_t dot = base.find_last_of(L'.');
    std::wstring stem = dot == NONE ? base : base.substr(0, dot);

    bool id = stem.size() == 32;
    for (wchar_t c : stem) {
        const wchar_t low = (wchar_t)towlower(c);
        if (low < L'a' || low > L'p') { id = false; break; }
    }
    if (id) {
        for (auto& c : stem) c = (wchar_t)towlower(c);
        return stem + L".crx";
    }

    std::wstring out;
    for (wchar_t c : stem) {
        const bool keep = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                          (c >= L'0' && c <= L'9') || c == L'-';
        if (keep) out += c;
        else if (!out.empty() && out.back() != L'_') out += L'_';
    }
    while (!out.empty() && out.back() == L'_') out.pop_back();
    if (out.size() > 64) {
        out.resize(64);
        while (!out.empty() && out.back() == L'_') out.pop_back();
    }
    if (out.empty() || ReservedName(out)) out = L"extension";
    return out + L".crx";
}

}  // namespace extdl
