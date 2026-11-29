// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "passwords.h"
#include "files.h"
#include "json.h"
#include "secrets.h"
#include <windows.h>
#include <algorithm>
#include <mutex>
#include <set>

namespace passwords {
namespace {

struct Entry { int id = 0; std::wstring origin, user; std::string blob; };   // blob: the password, encrypted

const char HEADER[] = "NEONNET-PASSWORDS 1";
const size_t MAX_ENTRIES = 5000;

std::mutex g_mu;   // the settings page reads the list on the IO thread
std::vector<Entry> g_entries;
std::set<std::wstring> g_never;
std::vector<std::string> g_kept;   // lines of the file that cannot be decrypted: written back as they are
int g_nextId = 1;
files::Saved g_file;
bool g_incognito = false;

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

template <class S> void Wipe(S& s) { if (!s.empty()) SecureZeroMemory(s.data(), s.size() * sizeof(s[0])); }

Entry* EntryLocked(const std::wstring& origin, const std::wstring& user) {
    for (auto& e : g_entries) if (e.origin == origin && e.user == user) return &e;
    return nullptr;
}

// One line per saved login, "E <origin and user> <password>", and per site to save none for,
// "N <origin>": the fields are separated by tabs, encrypted and in base64.
void SaveLocked() {
    if (g_incognito) return;   // it never reads the file: saving would replace it with what this window has
    std::string text = std::string(HEADER) + "\n";
    for (const auto& e : g_entries) {
        std::string who;
        if (secrets::Protect(Utf8(e.origin) + "\x1f" + Utf8(e.user), who)) text += "E\t" + secrets::Encode(who) + "\t" + secrets::Encode(e.blob) + "\n";
    }
    for (const auto& origin : g_never) {
        std::string site;
        if (secrets::Protect(Utf8(origin), site)) text += "N\t" + secrets::Encode(site) + "\n";
    }
    for (const auto& line : g_kept) text += line + "\n";
    g_file.Save(text);
}

void ReadLocked() {
    std::string data;
    if (g_file.Load(data) != files::Saved::State::Read) return;
    size_t pos = data.find('\n');
    if (pos == std::string::npos || data.compare(0, pos, HEADER) != 0) { g_file.Unrecognised(); return; }
    for (++pos; pos < data.size();) {
        size_t end = data.find('\n', pos);
        if (end == std::string::npos) end = data.size();
        const std::string line = data.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty()) continue;
        std::vector<std::string> f;
        for (size_t s = 0;;) {
            const size_t t = line.find('\t', s);
            f.push_back(line.substr(s, t == std::string::npos ? std::string::npos : t - s));
            if (t == std::string::npos) break;
            s = t + 1;
        }
        std::string blob, plain;
        const bool login = f.size() == 3 && f[0] == "E", never = f.size() == 2 && f[0] == "N";
        if (!login && !never) {
            g_file.Unrecognised();
        } else if (!secrets::Decode(f[1], blob) || !secrets::Unprotect(blob, plain)) {
            // another Windows account's, or Windows cannot get at the key now: not ours to throw away
            g_kept.push_back(line);
        } else if (login) {
            const size_t sep = plain.find('\x1f');
            Entry e;
            e.id = g_nextId++;
            e.origin = Wide(plain.substr(0, sep));
            e.user = sep == std::string::npos ? L"" : Wide(plain.substr(sep + 1));
            if (secrets::Decode(f[2], e.blob) && !e.origin.empty()) g_entries.push_back(std::move(e));
            else g_file.Unrecognised();
        } else g_never.insert(Wide(plain));
        if (g_entries.size() > MAX_ENTRIES) { g_file.Unrecognised(); break; }
    }
}

}  // namespace

void Load(const std::wstring& folder, bool incognito) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_entries.clear();
    g_never.clear();
    g_kept.clear();
    g_nextId = 1;
    g_incognito = incognito;
    g_file = files::Saved(folder + L"\\passwords.dat", 16 * 1024 * 1024);
    if (!incognito) ReadLocked();
}

std::vector<std::wstring> Users(const std::wstring& origin) {
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<std::wstring> users;
    for (const auto& e : g_entries) if (e.origin == origin) users.push_back(e.user);
    return users;
}

bool Find(const std::wstring& origin, const std::wstring& user, std::wstring& password) {
    std::lock_guard<std::mutex> lock(g_mu);
    const Entry* e = EntryLocked(origin, user);
    std::string plain;
    if (!e || !secrets::Unprotect(e->blob, plain)) return false;
    password = Wide(plain);
    Wipe(plain);
    return true;
}

bool Has(const std::wstring& origin, const std::wstring& user) {
    std::lock_guard<std::mutex> lock(g_mu);
    return EntryLocked(origin, user) != nullptr;
}

bool Same(const std::wstring& origin, const std::wstring& user, const std::wstring& password) {
    std::wstring saved;
    if (!Find(origin, user, saved)) return false;
    const bool same = saved == password;
    Wipe(saved);
    return same;
}

void Store(const std::wstring& origin, const std::wstring& user, const std::wstring& password) {
    std::string plain = Utf8(password), blob;
    const bool ok = secrets::Protect(plain, blob);
    Wipe(plain);
    if (!ok) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (Entry* e = EntryLocked(origin, user)) e->blob = blob;
    else if (g_entries.size() < MAX_ENTRIES) g_entries.push_back({ g_nextId++, origin, user, blob });
    else return;
    SaveLocked();
}

void Remove(int id) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(), [&](const Entry& e) { return e.id == id; }), g_entries.end());
    SaveLocked();
}

void Clear() {
    std::lock_guard<std::mutex> lock(g_mu);
    g_entries.clear();
    // also the logins that cannot be decrypted
    g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [](const std::string& line) { return line[0] == 'E'; }), g_kept.end());
    SaveLocked();
}

size_t Count() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_entries.size();
}

bool Never(const std::wstring& origin) {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_never.count(origin) != 0;
}

void NeverAdd(const std::wstring& origin) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_never.insert(origin);
    SaveLocked();
}

void NeverRemove(const std::wstring& origin) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_never.erase(origin);
    SaveLocked();
}

std::string ListJson() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::string o = "{\"saved\":[";
    for (size_t i = 0; i < g_entries.size(); i++) {
        if (i) o += ",";
        o += "{\"id\":" + std::to_string(g_entries[i].id) + ",\"origin\":" + JsonUtf8(g_entries[i].origin) + ",\"user\":" + JsonUtf8(g_entries[i].user) + "}";
    }
    o += "],\"never\":[";
    bool first = true;
    for (const auto& origin : g_never) {
        if (!first) o += ",";
        first = false;
        o += JsonUtf8(origin);
    }
    return o + "]}";
}

}  // namespace passwords
