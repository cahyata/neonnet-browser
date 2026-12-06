// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The history rules of history.h, moved from store.cpp. Behaviour is unchanged; the clock and the
// id counter now come from the caller.
#include "history.h"
#include "listtext.h"

#include <algorithm>

namespace history {
namespace {

// One visit, as the history page reads it. The folder and parent fields are always empty here; the
// page uses the same reader for the bookmarks list, which supplies them.
void EntryJson(std::string& o, const Entry& e) {
    o += "{\"id\":" + std::to_string(e.id) + ",\"time\":" + std::to_string(e.time) +
         ",\"folder\":false,\"url\":";
    listtext::Json(o, e.url);
    o += ",\"title\":";
    listtext::Json(o, e.title);
    o += ",\"parent\":\"\"}";
}

}  // namespace

bool List::Parse(const std::string& text) {
    items_.clear();
    bool understood = true;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty()) continue;
        size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        if (t2 == std::string::npos) { understood = false; continue; }
        Entry e;
        e.time = _atoi64(line.substr(0, t1).c_str());
        e.url = listtext::Unesc(line.substr(t1 + 1, t2 - t1 - 1));
        e.title = listtext::Unesc(line.substr(t2 + 1));
        if (e.url.empty() || e.time <= 0) { understood = false; continue; }
        e.id = NewId();
        items_.push_back(std::move(e));
    }
    return understood;
}

std::string List::Serialize() const {
    std::string data;
    data.reserve(items_.size() * 160);   // a typical line; saves the regrowth of a 3 MB string
    for (const Entry& e : items_) {
        data += std::to_string(e.time);
        data += '\t';
        data += listtext::Esc(e.url);
        data += '\t';
        data += listtext::Esc(e.title);
        data += '\n';
    }
    return data;
}

long long List::Visit(long long prevId, const std::wstring& url, long long now) {
    if (!items_.empty() && items_.back().url == url && (prevId == items_.back().id || prevId == 0)) {
        items_.back().time = now;
        return items_.back().id;
    }
    Entry e;
    e.id = NewId();
    e.time = now;
    e.url = url;
    items_.push_back(std::move(e));
    while (items_.size() > MAX_HISTORY) items_.pop_front();
    return items_.back().id;
}

bool List::SetTitle(long long id, const std::wstring& title) {
    if (!id) return false;
    for (auto it = items_.rbegin(); it != items_.rend(); ++it) {
        if (it->id != id) continue;
        std::wstring t = listtext::Clean(title, 500);
        if (it->title == t) return false;
        it->title = std::move(t);
        return true;
    }
    return false;
}

bool List::Forget(long long id, const std::wstring& url) {
    if (!id) return false;
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->id == id && it->url == url) {
            items_.erase(it);
            return true;
        }
    }
    return false;
}

bool List::Delete(long long id) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->id == id) {
            items_.erase(it);
            return true;
        }
    }
    return false;
}

int List::ClearSince(long long sinceMs) {
    size_t before = items_.size();
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [&](const Entry& e) { return !sinceMs || e.time >= sinceMs; }),
                 items_.end());
    return (int)(before - items_.size());
}

std::vector<std::wstring> List::OriginsSince(long long sinceMs, size_t max) const {
    std::vector<std::wstring> out;
    for (auto it = items_.rbegin(); it != items_.rend() && out.size() < max; ++it) {
        if (it->time < sinceMs) break;   // oldest first, so everything before this is older too
        const std::wstring& u = it->url;
        if (u.rfind(L"http://", 0) != 0 && u.rfind(L"https://", 0) != 0) continue;
        size_t slash = u.find(L'/', u.find(L"://") + 3);
        std::wstring origin = slash == std::wstring::npos ? u : u.substr(0, slash);
        if (std::find(out.begin(), out.end(), origin) == out.end()) out.push_back(std::move(origin));
    }
    return out;
}

std::string List::Json(const std::wstring& query, size_t limit) const {
    std::wstring q = listtext::Lower(query);
    std::string o = "[";
    size_t n = 0;
    for (auto it = items_.rbegin(); it != items_.rend() && n < limit; ++it) {
        if (!q.empty() && listtext::Lower(it->url).find(q) == std::wstring::npos &&
            listtext::Lower(it->title).find(q) == std::wstring::npos) continue;
        if (n++) o += ',';
        EntryJson(o, *it);
    }
    return o + "]";
}

bool List::TrimOnLoad(long long nowMs) {
    long long cutoff = nowMs - HISTORY_DAYS * 24 * 60 * 60 * 1000;
    size_t before = items_.size();
    while (!items_.empty() && (items_.front().time < cutoff || items_.size() > MAX_HISTORY)) items_.pop_front();
    return items_.size() != before;
}

}  // namespace history
