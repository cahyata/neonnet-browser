// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Keeps the Chrome extensions other software registers system-wide (Internet Download Manager and
// the like, in HKCU/HKLM Software\Google\Chrome\Extensions) out of the NeonNet profile.
//
// Chromium reads the pref `extensions.block_external_extensions` when it creates the profile, which
// is inside CefInitialize: a CefRequestContext::SetPreference() in OnContextInitialized() comes too
// late, and the first start of a fresh profile has already installed them. So the pref is written
// into the profile's `Preferences` file before CefInitialize.
//
// Chromium's own file is edited as text, not parsed and written back: every other byte stays as it
// is. A file that is not one JSON object is left alone (Chromium resets it itself). Nothing here
// touches CEF or a window, so `tests/profileprefs_test.cpp` checks it on its own.
#pragma once
#include <string>

namespace profileprefs {

enum class Outcome {
    Already,      // the pref was set to true already: no change
    Changed,      // `text` now has it
    Unreadable,   // `text` is not one JSON object: no change
};

// `text` is the content of a Preferences file (empty: there is none yet). On Changed it holds the
// same file with `extensions.block_external_extensions` true.
Outcome BlockExternalExtensions(std::string& text);

enum class Result { Already, Written, Skipped };

// The same for the file <profileFolder>\Preferences (the "Default" folder of the profile), made when
// it is missing together with the folders above it. Skipped: the file could not be read or written
// or is not JSON, and stays as it was. Call it before CefInitialize, never while Chromium runs.
Result BlockExternalExtensionsIn(const std::wstring& profileFolder);

}  // namespace profileprefs
