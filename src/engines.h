// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Search engines for text typed in the address bar: the built-in ones, the user's own (saved in
// engines.dat) and which one is chosen.
//
// Everything is safe on any thread, except Load(), which comes before anything else.
#pragma once
#include "settings.h"   // settings::Storage: where the chosen engine is remembered
#include <string>

namespace engines {

struct Engine { std::wstring id, name, url; };

// Reads <folder>\engines.dat and the chosen engine ("SearchEngine" in `storage`, which must live
// as long as engines change). An incognito window changes its engines without saving them.
void Load(const std::wstring& folder, settings::Storage& storage, bool incognito);

Engine Current();   // the chosen one
// Its results page for a query that is already encoded for an address. A custom engine marks the
// place with %s or {query}; otherwise the query goes at the end (as buildSearchUrl() in
// chrome.html does).
std::wstring SearchUrl(const std::wstring& encodedQuery);
// Every engine as a JSON array of {id, name, custom} and, with `withUrl`, url.
std::string Json(bool withUrl);

bool Exists(const std::wstring& id);
bool Select(const std::wstring& id);   // false: there is no such engine
// Changes the custom engine `id`, or adds one (and chooses it) when no custom engine has that id.
// False, with the reason in `error`, when it cannot be saved.
bool Save(const std::wstring& id, std::wstring name, std::wstring url, std::string& error, std::wstring& savedId);
// Save() for the settings page's {"id":"...","name":"...","url":"..."}.
bool SaveFromJson(const std::string& body, std::string& error, std::wstring& savedId);
bool Remove(const std::wstring& id);   // custom engines only; false when there was none

}  // namespace engines
