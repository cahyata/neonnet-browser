// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The saved logins of websites, and the sites the user wants none saved for, in passwords.dat
// (secrets.h encrypts it). An entry that cannot be decrypted stays in the file as it is.
//
// Everything is safe on any thread, except Load(), which comes before anything else.
#pragma once
#include <string>
#include <vector>

namespace passwords {

// Reads <folder>\passwords.dat. An incognito window starts with nothing and saves nothing.
void Load(const std::wstring& folder, bool incognito);

// By origin (sites::OriginOf) and user name, which may be empty.
std::vector<std::wstring> Users(const std::wstring& origin);
// The caller wipes `password` when done with it.
bool Find(const std::wstring& origin, const std::wstring& user, std::wstring& password);
bool Has(const std::wstring& origin, const std::wstring& user);
bool Same(const std::wstring& origin, const std::wstring& user, const std::wstring& password);   // saved already
void Store(const std::wstring& origin, const std::wstring& user, const std::wstring& password);   // adds or replaces
void Remove(int id);     // by the id ListJson() gives
void Clear();            // every saved login; the sites to save none for stay
size_t Count();

bool Never(const std::wstring& origin);   // "never save for this site"
void NeverAdd(const std::wstring& origin);
void NeverRemove(const std::wstring& origin);

// For neonnet://passwords, without any password:
// {"saved":[{"id":1,"origin":"https://x.example","user":"u"}],"never":["https://y.example"]}
std::string ListJson();

}  // namespace passwords
