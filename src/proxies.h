// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The proxy servers the user saved, in proxies.dat (secrets.h encrypts it). An entry that cannot
// be decrypted stays in the file as it is. Which server is used, whether the tunnel is on and
// everything about the connection is not kept here.
//
// Everything is safe on any thread, except Load(), which comes before anything else.
#pragma once
#include <string>
#include <vector>

namespace proxies {

struct Profile {
    int id = 0;
    std::wstring name, scheme, host, user, bypass;   // scheme: socks5, https or http
    int port = 1080;
    bool hasPassword = false;                        // Password() gives it
};

// Reads <folder>\proxies.dat; when there is none yet, writes an empty one and returns false. An
// incognito window changes nothing in the file.
bool Load(const std::wstring& folder, bool incognito);

std::vector<Profile> List();   // in the order they were added
bool Empty();
bool Find(int id, Profile& profile);
// Whether a login asked for by the server `host`:`port` is for this profile's server. A port of 0
// means that none was named.
bool IsServer(const Profile& profile, const std::wstring& host, int port);
// False when the profile has no password or it cannot be decrypted. The caller wipes it.
bool Password(int id, std::wstring& password);

// Changes the profile numbered `wanted.id`, or adds one when there is none with that number.
// With an empty `password`, `keepPassword` says whether a changed profile keeps the one it has.
// False, with the reason in `error`, when it cannot be saved.
bool Save(Profile wanted, const std::wstring& password, bool keepPassword, std::string& error, int& savedId);
// Reads the settings page's profile into `wanted`, `password` and `keepPassword`; Save() then
// checks and keeps it. False, with the reason in `error`, when the payload is not a JSON object.
// The caller wipes `password` once it has been used.
bool DecodeProfile(const std::string& body, Profile& wanted, std::wstring& password, bool& keepPassword,
                   std::string& error);
bool Remove(int id);   // false when there was none

// JSON arrays without any password: for the settings page
// ({id, name, scheme, host, port, user, hasPass, bypass}) and for the toolbar
// ({id, name, scheme, host, port, hasAuth}).
std::string SettingsJson();
std::string ToolbarJson();

}  // namespace proxies
