// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The table of NeonNet's own pages: which page path on https://neonnet.ui/ is served from which
// embedded resource (resource.h). main.cpp's scheme handler asks this module and does nothing else
// with the path, so a page that is embedded but missing here is caught by tests/uipages_test.cpp.
// No CEF and no window code.
#pragma once
#include <string>

namespace uipages {

// The id of the embedded resource (IDR_* from src/resource.h) that serves this page path on
// https://neonnet.ui/, or 0 when there is no such page. `path` is what follows the host without the
// leading slash and without the query: "settings.html", "" (the new tab page), ...
int ResourceFor(const std::wstring& path);

}  // namespace uipages
