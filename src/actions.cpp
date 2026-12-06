// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "actions.h"
#include "settings.h"

namespace actions {
namespace {

// A site-exception entry: a host, not empty, under 256 characters.
bool Host(const std::wstring& v, bool) { return !v.empty() && v.size() < 256; }

struct Row {
    Kind kind;
    const wchar_t* page;                                 // the name the settings page sends
    bool (*valid)(const std::wstring& value, bool engineExists);
};

const Row ROWS[] = {
    { Kind::Search, L"search", [](const std::wstring&, bool engineExists) { return engineExists; } },
    { Kind::CheckUpdate, L"checkUpdate",
      [](const std::wstring& v, bool) { return v == L"1" || v == L"restart" || v == L"download"; } },
    { Kind::DefaultBrowser, L"defaultBrowser", [](const std::wstring& v, bool) { return v == L"1"; } },
    { Kind::CookieExemptAdd, L"cookie3pExemptAdd", Host },
    { Kind::CookieExemptDel, L"cookie3pExemptDel", Host },
    { Kind::AdsExemptDel, L"adsExemptDel", Host },
    { Kind::TrackersExemptDel, L"trackersExemptDel", Host },
    { Kind::DarkExemptDel, L"darkExemptDel", Host },
    // a certificate or plain-http address NeonNet itself warned about, under 2100 characters
    { Kind::Proceed, L"proceed",
      [](const std::wstring& v, bool) {
          return v.size() < 2100 && (v.rfind(L"cert|https://", 0) == 0 || v.rfind(L"http|http://", 0) == 0);
      } },
};

static_assert(sizeof(ROWS) / sizeof(ROWS[0]) == (size_t)Kind::Count, "one row per action");

}  // namespace

bool Find(const std::wstring& pageName, Kind& kind) {
    for (const Row& r : ROWS) if (pageName == r.page) { kind = r.kind; return true; }
    return false;
}

bool Valid(Kind kind, const std::wstring& value, bool engineExists) {
    for (const Row& r : ROWS) if (r.kind == kind) return r.valid(value, engineExists);
    return false;
}

bool ValidRequest(const std::wstring& key, const std::wstring& value, bool engineExists) {
    settings::Id id;
    if (settings::Find(key, id)) return settings::Allowed(id, value);
    Kind kind;
    return Find(key, kind) && Valid(kind, value, engineExists);
}

}  // namespace actions
