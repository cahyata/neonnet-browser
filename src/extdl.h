// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Extension installs from the Chrome Web Store: which downloads are an extension being installed, and
// the name its temporary copy gets. No CEF and no window code. Tests: tests/extdl_test.cpp.
//
// Chromium asks for the package through the ordinary download path. Giving that one download a
// temporary file, and keeping it out of the downloads list, is what lets Chromium install the
// extension; see "Extensions from the Chrome Web Store" in docs/ARCHITECTURE.md.
#pragma once
#include <string>

namespace extdl {

// True when this download is a Chrome Web Store extension package: https; the request, and its
// origin when it has one, on a store host; and either the update service's path, a name ending in
// ".crx", or the store's MIME type. A ".crx" from anywhere else stays an ordinary download.
bool IsWebStoreInstall(const std::wstring& url, const std::wstring& origUrl, const std::wstring& mime);

// A file name for the temporary package: the extension id ("<id>.crx") when the suggested name is
// one, else the suggested name reduced to letters, digits, "_" and "-", then ".crx". Never empty
// and never a path, so the file always lands directly in the folder it is asked for.
std::wstring TempName(const std::wstring& suggestedName);

}  // namespace extdl
