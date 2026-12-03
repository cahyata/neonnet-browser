// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The userscript store: the scripts themselves, the index and their files under
// %LOCALAPPDATA%\NeonNet\userscripts\, the lock every caller goes through, and the embedded
// defaults. The rules that decide what runs where, how a file is read and what JSON goes in and
// out are in usrules.cpp, with no file, lock, resource or window.
#include "userscripts.h"
#include "usrules.h"
#include "files.h"
#include "listtext.h"
#include "resource.h"

#include <windows.h>
#include <cstdlib>
#include <mutex>

namespace userscripts {
namespace {

std::mutex g_mu;
std::wstring g_dir;
bool g_readOnly = false;
long long g_nextId = 1;
std::vector<Script> g_scripts;
files::Saved g_index;   // index.txt; blocked when it, or a script it names, cannot be read
const size_t MAX_FILE = 4 * 1024 * 1024 + 1;

std::wstring ScriptFilePath(long long id) {
    return g_dir + L"\\" + std::to_wstring(id) + L".user.js";
}

bool SaveIndexLocked() {
    if (g_readOnly || g_dir.empty()) return false;
    CreateDirectoryW(g_dir.c_str(), nullptr);
    std::string out = "NEONNET-USERSCRIPTS 1\n" + std::to_string(g_nextId) + "\n";
    for (const auto& s : g_scripts) {
        out += std::to_string(s.id) + "\t" + (s.enabled ? "1" : "0") + "\n";
    }
    return g_index.Save(out);
}

bool LoadEmbeddedScript(int resId, std::string& out) {
    out.clear();
    HMODULE hm = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)&LoadEmbeddedScript, &hm)) return false;
    HRSRC hr = FindResourceW(hm, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (!hr) return false;
    HGLOBAL hg = LoadResource(hm, hr);
    DWORD sz = hg ? SizeofResource(hm, hr) : 0;
    const void* ptr = hg ? LockResource(hg) : nullptr;
    if (!ptr || !sz) return false;
    out.assign((const char*)ptr, sz);
    return true;
}

void LoadLocked(const std::wstring& dataDir, bool readOnly) {
    g_scripts.clear();
    g_nextId = 1;
    g_readOnly = readOnly;
    g_dir = dataDir.empty() ? L"" : (dataDir + L"\\userscripts");
    g_index = files::Saved();
    if (g_dir.empty()) return;

    std::string idx;
    g_index = files::Saved(g_dir + L"\\index.txt", MAX_FILE);
    if (g_index.Load(idx) != files::Saved::State::Read) return;
    size_t pos = 0, nl = idx.find('\n');
    std::string hdr = nl == std::string::npos ? std::string() : idx.substr(0, nl);
    while (!hdr.empty() && hdr.back() == '\r') hdr.pop_back();
    if (hdr != "NEONNET-USERSCRIPTS 1") { g_index.Unrecognised(); return; }
    pos = nl + 1;

    nl = idx.find('\n', pos);
    if (nl != std::string::npos) {
        long long nxt = _atoi64(idx.substr(pos, nl - pos).c_str());
        if (nxt > 0) g_nextId = nxt;
        pos = nl + 1;
    }

    while (pos < idx.size()) {
        size_t end = idx.find('\n', pos);
        if (end == std::string::npos) end = idx.size();
        std::string line = idx.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t tab = line.find('\t');
        long long id = tab == std::string::npos ? 0 : _atoi64(line.substr(0, tab).c_str());
        if (id <= 0) { g_index.Unrecognised(); continue; }
        bool en = line.substr(tab + 1) == "1";
        std::string code;
        const files::Saved::State state = files::Saved(ScriptFilePath(id), MAX_FILE).Load(code);
        if (state != files::Saved::State::Read) {
            // saving the index now would drop the script from it
            if (state == files::Saved::State::Unreadable) g_index.Refuse();
            else g_index.Unrecognised();
            continue;
        }
        Script s = usrules::ParseMeta(code);
        s.id = id;
        s.enabled = en;
        s.code = std::move(code);
        g_scripts.push_back(std::move(s));
        if (id >= g_nextId) g_nextId = id + 1;
    }
}

}  // namespace

void Load(const std::wstring& dataDir) {
    std::lock_guard<std::mutex> lk(g_mu);
    LoadLocked(dataDir, false);
}

void LoadReadOnly(const std::wstring& dataDir) {
    std::lock_guard<std::mutex> lk(g_mu);
    LoadLocked(dataDir, true);
}

bool IsReadOnly() {
    std::lock_guard<std::mutex> lk(g_mu);
    return g_readOnly;
}

Script ParseMeta(const std::string& utf8Code) {
    return usrules::ParseMeta(utf8Code);
}

