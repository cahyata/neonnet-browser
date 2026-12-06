// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The actions a NeonNet page asks for under a name that is not a setting (see GLOSSARY.md: an
// action happens once and leaves no value to remember). The settings page sends them in the same
// "key=value" request as a setting. This module is the only owner of that list: one table row says
// the name and the rule for its value, and main.cpp carries each Kind out in a switch, so an action
// cannot be added with a rule and no handler, or the other way round. No CEF and no window code.
#pragma once
#include <string>

namespace actions {

enum class Kind {
    Search,             // choose the search engine
    CheckUpdate,        // check for, download or install an update
    DefaultBrowser,     // open the Windows page where the default browser is chosen
    CookieExemptAdd,    // add a third-party cookie exception
    CookieExemptDel,
    AdsExemptDel,       // remove a per-site exception
    TrackersExemptDel,
    DarkExemptDel,
    Proceed,            // continue past a certificate or plain-http warning
    Count
};

// The kind that goes by this page name. False for a setting and for any unknown name.
bool Find(const std::wstring& pageName, Kind& kind);

// Whether the value is one this action takes. `engineExists` answers for Search, because the
// search engines are not this module's (engines::Exists()).
bool Valid(Kind kind, const std::wstring& value, bool engineExists);

// What the settings page may send as one "key=value": a real setting's own rule (settings::Allowed())
// or one of the actions. Pure: no change is made.
bool ValidRequest(const std::wstring& key, const std::wstring& value, bool engineExists);

}  // namespace actions
