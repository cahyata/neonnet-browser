// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The downloads rules of downloadlist.h, moved from store.cpp. Behaviour is unchanged; the clock,
// the id counter and the question "is the file there" now come from the caller.
#include "downloadlist.h"
#include "downloads.h"
#include "listtext.h"

#include <algorithm>
#include <cstring>

namespace downloadlist {
namespace {

std::wstring FileName(const std::wstring& path) {
    size_t s = path.find_last_of(L"\\/");
    return s == std::wstring::npos ? path : path.substr(s + 1);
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
        std::vector<std::string> p;
        for (size_t s = 0;;) {
            size_t t = line.find('\t', s);
            p.push_back(line.substr(s, t == std::string::npos ? std::string::npos : t - s));
            if (t == std::string::npos) break;
            s = t + 1;
        }
        if (p.size() < 6) { understood = false; continue; }
        Download d;
        d.time = _atoi64(p[0].c_str());
        d.url = listtext::Unesc(p[1]);
        d.name = listtext::Unesc(p[2]);
        d.path = listtext::Unesc(p[3]);
        d.total = _atoi64(p[4].c_str());
        d.state = atoi(p[5].c_str());
        if (p.size() >= 7) d.connections = std::max(1, atoi(p[6].c_str()));
        if (p.size() >= 8) d.category = listtext::Unesc(p[7]);
        if (d.category.empty()) d.category = ::downloads::Category(d.name);
        if (d.state == Active) d.state = Interrupted;
        if (d.state < Active || d.state > Interrupted || d.time <= 0 || d.name.empty()) {
            understood = false;
            continue;
        }
        d.received = d.state == Complete ? d.total : 0;
        d.id = NewId();
        items_.push_back(std::move(d));
    }
    return understood;
}

std::string List::Serialize() const {
    std::string data;
    for (const Download& d : items_)
        data += std::to_string(d.time) + '\t' + listtext::Esc(d.url) + '\t' + listtext::Esc(d.name) + '\t' +
                listtext::Esc(d.path) + '\t' + std::to_string(d.total) + '\t' + std::to_string(d.state) + '\t' +
                std::to_string(std::max(1, d.connections)) + '\t' + listtext::Esc(d.category) + '\n';
    return data;
}

bool List::Update(unsigned cefId, const std::wstring& url, const std::wstring& path,
                  const std::wstring& name, long long total, long long received, long long speed,
                  int state, int connections, const std::wstring& category,
                  const std::vector<int>* segs, long long now, bool& mustSave) {
    mustSave = false;
    if (!cefId) return false;
    Download* d = nullptr;
    for (auto it = items_.rbegin(); it != items_.rend(); ++it)
        if (it->cefId == cefId && it->state == Active) { d = &*it; break; }
    bool changed = false;
    if (!d) {
        items_.emplace_back();
        d = &items_.back();
        d->id = NewId();
        d->time = now;
        d->cefId = cefId;
        d->state = Active;
        d->connections = 1;
        changed = true;
        mustSave = true;
        Trim();
        d = &items_.back();
    }
    if (!url.empty() && d->url.empty()) d->url = listtext::Clean(url, 4096);
    if (!path.empty()) {
        d->path = path;
        d->name = listtext::Clean(FileName(path), 260);
    }
    if (!name.empty() && d->name.empty()) d->name = listtext::Clean(name, 260);
    if (d->name.empty()) d->name = L"download";
    if (connections > 0) d->connections = connections;
    if (!category.empty()) d->category = category;
    if (d->category.empty()) d->category = ::downloads::Category(d->name);
    if (segs) d->segs = *segs;
    if (total > 0) d->total = total;
    d->received = received;
    d->speed = speed;
    if (d->state != state) {
        d->state = state;
        changed = true;
        mustSave = true;
    }
    if (state != Active) {
        d->cefId = 0;
        d->segs.clear();
    }
    return changed;
}

bool List::Get(long long id, std::wstring& path, int& state, unsigned& cefId, std::wstring* urlOut) const {
    for (const Download& d : items_) {
        if (d.id != id) continue;
        path = d.path;
        state = d.state;
        cefId = d.cefId;
        if (urlOut) *urlOut = d.url;
        return true;
    }
    return false;
}

bool List::PathActive(const std::wstring& path) const {
    for (const Download& d : items_)
        if (d.state == Active && _wcsicmp(d.path.c_str(), path.c_str()) == 0) return true;
    return false;
}

bool List::Remove(long long id) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->id == id && it->state != Active) {
            items_.erase(it);
            return true;
        }
    }
    return false;
}

int List::ClearFinished() {
    size_t before = items_.size();
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [](const Download& d) { return d.state != Active; }),
                 items_.end());
    return (int)(before - items_.size());
}

std::string List::Json(const FileProbe& file) const {
    std::string o = "[";
    size_t n = 0;
    for (auto it = items_.rbegin(); it != items_.rend() && n < 300; ++it, ++n) {
        const Download& d = *it;
        if (n) o += ',';
        bool exists = false, openable = false;
        if (d.state == Complete && !d.path.empty()) exists = file(d.path, openable);
        o += "{\"id\":" + std::to_string(d.id) + ",\"time\":" + std::to_string(d.time) + ",\"state\":" + std::to_string(d.state) +
             ",\"total\":" + std::to_string(d.total) + ",\"received\":" + std::to_string(d.received) +
             ",\"speed\":" + std::to_string(d.speed) + ",\"connections\":" + std::to_string(std::max(1, d.connections)) +
             ",\"exists\":" + (exists ? "true" : "false") +
             ",\"openable\":" + (exists && openable ? "true" : "false") + ",\"category\":";
        listtext::Json(o, d.category.empty() ? L"General" : d.category);
        o += ",\"segs\":[";
        for (size_t si = 0; si < d.segs.size(); si++) {
            if (si) o += ',';
            o += std::to_string(d.segs[si]);
        }
        o += "],\"name\":";
        listtext::Json(o, d.name);
        o += ",\"url\":";
        listtext::Json(o, d.url);
        o += '}';
    }
    return o + "]";
}

void List::Trim() {
    while (items_.size() > MAX_DOWNLOADS) {
        auto it = std::find_if(items_.begin(), items_.end(),
                               [](const Download& d) { return d.state != Active; });
        if (it == items_.end()) break;
        items_.erase(it);
    }
}

}  // namespace downloadlist
