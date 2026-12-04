// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "proxies.h"
#include "files.h"
#include "json.h"
#include "jsonval.h"
#include "secrets.h"
#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <mutex>

namespace proxies {
namespace {

struct Entry { Profile profile; std::string blob; };   // blob: the password, encrypted; empty: none

const char HEADER[] = "NEONNET-PROXIES 1";
const size_t MAX_ENTRIES = 64;

std::mutex g_mu;
std::vector<Entry> g_entries;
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

std::vector<std::string> Split(const std::string& s, char separator) {
    std::vector<std::string> parts;
    for (size_t start = 0;;) {
        const size_t end = s.find(separator, start);
        parts.push_back(s.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) return parts;
        start = end + 1;
    }
}

bool SchemeOk(const std::wstring& s) { return s == L"socks5" || s == L"https" || s == L"http"; }

bool FieldOk(const std::wstring& s, size_t maxLength) {
    if (s.size() > maxLength) return false;
    for (wchar_t c : s) if (c < 0x20 || c == 0x7f) return false;
    return true;
}

bool HostOk(const std::wstring& h) {
    if (h.empty() || h.size() > 253) return false;
    for (wchar_t c : h)
        if (c <= 0x20 || c == 0x7f || c == L'/' || c == L'\\' || c == L'@' || c == L'?' || c == L'#') return false;
    return true;
}

std::wstring Trimmed(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return {};
    return s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
}

// A host as it can be compared: lower case, an IPv6 address without its brackets.
std::wstring BareHost(std::wstring h) {
    if (h.size() > 2 && h.front() == L'[' && h.back() == L']') h = h.substr(1, h.size() - 2);
    for (auto& c : h) c = (wchar_t)towlower(c);
    return h;
}

Entry* EntryLocked(int id) {
    for (auto& e : g_entries) if (e.profile.id == id) return &e;
    return nullptr;
}

// One line per profile, "P <id> <settings> <password>": separated by tabs; the settings (themselves
// separated by 0x1f) and the password are encrypted and in base64.
void SaveLocked() {
    if (g_incognito) return;
    std::string text = std::string(HEADER) + "\n";
    for (const auto& e : g_entries) {
        const Profile& p = e.profile;
        const std::string meta = Utf8(p.name) + "\x1f" + Utf8(p.scheme) + "\x1f" + Utf8(p.host) + "\x1f" +
                                 std::to_string(p.port) + "\x1f" + Utf8(p.user) + "\x1f" + Utf8(p.bypass);
        std::string blob;
        if (secrets::Protect(meta, blob)) text += "P\t" + std::to_string(p.id) + "\t" + secrets::Encode(blob) + "\t" + secrets::Encode(e.blob) + "\n";
    }
    for (const auto& line : g_kept) text += line + "\n";
    g_file.Save(text);
}

void ReadLocked(const std::string& data) {
    size_t pos = data.find('\n');
    if (pos == std::string::npos || data.compare(0, pos, HEADER) != 0) { g_file.Unrecognised(); return; }
    for (++pos; pos < data.size();) {
        size_t end = data.find('\n', pos);
        if (end == std::string::npos) end = data.size();
        const std::string line = data.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty()) continue;
        const std::vector<std::string> f = Split(line, '\t');
        const bool profile = f.size() == 4 && f[0] == "P";
        std::string blob, meta;
        if (profile && (!secrets::Decode(f[2], blob) || !secrets::Unprotect(blob, meta))) {
            g_kept.push_back(line);
            g_nextId = std::max(g_nextId, atoi(f[1].c_str()) + 1);   // its number stays taken
            continue;
        }
        const std::vector<std::string> m = Split(meta, '\x1f');
        Entry e;
        Profile& p = e.profile;
        if (profile && m.size() == 6) {
            p.id = std::max(1, atoi(f[1].c_str()));
            p.name = Wide(m[0]); p.scheme = Wide(m[1]); p.host = Wide(m[2]);
            p.port = atoi(m[3].c_str()); p.user = Wide(m[4]); p.bypass = Wide(m[5]);
            secrets::Decode(f[3], e.blob);
            p.hasPassword = !e.blob.empty();
        }
        if (!profile || m.size() != 6 || p.name.empty() || !SchemeOk(p.scheme) || !HostOk(p.host) || p.port < 1 || p.port > 65535) {
            g_file.Unrecognised();
            continue;
        }
        g_nextId = std::max(g_nextId, p.id + 1);
        g_entries.push_back(std::move(e));
        if (g_entries.size() >= MAX_ENTRIES) {
            if (pos < data.size()) g_file.Unrecognised();
            break;
        }
    }
}

}  // namespace

bool Load(const std::wstring& folder, bool incognito) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_entries.clear();
    g_kept.clear();
    g_nextId = 1;
    g_incognito = incognito;
    g_file = files::Saved(folder + L"\\proxies.dat", 4 * 1024 * 1024);
    std::string data;
    const files::Saved::State state = g_file.Load(data);
    if (state == files::Saved::State::Missing) { SaveLocked(); return false; }
    if (state == files::Saved::State::Read) ReadLocked(data);
    return true;
}

std::vector<Profile> List() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Profile> all;
    for (const auto& e : g_entries) all.push_back(e.profile);
    return all;
}

