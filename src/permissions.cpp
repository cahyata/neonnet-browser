// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "permissions.h"
#include "files.h"
#include "json.h"
#include "sites.h"
#include <windows.h>
#include <cstdlib>
#include <map>
#include <mutex>

namespace permissions {
namespace {

constexpr Info INFO[] = {
    { Kind::Location,          L"location",           L"Location",                 L"know your location",                               true },
    { Kind::Camera,            L"camera",             L"Camera",                   L"use your camera",                                  true },
    { Kind::Microphone,        L"microphone",         L"Microphone",               L"use your microphone",                              true },
    { Kind::Notifications,     L"notifications",      L"Notifications",            L"show notifications",                               true },
    { Kind::Clipboard,         L"clipboard",          L"Clipboard",                L"see what you copy to the clipboard",               true },
    { Kind::Popups,            L"popups",             L"Pop-ups & redirects",      L"open pop-up windows or redirect tabs",             true },
    { Kind::Javascript,        L"javascript",         L"JavaScript",               L"run JavaScript on this site",                      true },
    { Kind::Sensors,           L"sensors",            L"Motion sensors",           L"use your motion sensors",                          true },
    { Kind::Screen,            L"screen",             L"Screen sharing",           L"see and record your screen",                       false },
    { Kind::CameraControl,     L"camera-control",     L"Camera movement and zoom", L"move and zoom your camera",                        false },
    { Kind::Midi,              L"midi",               L"MIDI devices",             L"use your MIDI devices",                            false },
    { Kind::KeyboardLock,      L"keyboard-lock",      L"Keyboard lock",            L"take over your keyboard",                          false },
    { Kind::PointerLock,       L"pointer-lock",       L"Mouse pointer lock",       L"hide and capture your mouse pointer",              false },
    { Kind::MultipleDownloads, L"multiple-downloads", L"Several downloads",        L"download several files",                           false },
    { Kind::LocalFonts,        L"local-fonts",        L"Installed fonts",          L"see the fonts installed on this computer",         false },
    { Kind::IdleDetection,     L"idle-detection",     L"Idle detection",           L"know when you are idle",                           false },
    { Kind::WindowManagement,  L"window-management",  L"Window management",        L"manage windows on all your screens",               false },
    { Kind::FileSystem,        L"file-system",        L"File editing",             L"edit files on this computer",                      false },
    { Kind::EmbeddedStorage,   L"embedded-storage",   L"Cookies when embedded",    L"use its cookies and site data while embedded in another site", false },
    { Kind::ProtectedMedia,    L"protected-media",    L"Protected content",        L"identify this device for protected content",       false },
    { Kind::ProtocolHandler,   L"protocol-handler",   L"Link handling",            L"open links of its own kind",                       false },
    { Kind::LocalNetwork,      L"local-network",      L"Local network",            L"reach devices on your network",                    false },
    { Kind::Other,             L"other",              L"Other device features",    L"use another feature of this device",               false },
};
constexpr bool InfoMatchesKinds() {
    for (int i = 0; i < (int)Kind::Count; i++) if ((int)INFO[i].kind != i) return false;
    return true;
}
static_assert(sizeof(INFO) / sizeof(INFO[0]) == (size_t)Kind::Count, "one row per permission");
static_assert(InfoMatchesKinds(), "rows are in the order of Kind");

const char HEADER[] = "NEONNET-SITEPERMS 1";

std::mutex g_mu;   // the IO thread lists them for neonnet://permissions
std::map<std::wstring, std::map<std::wstring, int>> g_sites;   // origin -> key -> ALLOW or BLOCK
files::Saved g_file;
bool g_incognito = false;
Listener g_onChange;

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

std::string EntryJson(const Info& info, int value) {
    return "{\"k\":" + JsonUtf8(info.key) + ",\"l\":" + JsonUtf8(info.label) + ",\"v\":" + std::to_string(value) + "}";
}

void SaveLocked() {
    if (g_incognito) return;
    if (g_sites.empty()) { g_file.Remove(); return; }
    std::string text = std::string(HEADER) + "\n";
    for (const auto& site : g_sites) {
        if (!ValidOrigin(site.first)) continue;   // it would not be read back (a file:// page, say)
        for (const auto& e : site.second) text += Utf8(site.first) + "\t" + Utf8(e.first) + "\t" + std::to_string(e.second) + "\n";
    }
    g_file.Save(text);
}

void ReadLocked() {
    std::string data;
    if (g_file.Load(data) != files::Saved::State::Read) return;
    size_t pos = data.find('\n');
    if (pos == std::string::npos || data.compare(0, pos, HEADER) != 0) { g_file.Unrecognised(); return; }
    size_t count = 0;
    for (++pos; pos < data.size() && count < 20000;) {
        size_t end = data.find('\n', pos);
        if (end == std::string::npos) end = data.size();
        const std::string line = data.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty()) continue;
        const size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) { g_file.Unrecognised(); continue; }
        const std::wstring origin = Wide(line.substr(0, t1)), key = Wide(line.substr(t1 + 1, t2 - t1 - 1));
        const int value = atoi(line.c_str() + t2 + 1);
        if ((value != ALLOW && value != BLOCK) || !ValidOrigin(origin) || !Find(key)) { g_file.Unrecognised(); continue; }
        g_sites[origin][key] = value;
        count++;
    }
    if (pos < data.size()) g_file.Unrecognised();
}

