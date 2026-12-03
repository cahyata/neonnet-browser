// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Reads what Chromium keeps of the installed extensions out of the profile folder and gives it to
// extlist, which decides what is listed. This is the only file access the Extensions page needs for
// them: it never writes, and it never loads or runs an extension (Chromium does that).
#pragma once
#include <string>
#include <vector>
#include "extlist.h"

namespace extscan {

// The listed extensions of the profile at `profileDir` (the folder that holds `Default`). Empty when
// the profile has none, or when its files are missing or cannot be read.
std::vector<extlist::Entry> Installed(const std::wstring& profileDir);

}  // namespace extscan
