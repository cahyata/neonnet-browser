// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "webrules.h"
#include "sites.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cwchar>
#include <cwctype>
#include <mutex>
#include <string_view>
#include <vector>

namespace webrules {
namespace {

// ---- block list

std::string g_arena;                       // single contiguous backing buffer for g_sorted
std::vector<std::string_view> g_sorted;    // sorted unique domains (filled once before g_ready)
std::atomic<bool> g_ready{ false };        // set after the fill: other threads read the list only then
std::mutex g_loadMu;

// The host or a parent domain of it is on the list. Only once the list is ready.
bool Listed(std::string_view host) {
    for (size_t s = 0; s < host.size();) {
        size_t d = host.find('.', s);
        if (d == std::string_view::npos) break;   // never the bare ending (com, uk ...)
        std::string_view sub = host.substr(s);
        if (std::binary_search(g_sorted.begin(), g_sorted.end(), sub)) return true;
        s = d + 1;
    }
    return false;
}

// Which of the two a listed host is counted and switched as.
bool IsTrackerHost(std::string_view h) {
    static const char* const kTrack[] = {
        "analytics", "telemetry", "pixel", "track", "metrics", "beacon", "stats",
        "scorecardresearch", "hotjar", "mixpanel", "segment.", "amplitude", "sentry",
        "clarity.ms", "fullstory", "quantserve", "chartbeat", "newrelic", "datadog",
        "bugsnag", "mouseflow", "heapanalytics", "branch.io", "appsflyer", "adjust.com",
        "kochava", "googletagmanager", "google-analytics", "doubleverify", "moatads",
        "omtrdc", "demdex", "krxd", "bluekai", "rlcdn", "criteo", "taboola", "outbrain"
    };
    for (const char* kw : kTrack) {
        if (h.find(kw) != std::string_view::npos) return true;
    }
    return false;
}

// ---- requests

// Where host and port begin in an http or https address; 0 for any other address.
size_t WebStart(const std::string& address) {
    if (address.compare(0, 8, "https://") == 0) return 8;
    if (address.compare(0, 7, "http://") == 0) return 7;
    return 0;
}

// Host and port (with a user name, if any) of an address that begins at `start`.
std::string Authority(const std::string& address, size_t start) {
    size_t end = address.find_first_of("/?#", start);
    return address.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// The page makes this request to a listed host: whether it may be cancelled.
bool MayBlock(const std::string& page, const std::string& host, bool tracker) {
    // NeonNet's own pages; the slash keeps out a host that only begins like theirs
    if (page.compare(0, 19, "https://neonnet.ui/") == 0) return false;
    std::string pageSite;
    if (size_t start = WebStart(page)) {
        std::string pageHost = sites::HostFromAuthority(Authority(page, start));
        if (!pageHost.empty()) pageSite = std::string(sites::SiteOf(pageHost));
    }
    if (!pageSite.empty() && pageSite == sites::SiteOf(host)) return false;   // a site's own request
    return !sites::Excepted(tracker ? sites::List::Trackers : sites::List::Ads, pageSite);
}

// What another site than the referrer's may be told instead of the whole referrer; empty when the
// referrer can stay as it is.
std::string TrimmedReferrer(const std::string& referrer, const std::string& host) {
    const size_t start = WebStart(referrer);
    if (!start) return {};
    const std::string hostPort = Authority(referrer, start);
    const std::string from = sites::HostFromAuthority(hostPort);
    if (from.empty() || sites::SiteOf(from) == sites::SiteOf(host)) return {};
    std::string origin = referrer.substr(0, start) + hostPort + "/";
    if (referrer == origin) return {};
    return origin;
}

// ---- navigation

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

bool IsWeb(const std::wstring& address) {
    return address.rfind(L"http://", 0) == 0 || address.rfind(L"https://", 0) == 0;
}

// Scheme and host, without the path: what a tab compares to know when its icon is out of date.
std::wstring SchemeHost(const std::wstring& u) {
    const size_t s = u.find(L"://");
    const size_t e = s == std::wstring::npos ? s : u.find(L'/', s + 3);
    return u.substr(0, e);
}

bool IsTrackingParam(const std::wstring& k, const std::wstring& host) {
    static const wchar_t* prefixes[] = { L"utm_", L"mc_", L"hsa_", L"_hs", L"pk_" };
    for (auto* p : prefixes) if (k.rfind(p, 0) == 0) return true;
    static const wchar_t* exact[] = {
        L"fbclid", L"gclid", L"gclsrc", L"dclid", L"gbraid", L"wbraid",
        L"msclkid", L"yclid", L"ttclid", L"twclid", L"li_fat_id",
        L"igshid", L"igsh", L"ref_src", L"ref_url", L"spm", L"scm",
        L"vero_conv", L"vero_id", L"mkt_tok", L"oly_enc_id", L"oly_anon_id",
        L"_openstat", L"wickedid", L"rb_clickid", L"s_kwcid", L"zanpid", L"__tn__"
    };
    for (auto* e : exact) if (k == e) return true;
    if (k == L"si" && (host.find(L"youtube.com") != std::wstring::npos || host == L"youtu.be" ||
                       host.find(L"spotify.com") != std::wstring::npos)) return true;
    return false;
}

// Addresses HTTPS-only mode leaves alone: this computer, the local network and anything that is
// not a registered name (address literals and single-word names cannot have a certificate).
bool HttpsExempt(const std::wstring& h) {
    if (h.empty() || h.find(L'.') == std::wstring::npos || h.find(L':') != std::wstring::npos) return true;
    auto ends = [&](const wchar_t* e) { size_t n = wcslen(e); return h.size() >= n && h.compare(h.size() - n, n, e) == 0; };
    if (ends(L".localhost") || ends(L".local") || ends(L".lan") || ends(L".internal") || ends(L".home.arpa")) return true;
    bool digits = true;
    for (wchar_t c : h) if (!((c >= L'0' && c <= L'9') || c == L'.')) digits = false;
    return digits;   // an IPv4 address
}

}  // namespace

void LoadBlocklist(const std::function<bool(std::string& text)>& read) {
    std::lock_guard<std::mutex> lk(g_loadMu);
    if (g_ready.load(std::memory_order_acquire)) return;
    if (!read(g_arena)) return;
    for (auto& c : g_arena) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    g_sorted.reserve(90000);
    size_t pos = 0;
    const size_t len = g_arena.size();
    while (pos < len) {
        size_t e = g_arena.find('\n', pos);
        if (e == std::string::npos) e = len;
        size_t s = pos;
        pos = e + 1;
        while (e > s && (g_arena[e - 1] == '\r' || g_arena[e - 1] == ' ' || g_arena[e - 1] == '\t')) e--;
        if (e <= s || g_arena[s] == '#') continue;
        g_sorted.emplace_back(g_arena.data() + s, e - s);
    }
    std::sort(g_sorted.begin(), g_sorted.end());
    g_sorted.erase(std::unique(g_sorted.begin(), g_sorted.end()), g_sorted.end());
    g_sorted.shrink_to_fit();
    g_ready.store(true, std::memory_order_release);
}

bool BlocklistReady() { return g_ready.load(std::memory_order_acquire); }

Verdict CheckRequest(const std::string& address, bool navigation, const Protections& on, RequestFacts& facts) {
    Verdict v;
    const size_t start = WebStart(address);
    if (!start) return v;
    std::string host = sites::HostFromAuthority(Authority(address, start));
    if (host.empty()) return v;

    if ((on.blockAds || on.blockTrackers) && !navigation && BlocklistReady() && Listed(host)) {
        const bool tracker = IsTrackerHost(host);
        if ((tracker ? on.blockTrackers : on.blockAds) && MayBlock(facts.PageAddress(), host, tracker)) {
            v.action = Verdict::Block;
            v.tracker = tracker;
            v.host = std::move(host);
            return v;
        }
    }

    if (on.trimReferrer) {
        v.referrer = TrimmedReferrer(facts.Referrer(), host);
        if (!v.referrer.empty()) v.action = Verdict::TrimReferrer;
    }
    return v;
}

Cleaned StripTrackingParams(const std::wstring& url) {
    if (!IsWeb(url)) return { url };
    size_t q = url.find(L'?');
    if (q == std::wstring::npos) return { url };
    size_t hash = url.find(L'#', q);
    std::wstring base = url.substr(0, q);
    std::wstring query = (hash == std::wstring::npos) ? url.substr(q + 1) : url.substr(q + 1, hash - q - 1);
    std::wstring frag = (hash == std::wstring::npos) ? L"" : url.substr(hash);
    if (query.empty()) return { url };

    std::wstring host = sites::HostOf(url);

    std::wstring kept;
    int removed = 0;
    size_t pos = 0;
    while (pos <= query.size()) {
        size_t amp = query.find(L'&', pos);
        if (amp == std::wstring::npos) amp = query.size();
        std::wstring part = query.substr(pos, amp - pos);
        pos = amp + 1;
        if (part.empty()) continue;
        size_t eq = part.find(L'=');
        std::wstring k = (eq == std::wstring::npos) ? part : part.substr(0, eq);
        for (auto& c : k) c = (wchar_t)towlower(c);
        if (IsTrackingParam(k, host)) {
            removed++;
        } else {
            if (!kept.empty()) kept += L'&';
            kept += part;
        }
        if (amp == query.size()) break;
    }
    if (removed == 0) return { url };
    return { base + (kept.empty() ? L"" : (L"?" + kept)) + frag, removed };
}

bool HttpsUpgrade::Failed(const std::wstring& address, std::wstring& asked) {
    if (to_.empty() || sites::HostPortKey(address) != sites::HostPortKey(to_)) return false;
    asked = from_;
    from_.clear(); to_.clear();
    return true;
}

Redirect CheckNavigation(const Navigation& navigation, const std::set<std::wstring>& plainHosts, HttpsUpgrade& tab) {
    const std::wstring& url = navigation.address;
    if (navigation.stripTracking && navigation.get && IsWeb(url)) {
        if (!sites::Excepted(sites::List::Trackers, Narrow(sites::HostOf(url)))) {
            Cleaned c = StripTrackingParams(url);
            if (c.removed > 0 && c.address != url) return { std::move(c.address), c.removed };
        }
    }
    if (!tab.to_.empty() && url != tab.to_) { tab.from_.clear(); tab.to_.clear(); }   // another page
    if (!navigation.httpsOnly || url.rfind(L"http://", 0) != 0 || !navigation.get) return {};
    const std::wstring host = sites::HostOf(url);
    if (HttpsExempt(host) || plainHosts.count(host)) return {};
    // upgrade: try the same address over https, and keep the original for the warning page
    tab.from_ = url;
    tab.to_ = L"https://" + url.substr(7);
    return { tab.to_ };
}

LoadFailure OnLoadFailure(HttpsUpgrade& tab, const std::wstring& url, bool certError) {
    LoadFailure f;
    if (tab.Failed(url, f.shown)) {
        // HTTPS-only mode: the secure address did not work, so ask before using plain http
        f.kind = LoadFailure::HttpsWarning;
        f.warnedKey = L"http|" + sites::HostOf(f.shown);
    } else if (certError) {
        f.kind = LoadFailure::CertWarning;
        f.warnedKey = L"cert|" + sites::HostPortKey(url);
        f.shown = url;
    } else {
        f.shown = url;
    }
    return f;
}

AddressVisit AddressChanged(const std::wstring& from, const std::wstring& to, bool errorPending,
                            const std::wstring& errorUrl) {
    AddressVisit v;
    v.clearIcon = SchemeHost(from) != SchemeHost(to);
    // The failure page is a load like any other: the failure survives that one address change and
    // ends at the next, so its address can be kept off the history the whole time it is shown.
    v.errorPending = false;
    v.errorUrl = errorPending ? errorUrl : std::wstring();
    v.recordVisit = v.errorUrl.empty();
    return v;
}

}  // namespace webrules