void Tell(const std::wstring& origin, const std::wstring& key, int answer) {
    if (g_onChange) g_onChange(origin, key, answer);
}

}  // namespace

const Info& About(Kind kind) { return INFO[(int)kind]; }

const Info* Find(const std::wstring& key) {
    for (const Info& info : INFO) if (key == info.key) return &info;
    return nullptr;
}

bool ValidOrigin(const std::wstring& o) {
    if (o.size() < 9 || o.size() > 300) return false;
    if (o.rfind(L"https://", 0) != 0 && o.rfind(L"http://", 0) != 0) return false;
    for (wchar_t c : o) if (c < 0x21) return false;
    return sites::OriginOf(o) == o;
}

void Load(const std::wstring& folder, bool incognito, Listener onChange) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_sites.clear();
    g_incognito = incognito;
    g_onChange = std::move(onChange);
    g_file = files::Saved(folder + L"\\sitepermissions.txt", 4 * 1024 * 1024);
    if (!incognito) ReadLocked();
}

int Get(const std::wstring& origin, const std::wstring& key) {
    std::lock_guard<std::mutex> lock(g_mu);
    const auto site = g_sites.find(origin);
    if (site == g_sites.end()) return ASK;
    const auto e = site->second.find(key);
    return e == site->second.end() ? ASK : e->second;
}

void Set(const std::wstring& origin, const std::wstring& key, int answer) {
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (answer == ASK) {
            const auto site = g_sites.find(origin);
            if (site != g_sites.end()) {
                site->second.erase(key);
                if (site->second.empty()) g_sites.erase(site);
            }
        } else if (g_sites.size() < 5000 || g_sites.count(origin)) g_sites[origin][key] = answer;
        SaveLocked();
    }
    Tell(origin, key, answer);
}

void Reset(const std::wstring& origin) {
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_sites.erase(origin);
        SaveLocked();
    }
    Tell(origin, L"", ASK);
}

void Clear() {
    std::vector<std::wstring> origins;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        for (const auto& site : g_sites) origins.push_back(site.first);
        g_sites.clear();
        SaveLocked();
    }
    for (const auto& origin : origins) Tell(origin, L"", ASK);
}

std::vector<Answer> All() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::vector<Answer> all;
    for (const auto& site : g_sites)
        for (const auto& e : site.second) all.push_back({ site.first, e.first, e.second });
    return all;
}

std::string ListJson() {
    std::lock_guard<std::mutex> lock(g_mu);
    std::string o = "{\"sites\":[";
    bool firstSite = true;
    for (const auto& site : g_sites) {
        if (!firstSite) o += ",";
        firstSite = false;
        o += "{\"origin\":" + JsonUtf8(site.first) + ",\"perms\":[";
        bool first = true;
        for (const Info& info : INFO) {
            const auto e = site.second.find(info.key);
            if (e == site.second.end()) continue;
            if (!first) o += ",";
            first = false;
            o += EntryJson(info, e->second);
        }
        o += "]}";
    }
    return o + "]}";
}

std::string SiteJson(const std::wstring& origin) {
    std::lock_guard<std::mutex> lock(g_mu);
    const auto site = g_sites.find(origin);
    std::string o = "[";
    for (const Info& info : INFO) {
        int value = ASK;
        if (site != g_sites.end()) {
            const auto e = site->second.find(info.key);
            if (e != site->second.end()) value = e->second;
        }
        if (!info.common && value == ASK) continue;
        if (o.size() > 1) o += ",";
        o += EntryJson(info, value);
    }
    return o + "]";
}

}  // namespace permissions
