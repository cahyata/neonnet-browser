// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "session.h"
#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <utility>

namespace session {
namespace {

constexpr char WORKSPACES_HEADER[] = "NEONNET-WORKSPACES 1";
constexpr char SESSION_HEADER[] = "NEONNET-SESSION 1";
constexpr size_t WS_NAME_MAX = 24;   // UTF-16 units of a workspace's name, icon and colour
constexpr size_t WS_ICON_MAX = 4;
constexpr size_t WS_COLOR_MAX = 16;
constexpr size_t TITLE_MAX = 200;    // characters of a saved tab's title, when written
constexpr size_t URL_MAX = 8000;     // characters of a saved address
constexpr size_t TABS_MAX = 200;     // saved tabs, written or read

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// The number at the start of `s`, as the files have always been read (atoi: 0 when there is none).
int ToInt(const std::string& s) { return atoi(s.c_str()); }

// Cuts `s` to at most `maxLen` UTF-16 units without ending on a high surrogate.
void CutUtf16(std::wstring& s, size_t maxLen) {
    if (s.size() <= maxLen) return;
    s.resize(maxLen);
    if (!s.empty() && s.back() >= 0xD800 && s.back() <= 0xDBFF) s.pop_back();
}

// Control characters and tabs become spaces, spaces at both ends go, and the text is cut to `maxLen`.
std::wstring CleanField(std::wstring s, size_t maxLen) {
    for (auto& c : s) if (c < 0x20 || c == L'\t') c = L' ';
    while (!s.empty() && s.front() == L' ') s.erase(s.begin());
    while (!s.empty() && s.back() == L' ') s.pop_back();
    CutUtf16(s, maxLen);
    return s;
}

// The addresses session.txt keeps: http, https and file:/// addresses, without control characters and at most URL_MAX long.
bool UrlOk(const std::wstring& u) {
    if (u.empty() || u.size() > URL_MAX) return false;
    for (wchar_t c : u) if (c < 0x20) return false;
    return u.rfind(L"http://", 0) == 0 || u.rfind(L"https://", 0) == 0 || u.rfind(L"file:///", 0) == 0;
}

}  // namespace

Look CleanLook(std::wstring name, std::wstring icon, std::wstring color) {
    Look l;
    l.name = CleanField(std::move(name), WS_NAME_MAX);
    l.icon = CleanField(std::move(icon), WS_ICON_MAX);
    l.color = CleanField(std::move(color), WS_COLOR_MAX);
    if (!l.color.empty() && l.color[0] != L'#') l.color.clear();
    return l;
}

std::string WorkspacesText(const WorkspaceList& ws) {
    std::string out = std::string(WORKSPACES_HEADER) + "\n" + std::to_string(ws.active) + "\t" + std::to_string(ws.next) + "\n";
    for (const tabs::Workspace& w : ws.list) {
        out += std::to_string(w.id) + "\t" + Utf8(w.icon) + "\t" + Utf8(w.color) + "\t" + Utf8(w.name) + "\n";
    }
    return out;
}

WorkspacesRead ReadWorkspaces(const std::string& data) {
    WorkspacesRead r;
    std::vector<tabs::Workspace>& list = r.ws.list;
    auto listed = [&](int id) { for (const auto& w : list) if (w.id == id) return true; return false; };
    const tabs::Workspace defaults;   // the look a workspace has when the file gives none
    bool understood = false;
    size_t pos = data.find('\n');
    if (pos != std::string::npos && data.compare(0, pos, WORKSPACES_HEADER) == 0) {
        r.header = true;
        size_t nl2 = data.find('\n', ++pos);
        if (nl2 != std::string::npos) {
            std::string hdr = data.substr(pos, nl2 - pos);
            if (!hdr.empty() && hdr.back() == '\r') hdr.pop_back();
            const size_t tb = hdr.find('\t');
            auto digits = [](std::string_view s) {
                return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
            };
            if (tb != std::string::npos && digits(std::string_view(hdr).substr(0, tb)) &&
                digits(std::string_view(hdr).substr(tb + 1))) {
                const int aw = ToInt(hdr.substr(0, tb));
                const int nw = ToInt(hdr.substr(tb + 1));
                if (aw > 0) r.ws.active = aw;
                if (nw > 1) r.ws.next = nw;
                understood = true;
                pos = nl2 + 1;
            }
        }
        for (; pos < data.size() && list.size() < tabs::MAX_WORKSPACES;) {
            size_t e = data.find('\n', pos);
            if (e == std::string::npos) e = data.size();
            std::string line = data.substr(pos, e - pos);
            pos = e + 1;
            while (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            const size_t t1 = line.find('\t');
            const size_t t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
            const size_t t3 = t2 == std::string::npos ? t2 : line.find('\t', t2 + 1);
            if (t3 == std::string::npos) { understood = false; continue; }
            tabs::Workspace w;
            w.id = ToInt(line.substr(0, t1));
            Look look = CleanLook(Wide(line.substr(t3 + 1)), Wide(line.substr(t1 + 1, t2 - t1 - 1)), Wide(line.substr(t2 + 1, t3 - t2 - 1)));
            if (w.id <= 0 || look.name.empty() || listed(w.id)) { understood = false; continue; }
            w.name = look.name;
            w.icon = look.icon.empty() ? defaults.icon : look.icon;
            w.color = look.color.empty() ? defaults.color : look.color;
            list.push_back(std::move(w));
        }
        if (pos < data.size()) understood = false;   // more than there is room for
    }
    r.understood = understood;
    return r;
}

std::string SessionText(const std::vector<SavedTab>& tabs) {
    struct Item {
        std::string line;
        bool pinned = false;
        bool active = false;
        bool keep = false;
    };
    std::vector<Item> items;
    items.reserve(tabs.size());
    for (const SavedTab& t : tabs) {
        if (!UrlOk(t.url)) continue;
        std::wstring title = t.title;
        for (auto& c : title) if (c < 0x20) c = L' ';
        CutUtf16(title, TITLE_MAX);
        std::string flags;
        if (t.pinned) flags += 'P';
        if (t.active) flags += 'A';
        if (t.workspace > 1) flags += "W" + std::to_string(t.workspace);
        if (flags.empty()) flags = "-";
        Item it;
        it.line = flags + "\t" + Utf8(title) + "\t" + Utf8(t.url) + "\n";
        it.pinned = t.pinned;
        it.active = t.active;
        items.push_back(std::move(it));
    }

    size_t total = std::string_view(SESSION_HEADER).size() + 1;
    size_t kept = 0;
    auto pick = [&](auto pred) {
        for (Item& it : items) {
            if (it.keep || !pred(it)) continue;
            if (kept >= TABS_MAX || total + it.line.size() >= SESSION_FILE_LIMIT) continue;
            it.keep = true;
            kept++;
            total += it.line.size();
        }
    };
    pick([](const Item& it) { return it.active; });
    pick([](const Item& it) { return it.pinned; });
    pick([](const Item&) { return true; });

    std::string o;
    o.reserve(total);
    o = std::string(SESSION_HEADER) + "\n";
    for (const Item& it : items) {
        if (it.keep) o += it.line;
    }
    return o;
}

SessionRead ReadSession(const std::string& data) {
    SessionRead r;
    size_t pos = data.find('\n');
    if (pos == std::string::npos || data.compare(0, pos, SESSION_HEADER) != 0) {
        r.understood = false;
        return r;
    }
    r.header = true;
    bool understood = true;
    for (++pos; pos < data.size() && r.tabs.size() < TABS_MAX;) {
        size_t e = data.find('\n', pos);
        if (e == std::string::npos) e = data.size();
        const std::string line = data.substr(pos, e - pos);
        pos = e + 1;
        if (line.empty()) continue;
        const size_t t1 = line.find('\t');
        const size_t t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) { understood = false; continue; }
        SavedTab s;
        const std::string flags = line.substr(0, t1);
        s.pinned = flags.find('P') != std::string::npos;
        s.active = flags.find('A') != std::string::npos;
        const size_t wp = flags.find('W');
        if (wp != std::string::npos) {
            const int wv = ToInt(flags.substr(wp + 1));
            if (wv > 0) s.workspace = wv;
        }
        s.title = Wide(line.substr(t1 + 1, t2 - t1 - 1));
        s.url = Wide(line.substr(t2 + 1));
        if (UrlOk(s.url)) r.tabs.push_back(std::move(s));
        else understood = false;
    }
    if (pos < data.size()) understood = false;   // more than there is room for
    r.understood = understood;
    return r;
}

StartPlan PlanStart(const WorkspaceList& ws, const std::vector<SavedTab>& saved, bool restoreAll, bool startGiven,
                    std::wstring_view newTabAddress) {
    std::vector<SavedTab> kept = saved;
    // A lone new tab page that is not pinned is not worth bringing back: the home page is better.
    if (restoreAll && kept.size() == 1 && !kept[0].pinned && std::wstring_view(kept[0].url).starts_with(newTabAddress)) kept.clear();
    // Without the setting only the pinned tabs come back.
    if (!restoreAll) kept.erase(std::remove_if(kept.begin(), kept.end(), [](const SavedTab& t) { return !t.pinned; }), kept.end());

    // Where they go is the tabs module's rule: a strip with the same workspaces takes them in order.
    tabs::Strip strip;
    strip.SetWorkspaces(ws.list, ws.active, ws.next);
    int active = -1;
    for (size_t i = 0; i < kept.size(); i++) {
        strip.Restore(std::make_unique<tabs::Entry>(), kept[i].workspace, kept[i].pinned);
        if (kept[i].active) active = (int)i;   // the last one flagged
    }

    StartPlan p;
    p.openNew = kept.empty() || !restoreAll || startGiven || strip.In(strip.ActiveWorkspace()).empty();
    p.active = p.openNew ? -1 : active;
    p.restore = std::move(kept);
    return p;
}

}  // namespace session