bool Empty() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_entries.empty();
}

bool Find(int id, Profile& profile) {
    std::lock_guard<std::mutex> lock(g_mu);
    const Entry* e = EntryLocked(id);
    if (e) profile = e->profile;
    return e != nullptr;
}

bool IsServer(const Profile& profile, const std::wstring& host, int port) {
    return BareHost(host) == BareHost(profile.host) && (port <= 0 || port == profile.port);
}

bool Password(int id, std::wstring& password) {
    std::lock_guard<std::mutex> lock(g_mu);
    const Entry* e = EntryLocked(id);
    std::string plain;
    if (!e || e->blob.empty() || !secrets::Unprotect(e->blob, plain)) return false;
    password = Wide(plain);
    if (!plain.empty()) SecureZeroMemory(plain.data(), plain.size());
    return true;
}

// The settings page's profile: one to change (by its "id") or to add. Every key it leaves out is
// empty, and "port" is 0 unless it is an integer, as CefDictionaryValue::GetInt() said.
bool DecodeProfile(const std::string& body, Profile& wanted, std::wstring& password, bool& keepPassword,
                   std::string& error) {
    jsonval::Value v;
    if (!jsonval::Parse(body, v) || v.type != jsonval::Type::Dict) { error = "Invalid JSON payload."; return false; }
    wanted.id = v.Has("id") ? v.Int("id") : 0;
    wanted.name = v.WStr("name");
    wanted.scheme = v.WStr("scheme");
    wanted.host = v.WStr("host");
    wanted.port = v.Int("port");
    wanted.user = v.WStr("user");
    wanted.bypass = v.WStr("bypass");
    password = v.WStr("pass");
    keepPassword = v.Has("keepPass") && v.Bool("keepPass");
    return true;
}

bool Save(Profile p, const std::wstring& password, bool keepPassword, std::string& error, int& savedId) {
    p.name = Trimmed(p.name);
    p.host = Trimmed(p.host);
    p.user = Trimmed(p.user);
    p.bypass = Trimmed(p.bypass);
    for (auto& c : p.scheme) c = (wchar_t)towlower(c);
    if (p.name.empty() || !FieldOk(p.name, 40)) { error = "Profile name must be 1-40 characters."; return false; }
    if (!SchemeOk(p.scheme)) { error = "Protocol must be SOCKS5, HTTPS, or HTTP."; return false; }
    if (!HostOk(p.host)) { error = "Enter a valid proxy hostname or IP address."; return false; }
    if (p.port < 1 || p.port > 65535) { error = "Port must be between 1 and 65535."; return false; }
    if (!FieldOk(p.user, 128) || !FieldOk(p.bypass, 500)) { error = "Invalid username or bypass list."; return false; }
    if (p.bypass.find_first_of(L"\"'") != std::wstring::npos) { error = "Quotes are not allowed in bypass list."; return false; }

    std::string blob;
    if (!password.empty()) {
        std::string plain = Utf8(password);
        const bool ok = secrets::Protect(plain, blob);
        SecureZeroMemory(plain.data(), plain.size());
        if (!ok) { error = "Failed to encrypt password."; return false; }
    }
    std::lock_guard<std::mutex> lock(g_mu);
    Entry* e = p.id > 0 ? EntryLocked(p.id) : nullptr;
    if (e) {
        if (password.empty() && keepPassword) blob = e->blob;
    } else {
        if (g_entries.size() >= MAX_ENTRIES) { error = "Maximum 64 proxy profiles reached."; return false; }
        p.id = g_nextId++;
        e = &g_entries.emplace_back();
    }
    p.hasPassword = !blob.empty();
    savedId = p.id;
    *e = { std::move(p), std::move(blob) };
    SaveLocked();
    return true;
}

bool Remove(int id) {
    std::lock_guard<std::mutex> lock(g_mu);
    const size_t before = g_entries.size();
    g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(), [&](const Entry& e) { return e.profile.id == id; }), g_entries.end());
    if (g_entries.size() == before) return false;
    SaveLocked();
    return true;
}

namespace {

// The fields both arrays start with, left open for the rest.
std::string CommonJson(const Profile& p) {
    return "{\"id\":" + std::to_string(p.id) + ",\"name\":" + JsonUtf8(p.name) + ",\"scheme\":" + JsonUtf8(p.scheme) +
           ",\"host\":" + JsonUtf8(p.host) + ",\"port\":" + std::to_string(p.port);
}

const char* Bool(bool v) { return v ? "true" : "false"; }

}  // namespace

std::string SettingsJson() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::string o = "[";
    for (const auto& e : g_entries) {
        const Profile& p = e.profile;
        if (o.size() > 1) o += ",";
        o += CommonJson(p) + ",\"user\":" + JsonUtf8(p.user) + ",\"hasPass\":" + Bool(p.hasPassword) + ",\"bypass\":" + JsonUtf8(p.bypass) + "}";
    }
    return o + "]";
}

std::string ToolbarJson() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::string o = "[";
    for (const auto& e : g_entries) {
        const Profile& p = e.profile;
        if (o.size() > 1) o += ",";
        o += CommonJson(p) + ",\"hasAuth\":" + Bool(!p.user.empty() || p.hasPassword) + "}";
    }
    return o + "]";
}

}  // namespace proxies
