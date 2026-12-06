// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "uipages.h"
#include "resource.h"

#include <cstddef>

namespace uipages {
namespace {

// One row per page path. The two aliases ("" and "newtab.html", "userscripts.html" and
// "extensions.html") are rows of their own, so every path NeonNet serves is listed here.
struct Page {
    const wchar_t* path;
    int resource;
};

const Page kPages[] = {
    { L"chrome.html",      IDR_CHROME },
    { L"newtab.html",      IDR_NEWTAB },
    { L"",                 IDR_NEWTAB },
    { L"history.html",     IDR_HISTORY },
    { L"bookmarks.html",   IDR_BOOKMARKS },
    { L"downloads.html",   IDR_DOWNLOADS },
    { L"settings.html",    IDR_SETTINGS },
    { L"performance.html", IDR_PERFORMANCE },
    { L"warning.html",     IDR_WARNING },
    { L"error.html",       IDR_ERROR },
    { L"passwords.html",   IDR_PASSWORDS },
    { L"permissions.html", IDR_PERMISSIONS },
    { L"extensions.html",  IDR_EXTENSIONS },
    { L"userscripts.html", IDR_EXTENSIONS },
};

}  // namespace

int ResourceFor(const std::wstring& path) {
    for (const Page& page : kPages)
        if (path == page.path) return page.resource;
    return 0;
}

}  // namespace uipages
