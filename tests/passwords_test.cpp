// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the passwords module (src/passwords.h) and what it encrypts with (src/secrets.h), with
// the real Windows encryption. Run with: build.ps1 -Test

#include "files.h"
#include "folder.h"
#include "passwords.h"
#include "secrets.h"
#include "test.h"

namespace {

const wchar_t* const SITE = L"https://a.example";

std::string File(const Folder& folder) { return Content(folder.File(L"passwords.dat")); }

size_t Lines(const std::string& text, char tag) {
    size_t n = 0;
    for (size_t i = 0; i + 1 < text.size(); i++) if (text[i] == '\n' && text[i + 1] == tag) n++;
    return n;
}

// A line as another Windows account would have written it: well formed, but not to be decrypted.
const std::string FOREIGN_LOGIN = "E\tAAECAwQFBgc=\tAAECAwQFBgc=";
const std::string FOREIGN_NEVER = "N\tCAkKCwwNDg8=";

std::wstring Password(const wchar_t* origin, const wchar_t* user) {
    std::wstring password;
    return passwords::Find(origin, user, password) ? password : L"(none)";
}

void Base64AndEncryption() {
    CHECK(secrets::Encode("") == "" && secrets::Encode("a") == "YQ==" && secrets::Encode("ab") == "YWI=" && secrets::Encode("abc") == "YWJj");
    const std::string binary("\0\xff\x10\x80", 4);
    std::string back = "kept";
    CHECK(secrets::Decode(secrets::Encode(binary), back) && back == binary);
    CHECK(!secrets::Decode("", back) && !secrets::Decode("not base64 !", back) && back == binary);
    CHECK(secrets::Encode(std::string(1000, 'x')).find_first_of("\r\n") == std::string::npos);
    std::string blob, plain;
    CHECK(secrets::Protect("secret", blob) && blob.find("secret") == std::string::npos);
    CHECK(secrets::Unprotect(blob, plain) && plain == "secret");
    CHECK(!secrets::Unprotect("nonsense", plain));
}

void SavingAndReading() {
    Folder folder;
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 0 && passwords::ListJson() == "{\"saved\":[],\"never\":[]}" && !Exists(folder.File(L"passwords.dat")));
    passwords::Store(SITE, L"alice", L"one é ★");
    passwords::Store(SITE, L"", L"nameless");
    passwords::Store(L"https://b.example", L"alice", L"three");
    passwords::NeverAdd(L"https://never.example");
    CHECK(passwords::Count() == 3 && passwords::Users(SITE) == std::vector<std::wstring>({ L"alice", L"" }) && passwords::Users(L"https://c.example").empty());
    CHECK(Password(SITE, L"alice") == L"one é ★" && Password(SITE, L"") == L"nameless" && Password(SITE, L"bob") == L"(none)");
    CHECK(passwords::Has(SITE, L"alice") && !passwords::Has(SITE, L"Alice"));
    CHECK(passwords::Same(SITE, L"", L"nameless") && !passwords::Same(SITE, L"", L"other") && !passwords::Same(SITE, L"bob", L""));
    CHECK(passwords::Never(L"https://never.example") && !passwords::Never(SITE));
    // nothing readable in the file
    const std::string saved = File(folder);
    CHECK(saved.rfind("NEONNET-PASSWORDS 1\nE\t", 0) == 0 && Lines(saved, 'E') == 3 && Lines(saved, 'N') == 1);
    CHECK(saved.find("alice") == std::string::npos && saved.find("example") == std::string::npos && saved.find("nameless") == std::string::npos);
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 3 && Password(SITE, L"alice") == L"one é ★" && passwords::Never(L"https://never.example"));
    CHECK(passwords::ListJson() == "{\"saved\":[{\"id\":1,\"origin\":\"https://a.example\",\"user\":\"alice\"},{\"id\":2,\"origin\":\"https://a.example\",\"user\":\"\"},"
                                   "{\"id\":3,\"origin\":\"https://b.example\",\"user\":\"alice\"}],\"never\":[\"https://never.example\"]}");
    // replacing keeps the entry
    passwords::Store(SITE, L"alice", L"changed");
    CHECK(passwords::Count() == 3 && Password(SITE, L"alice") == L"changed");
    passwords::Remove(2);
    passwords::Remove(999);
    passwords::NeverRemove(L"https://never.example");
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 2 && Password(SITE, L"") == L"(none)" && !passwords::Never(L"https://never.example"));
    CHECK(!Exists(folder.File(L"passwords.dat.bad")));
    passwords::NeverAdd(L"https://n.example");
    passwords::Clear();
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 0 && passwords::Never(L"https://n.example"));
}

void Incognito() {
    Folder folder;
    passwords::Load(folder.path, false);
    passwords::Store(SITE, L"alice", L"kept");
    const std::string before = File(folder);
    passwords::Load(folder.path, true);
    CHECK(passwords::Count() == 0);
    passwords::Store(SITE, L"bob", L"temporary");
    passwords::NeverAdd(SITE);
    CHECK(passwords::Count() == 1 && passwords::Never(SITE));
    passwords::Clear();
    CHECK(File(folder) == before);
}

void WhatCannotBeDecryptedStays() {
    Folder folder;
    passwords::Load(folder.path, false);
    passwords::Store(SITE, L"alice", L"ours");
    std::string text = File(folder) + FOREIGN_LOGIN + "\n" + FOREIGN_NEVER + "\n";
    CHECK(files::Write(folder.File(L"passwords.dat"), text));
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 1 && Password(SITE, L"alice") == L"ours");
    passwords::Store(SITE, L"bob", L"new");
    passwords::Remove(1);
    CHECK(File(folder).find("\n" + FOREIGN_LOGIN + "\n") != std::string::npos && File(folder).find("\n" + FOREIGN_NEVER + "\n") != std::string::npos);
    CHECK(!Exists(folder.File(L"passwords.dat.bad")));
    // "delete all" means these too; the sites to save none for stay
    passwords::Clear();
    CHECK(File(folder) == "NEONNET-PASSWORDS 1\n" + FOREIGN_NEVER + "\n");
}

void ADamagedFile() {
    Folder folder;
    const std::string damaged = "NEONNET-PASSWORDS 1\nnonsense\nE\tonly two\n";
    CHECK(files::Write(folder.File(L"passwords.dat"), damaged));
    passwords::Load(folder.path, false);
    CHECK(passwords::Count() == 0);
    passwords::Store(SITE, L"alice", L"new");
    CHECK(Content(folder.File(L"passwords.dat.bad")) == damaged && Lines(File(folder), 'E') == 1);
}

void AFileThatCannotBeRead() {
    Folder folder;
    passwords::Load(folder.path, false);
    passwords::Store(SITE, L"alice", L"old");
    const std::string before = File(folder);
    {
        Held held(folder.File(L"passwords.dat"));
        passwords::Load(folder.path, false);
    }
    passwords::Store(SITE, L"bob", L"new");
    passwords::Clear();
    CHECK(File(folder) == before);
}

}  // namespace

void PasswordsTests() {
    Base64AndEncryption();
    SavingAndReading();
    Incognito();
    WhatCannotBeDecryptedStays();
    ADamagedFile();
    AFileThatCannotBeRead();
}
