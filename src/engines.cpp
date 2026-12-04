// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "engines.h"
#include "files.h"
#include "json.h"
#include "jsonval.h"
#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <mutex>
#include <vector>

namespace engines {
namespace {

struct BuiltIn { const wchar_t* id; const wchar_t* name; const wchar_t* url; };
const BuiltIn BUILT_IN[] = {   // the first is the one chosen until the user chooses
    { L"google",     L"Google",     L"https://www.google.com/search?q=" },
    { L"duckduckgo", L"DuckDuckGo", L"https://duckduckgo.com/?q=" },
    { L"bing",       L"Bing",       L"https://www.bing.com/search?q=" },
    { L"brave",      L"Brave",      L"https://search.brave.com/search?q=" },
    { L"ecosia",     L"Ecosia",     L"https://www.ecosia.org/search?q=" },
};

const wchar_t* const CHOSEN = L"SearchEngine";
const char HEADER[] = "NEONNET-ENGINES 1";
const size_t MAX_CUSTOM = 32;

std::mutex g_mu;
std::vector<Engine> g_custom;
int g_next = 1;   // the number of the next custom engine's id
std::wstring g_chosen;
files::Saved g_file;
settings::Storage* g_storage = nullptr;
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

bool HasControl(const std::wstring& s) {
    for (wchar_t c : s) if (c < 0x20 || c == 0x7f) return true;
    return false;
}

bool UrlOk(const std::wstring& u) {
    if (u.empty() || u.size() > 500 || HasControl(u)) return false;
    std::wstring low = u;
    for (auto& c : low) c = (wchar_t)towlower(c);
    return low.rfind(L"https://", 0) == 0 || low.rfind(L"http://", 0) == 0;
}

bool NameOk(const std::wstring& s) { return !s.empty() && s.size() <= 40 && !HasControl(s); }

void Trim(std::wstring& s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
}

Engine* CustomLocked(const std::wstring& id) {
    for (auto& e : g_custom) if (e.id == id) return &e;
    return nullptr;
}

bool ExistsLocked(const std::wstring& id) {
    for (const auto& e : BUILT_IN) if (id == e.id) return true;
    return CustomLocked(id) != nullptr;
}

void SaveLocked() {
    if (g_incognito) return;
    std::string out = std::string(HEADER) + "\n";
    for (const auto& e : g_custom) out += Utf8(e.id) + "\t" + Utf8(e.name) + "\t" + Utf8(e.url) + "\n";
    g_file.Save(out);
}

void ChooseLocked(const std::wstring& id) {
    g_chosen = id;
    if (!g_incognito && g_storage) g_storage->WriteText(CHOSEN, id);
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
        const size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        Engine e;
        if (t2 != std::string::npos) e = { Wide(line.substr(0, t1)), Wide(line.substr(t1 + 1, t2 - t1 - 1)), Wide(line.substr(t2 + 1)) };
        if (e.id.rfind(L"c", 0) != 0 || !NameOk(e.name) || !UrlOk(e.url)) { g_file.Unrecognised(); continue; }
        g_next = std::max(g_next, _wtoi(e.id.c_str() + 1) + 1);
        g_custom.push_back(std::move(e));
        if (g_custom.size() >= MAX_CUSTOM) {
            if (pos < data.size()) g_file.Unrecognised();
            break;
        }
    }
}

}  // namespace

void Load(const std::wstring& folder, settings::Storage& storage, bool incognito) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_custom.clear();
    g_next = 1;
    g_storage = &storage;
    g_incognito = incognito;
    g_file = files::Saved(folder + L"\\engines.dat", 256 * 1024);
    ReadLocked();
    std::wstring chosen;
    g_chosen = storage.ReadText(CHOSEN, chosen) && ExistsLocked(chosen) ? chosen : BUILT_IN[0].id;
}

Engine Current() {
    std::lock_guard<std::mutex> lock(g_mu);
    for (const auto& e : BUILT_IN) if (g_chosen == e.id) return { e.id, e.name, e.url };
    if (const Engine* e = CustomLocked(g_chosen)) return *e;
    return { BUILT_IN[0].id, BUILT_IN[0].name, BUILT_IN[0].url };
}

std::wstring SearchUrl(const std::wstring& encodedQuery) {
    std::wstring url = Current().url;
    for (const std::wstring mark : { L"%s", L"{query}" }) {
        size_t p = url.find(mark);
        if (p == std::wstring::npos) continue;
        for (; p != std::wstring::npos; p = url.find(mark, p + encodedQuery.size())) url.replace(p, mark.size(), encodedQuery);
        return url;
    }
    return url + encodedQuery;
}

std::string Json(bool withUrl) {
    std::lock_guard<std::mutex> lock(g_mu);
    std::string o = "[";
    auto add = [&](const std::wstring& id, const std::wstring& name, const std::wstring& url, bool custom) {
        if (o.size() > 1) o += ",";
        o += "{\"id\":" + JsonUtf8(id) + ",\"name\":" + JsonUtf8(name) + ",\"custom\":" + (custom ? "true" : "false");
        if (withUrl) o += ",\"url\":" + JsonUtf8(url);
        o += "}";
    };
    for (const auto& e : BUILT_IN) add(e.id, e.name, e.url, false);
    for (const auto& e : g_custom) add(e.id, e.name, e.url, true);
    return o + "]";
}

bool Exists(const std::wstring& id) {
    std::lock_guard<std::mutex> lock(g_mu);
    return ExistsLocked(id);
}

bool Select(const std::wstring& id) {
    std::lock_guard<std::mutex> lock(g_mu);
    if (!ExistsLocked(id)) return false;
    ChooseLocked(id);
    return true;
}

bool Save(const std::wstring& id, std::wstring name, std::wstring url, std::string& error, std::wstring& savedId) {
    Trim(name);
    Trim(url);
    if (!NameOk(name)) { error = "Engine name must be 1-40 characters."; return false; }
    if (!UrlOk(url)) { error = "URL must start with https:// or http:// (use %s for query)."; return false; }

    std::lock_guard<std::mutex> lock(g_mu);
    if (Engine* e = CustomLocked(id)) {
        e->name = name;
        e->url = url;
        savedId = id;
        SaveLocked();
        return true;
    }
    if (g_custom.size() >= MAX_CUSTOM) { error = "Maximum 32 custom search engines reached."; return false; }
    savedId = L"c" + std::to_wstring(g_next++);
    g_custom.push_back({ savedId, name, url });
    SaveLocked();
    ChooseLocked(savedId);
    return true;
}

// The settings page's {"id":"","name":"","url":""}: an engine to add or to change.
bool SaveFromJson(const std::string& body, std::string& error, std::wstring& savedId) {
    jsonval::Value v;
    if (!jsonval::Parse(body, v) || v.type != jsonval::Type::Dict) { error = "Invalid JSON payload."; return false; }
    return Save(v.WStr("id"), v.WStr("name"), v.WStr("url"), error, savedId);
}

bool Remove(const std::wstring& id) {
    std::lock_guard<std::mutex> lock(g_mu);
    const size_t before = g_custom.size();
    g_custom.erase(std::remove_if(g_custom.begin(), g_custom.end(), [&](const Engine& e) { return e.id == id; }), g_custom.end());
    if (g_custom.size() == before) return false;
    if (g_chosen == id) ChooseLocked(BUILT_IN[0].id);
    SaveLocked();
    return true;
}

}  // namespace engines
