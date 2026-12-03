// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Builds the list of installed Chromium extensions NeonNet shows on its Extensions page, from the
// profile's Preferences/Secure Preferences text and each extension's manifest and messages text.
// No CEF, no Win32 window code and no direct file reads: every function takes text and returns
// results, so tests/extlist_test.cpp checks all rules without touching disk.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace extlist {

struct Entry {
    std::wstring id, name, version, description;
    bool enabled = false;
    bool fromStore = false;
    bool hasOptions = false;
    bool hasPopup = false;
    std::wstring optionsPage, popupPage;   // paths relative to the extension root, never absolute, never containing ..
    std::wstring iconPath;                 // relative path to the extension's PNG icon, sanitized like optionsPage
    std::wstring icon;                     // data:image/png;base64,... URL, or ""
    // What the details view shows, all read from the manifest.
    int manifestVersion = 0;
    std::wstring homepage;                 // homepage_url when it is an http(s) address, else ""
    std::vector<std::wstring> permissions; // API permissions by name ("tabs", "storage"), at most 40
    std::vector<std::wstring> hosts;       // match patterns the extension may read or change, at most 30
    bool allSites = false;                 // one of the hosts covers every site
};

// preferencesJson: contents of the Preferences / Secure Preferences file. One manifest per
// extension: the caller passes {id, manifest.json text, messages.json text for the page language or "" }.
struct Source {
    std::wstring id;
    std::string manifestJson;
    std::string messagesJson;
};

std::vector<Entry> Build(const std::string& preferencesJson, const std::vector<Source>& sources);
// Shows the switches that are still waiting for the profile file to catch up: Chromium writes its
// preferences lazily, so a list read right after a switch can be seconds out of date. For each entry
// whose id is in `wanted`, an entry that already agrees has its id erased from `wanted`; otherwise the
// entry takes the wanted state. Ids in `wanted` that no entry has (the extension is gone) are erased.
void Overlay(std::vector<Entry>& entries, std::map<std::wstring, bool>& wanted);
// The address to open for one of the listed extensions, or "" when the request names none of them.
// `page`: "options" and "popup" give the extension's own page (only when its manifest has one),
// "manage" Chromium's page for that extension, where it is turned off or removed. The page never
// sends an address: what is opened is always built here from a listed extension.
std::wstring PageUrl(const std::vector<Entry>& entries, const std::wstring& id, const std::wstring& page);
// Where "Get extensions" goes.
const wchar_t* StoreUrl();
// Encodes a PNG byte buffer (1..65536 bytes, starting with the 8-byte PNG signature) as a data URL, or "".
std::wstring PngDataUrl(const std::string& bytes);
std::string ToJson(const std::vector<Entry>& entries);   // what the page reads; uses JsonUtf8 conventions (escapes "<")

}  // namespace extlist