bool MatchesUrl(const Script& s, const std::wstring& url) {
    return usrules::MatchesUrl(s, url);
}

std::vector<Injected> ScriptsForUrl(const std::wstring& url, RunAt phase, const wchar_t* appVersion) {
    std::lock_guard<std::mutex> lk(g_mu);
    std::vector<Injected> out;
    for (const auto& s : g_scripts) {
        if (!s.enabled || s.runAt != phase) continue;
        if (!usrules::MatchesUrl(s, url)) continue;
        Injected inj;
        inj.id = s.id;
        inj.label = L"neonnet://userscript/" + std::to_wstring(s.id) + L"/" + listtext::Wide(usrules::SanitizeLabelUtf8(s.name)) + L".user.js";
        inj.js = usrules::WrapScript(s, appVersion);
        out.push_back(std::move(inj));
    }
    return out;
}

void Counts(size_t& totalOut, size_t& enabledOut) {
    std::lock_guard<std::mutex> lk(g_mu);
    totalOut = g_scripts.size();
    enabledOut = 0;
    for (const auto& s : g_scripts) if (s.enabled) enabledOut++;
}

std::string ListJson() {
    std::lock_guard<std::mutex> lk(g_mu);
    size_t enabled = 0;
    for (const auto& s : g_scripts) if (s.enabled) enabled++;
    std::string o = std::string("{\"incognito\":") + (g_readOnly ? "true" : "false") +
                    ",\"total\":" + std::to_string(g_scripts.size()) +
                    ",\"enabled\":" + std::to_string(enabled) + ",\"scripts\":[";
    for (size_t i = 0; i < g_scripts.size(); i++) {
        if (i) o += ",";
        o += usrules::ScriptToJson(g_scripts[i]);
    }
    o += "]}";
    return o;
}

long long SaveFromJson(const std::string& bodyUtf8, std::string& errOut) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_readOnly) { errOut = "userscripts cannot be changed in incognito mode"; return 0; }
    if (g_index.Blocked()) { errOut = "userscripts cannot be changed: one of their files could not be read. Restart NeonNet."; return 0; }
    long long reqId = 0;
    bool hasEn = false, en = true, hasCode = false;
    std::string code;
    if (!usrules::ParseSavePayload(bodyUtf8, reqId, hasEn, en, hasCode, code)) {
        errOut = "invalid json payload";
        return 0;
    }
    if (!hasCode || code.empty()) {
        errOut = "script code cannot be empty";
        return 0;
    }
    if (code.size() > 2 * 1024 * 1024) {
        errOut = "script exceeds 2 MB limit";
        return 0;
    }
    Script parsed = usrules::ParseMeta(code);
    parsed.code = std::move(code);

    CreateDirectoryW(g_dir.c_str(), nullptr);

    if (reqId > 0) {
        for (auto& existing : g_scripts) {
            if (existing.id == reqId) {
                parsed.id = reqId;
                parsed.enabled = hasEn ? en : existing.enabled;
                if (!files::Write(ScriptFilePath(parsed.id), parsed.code)) {
                    errOut = "could not write script file";
                    return 0;
                }
                existing = std::move(parsed);
                if (!SaveIndexLocked()) { errOut = "could not save index"; return 0; }
                return reqId;
            }
        }
        errOut = "script not found";
        return 0;
    }

    // a script file the index does not name (the index was damaged) is not written over
    while (GetFileAttributesW(ScriptFilePath(g_nextId).c_str()) != INVALID_FILE_ATTRIBUTES) g_nextId++;
    parsed.id = g_nextId++;
    parsed.enabled = hasEn ? en : true;
    if (!files::Write(ScriptFilePath(parsed.id), parsed.code)) {
        errOut = "could not write script file";
        return 0;
    }
    long long newId = parsed.id;
    g_scripts.push_back(std::move(parsed));
    if (!SaveIndexLocked()) {
        g_scripts.pop_back();
        DeleteFileW(ScriptFilePath(newId).c_str());
        errOut = "could not save index";
        return 0;
    }
    return newId;
}

bool SetEnabled(long long id, bool enabled) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_readOnly || g_index.Blocked() || id <= 0) return false;
    for (auto& s : g_scripts) {
        if (s.id == id) {
            if (s.enabled == enabled) return true;
            s.enabled = enabled;
            return SaveIndexLocked();
        }
    }
    return false;
}

bool Delete(long long id) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_readOnly || g_index.Blocked() || id <= 0) return false;
    for (size_t i = 0; i < g_scripts.size(); i++) {
        if (g_scripts[i].id == id) {
            g_scripts.erase(g_scripts.begin() + i);
            DeleteFileW(ScriptFilePath(id).c_str());
            return SaveIndexLocked();
        }
    }
    return false;
}

}  // namespace userscripts
