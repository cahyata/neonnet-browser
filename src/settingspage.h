// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The JSON of the settings page's answer (`Api::Settings`): the chosen search engine, the Chromium
// version, every setting, the update state, the counters, the DoH providers and accent presets, and
// the four lists of sites exempt from a blocker.
//
// main.cpp gathers a View from the engines, the settings, the updater, the registry, the store, the
// passwords and the window; Build() writes the text. Nothing here touches a window, a lock, a file,
// CEF or a clock, so `tests/settingspage_test.cpp` checks the text on its own.
//
// The JSON is byte for byte what main.cpp's SettingsJson() wrote before the move, including its
// escaping: JsonUtf8() writes '<' as \u003c. `settingsFragment` is the key/value text that
// settings::AppendJson() appends (no braces), inserted where that call was.
#pragma once
#include "updstate.h"

#include <cstddef>
#include <string>
#include <vector>

namespace settingspage {

// Everything SettingsJson() read, as plain values.
struct View {
    std::wstring searchUrl;    // the chosen search engine's url
    std::wstring searchId;     // and its id
    std::string enginesJson = "[]";   // engines::Json(true)
    std::wstring chromium;     // the four-part version from cef_version_info(4..7)
    size_t scriptTotal = 0, scriptEnabled = 0;   // userscripts::Counts()
    size_t extTotal = 0, extEnabled = 0;         // the browser extensions (extscan::Installed()); 0 in an incognito window
    updstate::Snapshot upd;    // the updater's state, as the IO thread may read it
    bool incognito = false, installed = false, defaultBrowser = false;
    int strippedCount = 0, passwordCount = 0, blockedCount = 0;
    std::wstring downloadDir;  // DownloadBaseDir(false)
    std::string settingsFragment;   // what settings::AppendJson() appends: key/value text, no braces
    std::vector<std::wstring> adsExempt, trackersExempt, cookie3pExempt, darkExempt;   // sites::Entries()
    std::wstring version;      // APP_VERSION
};

// The settings page's answer.
std::string Build(const View& v);

}  // namespace settingspage
