// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The address-bar ranking of suggest.h.
#include "suggest.h"
#include "listtext.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace suggest {
namespace {

struct Cand {
    std::wstring url, title;
    bool bookmark = false;
    int count = 0;
    long long last = 0;
    double score = 0;
};

}  // namespace

std::vector<Hit> Rank(const std::wstring& query, size_t limit, const std::vector<Item>& bookmarks,
                      const std::vector<Item>& history, long long nowMs) {
    std::vector<std::wstring> tokens;
    {
        std::wstring q = listtext::Lower(query), cur;
        for (wchar_t c : q) {
            if (c == L' ' || c == L'\t') { if (!cur.empty()) { tokens.push_back(cur); cur.clear(); } }
            else cur += c;
        }
        if (!cur.empty()) tokens.push_back(cur);
    }
    if (tokens.empty() || tokens.size() > 5 || query.size() > 200) return {};
    std::wstring typed = listtext::Bare(query);

    std::vector<Cand> cands;
    std::unordered_map<std::wstring, size_t> index;
    auto matches = [&](const std::wstring& url, const std::wstring& title) {
        for (const auto& t : tokens) if (!listtext::ContainsI(url, t) && !listtext::ContainsI(title, t)) return false;
        return true;
    };
    auto slot = [&](const std::wstring& url) -> Cand& {
        std::wstring key = url;
        while (!key.empty() && key.back() == L'/') key.pop_back();
        auto it = index.find(key);
        if (it != index.end()) return cands[it->second];
        index[key] = cands.size();
        cands.emplace_back();
        cands.back().url = url;
        return cands.back();
    };

    for (const Item& e : bookmarks) {
        if (!matches(e.url, e.title)) continue;
        Cand& c = slot(e.url);
        c.bookmark = true;
        if (!e.title.empty()) c.title = e.title;
    }
    for (const Item& e : history) {
        if (!matches(e.url, e.title)) continue;
        Cand& c = slot(e.url);
        c.count++;
        if (e.time > c.last) { c.last = e.time; if (!e.title.empty() && c.title.empty()) c.title = e.title; }
    }

    for (Cand& c : cands) {
        std::wstring bare = listtext::Bare(c.url);
        std::wstring host = bare.substr(0, bare.find(L'/'));
        double sc = 0;
        if (!typed.empty() && bare.rfind(typed, 0) == 0) sc += 60;
        else if (host.rfind(tokens[0], 0) == 0) sc += 45;
        else if (host.find(tokens[0]) != std::wstring::npos) sc += 25;
        std::wstring spaced = L" " + c.title;
        for (const auto& t : tokens) if (listtext::ContainsI(spaced, L" " + t)) { sc += 8; break; }
        if (c.bookmark) sc += 25;
        sc += std::min(c.count, 25) * 1.2;
        if (c.last > 0) sc += 20.0 * std::exp(-((nowMs - c.last) / 86400000.0) / 10.0);
        c.score = sc;
    }
    size_t n = std::min(limit, cands.size());
    std::partial_sort(cands.begin(), cands.begin() + n, cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });

    std::vector<Hit> out;
    out.reserve(n);
    for (size_t i = 0; i < n; i++) out.push_back({ cands[i].url, cands[i].title, cands[i].bookmark });
    return out;
}

}  // namespace suggest
