// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the webrules module through its interface, with a small block list and site exceptions
// in memory.
// Run with: build.ps1 -Test
#include "webrules.h"
#include "sites.h"
#include "test.h"

using sites::List;
using webrules::Verdict;

namespace {

Memory g_memory;   // sites keeps a pointer to it
void NoExceptions() { g_memory.texts.clear(); sites::Load(g_memory, false, nullptr); }

// A request as the module asks about it, counting the questions.
struct Facts : webrules::RequestFacts {
    std::string page = "https://news.test/story", referrer;
    int pages = 0, referrers = 0;
    std::string PageAddress() override { pages++; return page; }
    std::string Referrer() override { referrers++; return referrer; }
};

const webrules::Protections ALL{ true, true, true };
const webrules::Protections BLOCK{ true, true, false };
const webrules::Protections TRIM{ false, false, true };

bool Blocked(const char* address, const char* page = "https://news.test/story") {
    Facts f; f.page = page;
    return webrules::CheckRequest(address, false, BLOCK, f).action == Verdict::Block;
}

// The referrer another site is told: empty when the request is left alone.
std::string Trimmed(const char* referrer, const char* address = "https://other.test/x") {
    Facts f; f.referrer = referrer;
    const Verdict v = webrules::CheckRequest(address, false, TRIM, f);
    CHECK((v.action == Verdict::TrimReferrer) == !v.referrer.empty());
    return v.referrer;
}

void NothingIsBlockedWithoutAList() {
    NoExceptions();
    CHECK(!webrules::BlocklistReady());
    Facts f; f.referrer = "https://news.test/story";
    Verdict v = webrules::CheckRequest("https://ads.example/x", false, ALL, f);
    CHECK(v.action == Verdict::TrimReferrer && f.pages == 0);

    int reads = 0;
    webrules::LoadBlocklist([&](std::string&) { reads++; return false; });
    CHECK(reads == 1 && !webrules::BlocklistReady() && !Blocked("https://ads.example/x"));
}

void TheListIsReadOnce() {
    int reads = 0;
    webrules::LoadBlocklist([&](std::string& text) {
        reads++;
        text = "# a comment\r\n"
               "ads.example\r\n"
               "Tracker.Example \t\r\n"
               "\r\n"
               "#skipped.test\r\n"
               "  indented.test\r\n"
               "com\r\n"
               "ads.example\r\n"
               "deep.listed.test\n"
               "ads.shop.co.uk\r\n"
               "neonnet.ui.ads.example\r\n"
               "last.test";
        return true;
    });
    CHECK(reads == 1 && webrules::BlocklistReady());
    webrules::LoadBlocklist([&](std::string& text) { reads++; text = "late.test\n"; return true; });
    CHECK(reads == 1 && !Blocked("https://late.test/") && Blocked("https://ads.example/"));
}

void ListedHosts() {
    NoExceptions();
    Facts f;
    Verdict v = webrules::CheckRequest("http://User@CDN.Ads.Example:8080/x?y#z", false, BLOCK, f);
    CHECK(v.action == Verdict::Block && v.host == "cdn.ads.example" && !v.tracker);
    CHECK(Blocked("https://ads.example") && Blocked("https://ads.example?q") && Blocked("https://ads.example#f"));
    CHECK(Blocked("https://a.b.deep.listed.test/") && Blocked("https://tracker.example/") && Blocked("https://last.test/"));
    CHECK(!Blocked("https://notads.example/") && !Blocked("https://listed.test/") && !Blocked("https://example/"));
    CHECK(!Blocked("https://skipped.test/") && !Blocked("https://indented.test/"));
    CHECK(!Blocked("https://com/") && !Blocked("https://other.com/"));   // never the bare ending
    CHECK(Blocked("https://ads.example./") && Blocked("https://cdn.ads.example../"));   // the dot of the DNS root names the same host
    // only http and https, written in lower case as Chromium does
    CHECK(!Blocked("wss://ads.example/") && !Blocked("ws://ads.example/") && !Blocked("HTTPS://ads.example/"));
    CHECK(!Blocked("data:text/plain,ads.example") && !Blocked("https:///ads.example") && !Blocked(""));
}

void AdsAndTrackers() {
    NoExceptions();
    // a keyword anywhere in the host makes it a tracker
    for (const char* host : { "tracker.example", "analytics.ads.example", "pixel.last.test", "segment.ads.example", "x-metrics.last.test" }) {
        Facts f;
        const Verdict v = webrules::CheckRequest(std::string("https://") + host + "/", false, BLOCK, f);
        CHECK(v.action == Verdict::Block && v.tracker && v.host == host);
    }
    // each switch is for its own kind
    const webrules::Protections ads{ true, false, false }, trackers{ false, true, false }, neither{};
    Facts a;
    CHECK(webrules::CheckRequest("https://ads.example/", false, ads, a).action == Verdict::Block);
    CHECK(webrules::CheckRequest("https://tracker.example/", false, trackers, a).action == Verdict::Block);
    CHECK(a.pages == 2);
    Facts b;
    CHECK(webrules::CheckRequest("https://tracker.example/", false, ads, b).action == Verdict::Allow);
    CHECK(webrules::CheckRequest("https://ads.example/", false, trackers, b).action == Verdict::Allow);
    CHECK(webrules::CheckRequest("https://ads.example/", false, neither, b).action == Verdict::Allow);
    CHECK(webrules::CheckRequest("https://ads.example/", true, BLOCK, b).action == Verdict::Allow);   // a navigation
    CHECK(webrules::CheckRequest("https://clean.test/", false, BLOCK, b).action == Verdict::Allow);
    CHECK(b.pages == 0 && b.referrers == 0);   // the page is asked for only when it can decide
}

void ThePageThatAsks() {
    NoExceptions();
    // a site's own requests
    CHECK(!Blocked("https://cdn.ads.example/", "https://www.ads.example/page"));
    CHECK(!Blocked("https://ads.example/", "http://user@ADS.example:81"));
    CHECK(!Blocked("https://ads.shop.co.uk/", "https://www.shop.co.uk/"));
    CHECK(Blocked("https://ads.shop.co.uk/", "https://other.co.uk/"));
    // NeonNet's own pages, and not a site whose host only begins like theirs
    CHECK(!Blocked("https://ads.example/", "https://neonnet.ui/newtab.html"));
    CHECK(Blocked("https://ads.example/", "https://neonnet.uix.test/"));
    CHECK(Blocked("https://ads.example/", "https://neonnet.ui.example.com/page"));
    CHECK(Blocked("https://ads.example/", "http://neonnet.ui/"));
    CHECK(Blocked("https://ads.example/", "https://chrome.neonnet.ui/chrome.html"));
    // a page that is not on the web has no site
    for (const char* page : { "", "about:blank", "data:text/html,x", "file:///c:/ads.example", "https://" })
        CHECK(Blocked("https://ads.example/", page));
}

void ExceptionsAreOfThePagesSite() {
    NoExceptions();
    sites::Add(List::Ads, L"ads.example");   // the site asked for does not count
    CHECK(Blocked("https://ads.example/"));
    sites::Add(List::Ads, L"www.news.test");
    CHECK(!Blocked("https://ads.example/") && !Blocked("https://ads.example/", "http://m.news.test/"));
    CHECK(Blocked("https://tracker.example/") && Blocked("https://ads.example/", "https://other.test/"));
    NoExceptions();
    sites::Add(List::Trackers, L"news.test");
    CHECK(!Blocked("https://tracker.example/") && Blocked("https://ads.example/"));
}

void ReferrerToAnotherSite() {
    NoExceptions();
    CHECK(Trimmed("https://www.news.test/a?b=1") == "https://www.news.test/");
    CHECK(Trimmed("https://news.test") == "https://news.test/");
    CHECK(Trimmed("https://news.test?q=1") == "https://news.test/");
    CHECK(Trimmed("https://news.test#f") == "https://news.test/");
    // host and port as they were written
    CHECK(Trimmed("http://User@News.Test:8080/a") == "http://User@News.Test:8080/");
    CHECK(Trimmed("https://[::1]:8443/a") == "https://[::1]:8443/");
    CHECK(Trimmed("https://news.test/").empty());                                    // nothing to take away
    CHECK(Trimmed("https://news.test/a", "https://cdn.news.test/x").empty());        // the same site
    CHECK(Trimmed("https://a.co.uk/p", "https://b.co.uk/x") == "https://a.co.uk/");
    CHECK(Trimmed("").empty() && Trimmed("android-app://news.test/a").empty() && Trimmed("https:///a").empty());
    CHECK(Trimmed("https://news.test/a", "wss://other.test/").empty());

    Facts f; f.referrer = "https://news.test/story";
    CHECK(webrules::CheckRequest("https://other.test/", true, TRIM, f).action == Verdict::TrimReferrer);   // a navigation too
    CHECK(f.referrers == 1 && f.pages == 0);
    Facts g; g.referrer = f.referrer;
    CHECK(webrules::CheckRequest("https://other.test/", false, BLOCK, g).action == Verdict::Allow && g.referrers == 0);
    CHECK(webrules::CheckRequest("about:blank", false, ALL, g).action == Verdict::Allow && g.referrers == 0);

    // blocking comes first; a request an exception lets through is still trimmed
    Facts h; h.referrer = f.referrer;
    Verdict v = webrules::CheckRequest("https://ads.example/", false, ALL, h);
    CHECK(v.action == Verdict::Block && v.referrer.empty() && h.referrers == 0);
    sites::Add(List::Ads, L"news.test");
    v = webrules::CheckRequest("https://ads.example/", false, ALL, h);
    CHECK(v.action == Verdict::TrimReferrer && v.referrer == "https://news.test/" && h.referrers == 1);
}

bool Strips(const std::wstring& address, const std::wstring& to, int removed) {
    const webrules::Cleaned c = webrules::StripTrackingParams(address);
    return c.address == to && c.removed == removed;
}
bool Keeps(const std::wstring& address) { return Strips(address, address, 0); }

void TrackingParameters() {
    CHECK(Strips(L"https://a.test/p?utm_source=x&id=1&fbclid=2#top", L"https://a.test/p?id=1#top", 2));
    CHECK(Strips(L"http://a.test/p?gclid=1#top", L"http://a.test/p#top", 1));
    CHECK(Strips(L"https://a.test/?fbclid", L"https://a.test/", 1));
    CHECK(Strips(L"https://a.test/?UTM_Medium=1&Id=A%20b&FbClId=2", L"https://a.test/?Id=A%20b", 2));
    for (const wchar_t* name : { L"utm_", L"utm_x", L"mc_cid", L"hsa_ad", L"_hsenc", L"_hs", L"pk_campaign",
                                 L"fbclid", L"gclid", L"gclsrc", L"dclid", L"gbraid", L"wbraid", L"msclkid", L"yclid",
                                 L"ttclid", L"twclid", L"li_fat_id", L"igshid", L"igsh", L"ref_src", L"ref_url", L"spm",
                                 L"scm", L"vero_conv", L"vero_id", L"mkt_tok", L"oly_enc_id", L"oly_anon_id", L"_openstat",
                                 L"wickedid", L"rb_clickid", L"s_kwcid", L"zanpid", L"__tn__" })
        CHECK(Strips(std::wstring(L"https://a.test/?q=1&") + name + L"=2", L"https://a.test/?q=1", 1));
    CHECK(Keeps(L"https://a.test/?utm=1&xutm_a=2&fbclid2=3&ref=4&si=5&id=utm_source"));
    // "si" belongs to YouTube and Spotify, known by the text of the host name
    for (const wchar_t* host : { L"youtube.com", L"www.YouTube.com", L"youtu.be", L"open.spotify.com", L"notyoutube.com", L"spotify.com.test" })
        CHECK(Strips(std::wstring(L"https://") + host + L"/w?v=1&si=2", std::wstring(L"https://") + host + L"/w?v=1", 1));
    CHECK(Keeps(L"https://m.youtu.be/w?si=2") && Keeps(L"https://a.test/youtube.com?si=2"));
    // empty parts go only when something else goes
    CHECK(Strips(L"https://a.test/?&a=1&&utm_x=2&", L"https://a.test/?a=1", 1));
    CHECK(Keeps(L"https://a.test/?&a=1&&") && Keeps(L"https://a.test/?&"));
    CHECK(Keeps(L"https://a.test/") && Keeps(L"https://a.test/?") && Keeps(L"https://a.test/?#utm_a=1") && Keeps(L"https://a.test/#utm_a=1"));
    // a "?" after the "#" counts as the start of a query
    CHECK(Strips(L"https://a.test/#/p?utm_a=1&x=2", L"https://a.test/#/p?x=2", 1));
    CHECK(Keeps(L"file:///c:/a?utm_a=1") && Keeps(L"HTTPS://a.test/?utm_a=1") && Keeps(L"a.test/?utm_a=1") && Keeps(L""));
}

// Where a navigation is sent instead; empty when it goes on.
std::wstring Sent(const std::wstring& address, webrules::HttpsUpgrade& tab, bool get = true, bool strip = true, bool https = true,
                  const std::set<std::wstring>& plain = {}) {
    const webrules::Redirect r = webrules::CheckNavigation({ address, get, strip, https }, plain, tab);
    CHECK(r.removed == 0 || !r.address.empty());
    return r.address;
}

std::wstring Sent(const std::wstring& address) {
    webrules::HttpsUpgrade tab;
    return Sent(address, tab);
}

void NavigationsWithTrackingParameters() {
    NoExceptions();
    webrules::HttpsUpgrade tab;
    std::wstring asked;
    webrules::Redirect r = webrules::CheckNavigation({ L"http://a.test/?utm_a=1&b=2&fbclid=3", true, true, true }, {}, tab);
    CHECK(r.address == L"http://a.test/?b=2" && r.removed == 2);
    CHECK(!tab.Failed(L"https://a.test/", asked));   // not upgraded yet: that is the next navigation
    r = webrules::CheckNavigation({ r.address, true, true, true }, {}, tab);
    CHECK(r.address == L"https://a.test/?b=2" && r.removed == 0);

    webrules::HttpsUpgrade other;
    CHECK(Sent(L"https://a.test/?utm_a=1", other) == L"https://a.test/");
    CHECK(Sent(L"https://a.test/?utm_a=1", other, true, false).empty());    // switched off
    CHECK(Sent(L"https://a.test/?utm_a=1", other, false).empty());          // not a GET
    CHECK(Sent(L"https://a.test/?b=1", other).empty() && Sent(L"file:///c:/?utm_a=1", other).empty());

    sites::Add(List::Ads, L"a.test");
    CHECK(Sent(L"https://a.test/?utm_a=1", other) == L"https://a.test/");   // ad blocking has no say
    sites::Add(List::Trackers, L"a.test");
    CHECK(Sent(L"https://www.a.test/?utm_a=1", other).empty());             // the whole site keeps them
    CHECK(Sent(L"http://a.test/?utm_a=1", other) == L"https://a.test/?utm_a=1");
    CHECK(webrules::StripTrackingParams(L"https://a.test/?utm_a=1").removed == 1);   // "Copy clean link" still takes them
}

void HttpsOnlyAddresses() {
    NoExceptions();
    CHECK(Sent(L"http://example.com/") == L"https://example.com/");
    CHECK(Sent(L"http://User@WWW.Example.com:8080/p?q=1#f") == L"https://User@WWW.Example.com:8080/p?q=1#f");
    for (const wchar_t* a : { L"http://local.example.com/", L"http://lan.example/", L"http://a.local.example/", L"http://123.example/",
                              L"http://home.arpa/", L"http://localhost./" })
        CHECK(Sent(a) == L"https://" + std::wstring(a).substr(7));
    // no certificate possible: this computer, the local network, address literals, single words
    for (const wchar_t* a : { L"http://localhost/", L"http://intranet:8080/", L"http://a.localhost/", L"http://printer.local/",
                              L"http://nas.LAN/", L"http://db.internal/", L"http://router.home.arpa/", L"http://127.0.0.1/",
                              L"http://192.168.1.1:8080/", L"http://1.2.3/", L"http://[::1]/", L"http://[2001:db8::1]:80/",
                              L"http://[::ffff:1.2.3.4]/", L"http:///x", L"https://example.com/", L"HTTP://example.com/",
                              L"ftp://example.com/", L"about:blank" })
        CHECK(Sent(a).empty());

    webrules::HttpsUpgrade tab;
    CHECK(Sent(L"http://example.com/", tab, false).empty());                // not a GET
    CHECK(Sent(L"http://example.com/", tab, true, true, false).empty());    // switched off
    const std::set<std::wstring> plain{ L"example.com" };                   // chosen on the warning page: that host only
    CHECK(Sent(L"http://Example.com:81/", tab, true, true, true, plain).empty());
    CHECK(Sent(L"http://www.example.com/", tab, true, true, true, plain) == L"https://www.example.com/");
}

void WhenTheSecureAddressFails() {
    NoExceptions();
    webrules::HttpsUpgrade tab, second;
    std::wstring asked = L"untouched";
    CHECK(!tab.Failed(L"https://example.com/", asked) && asked == L"untouched");
    CHECK(Sent(L"http://example.com/a?b", tab) == L"https://example.com/a?b");
    CHECK(Sent(L"https://example.com/a?b", tab).empty());   // the upgraded address itself
    CHECK(!tab.Failed(L"https://other.test/", asked) && !tab.Failed(L"https://example.com:8443/", asked));
    CHECK(!second.Failed(L"https://example.com/a?b", asked) && asked == L"untouched");   // one per tab
    // the same host and port is enough: a redirect may have changed the path
    CHECK(tab.Failed(L"https://Example.com:443/elsewhere", asked) && asked == L"http://example.com/a?b");
    CHECK(!tab.Failed(L"https://example.com/a?b", asked));   // asked about once

    CHECK(Sent(L"http://example.com:8080/", tab) == L"https://example.com:8080/");
    CHECK(!tab.Failed(L"https://example.com/", asked));
    CHECK(tab.Failed(L"https://example.com:8080/", asked) && asked == L"http://example.com:8080/");

    // another page forgets the attempt, whatever it is and whatever is switched on
    for (const wchar_t* next : { L"https://other.test/", L"https://example.com/b", L"about:blank", L"http://localhost/" }) {
        CHECK(Sent(L"http://example.com/", tab) == L"https://example.com/");
        CHECK(Sent(next, tab, false, false, false).empty());
        CHECK(!tab.Failed(L"https://example.com/", asked));
    }
    // a navigation sent elsewhere for its tracking parameters does not
    CHECK(Sent(L"http://example.com/", tab) == L"https://example.com/");
    CHECK(Sent(L"https://other.test/?utm_a=1", tab) == L"https://other.test/");
    CHECK(tab.Failed(L"https://example.com/", asked) && asked == L"http://example.com/");
    // a new attempt takes the place of the old one
    CHECK(Sent(L"http://one.test/", tab) == L"https://one.test/");
    CHECK(Sent(L"http://two.test/", tab) == L"https://two.test/");
    CHECK(!tab.Failed(L"https://one.test/", asked));
    CHECK(tab.Failed(L"https://two.test/", asked) && asked == L"http://two.test/");
}

void FailedLoads() {
    NoExceptions();
    webrules::HttpsUpgrade tab;
    // a plain failure: the error page, nothing to remember
    webrules::LoadFailure f = webrules::OnLoadFailure(tab, L"https://example.com/x", false);
    CHECK(f.kind == webrules::LoadFailure::Error && f.warnedKey.empty());
    CHECK(f.shown == L"https://example.com/x");
    // a certificate error: the warning page, remembered per host and port, with the default port filled in
    f = webrules::OnLoadFailure(tab, L"https://Example.com:8443/x", true);
    CHECK(f.kind == webrules::LoadFailure::CertWarning && f.warnedKey == L"cert|example.com:8443");
    CHECK(f.shown == L"https://Example.com:8443/x");
    CHECK(webrules::OnLoadFailure(tab, L"https://example.com/", true).warnedKey == L"cert|example.com:443");
    // the https upgrade failed: the address the user asked for, and its host, for the http warning
    CHECK(Sent(L"http://Ads.Example/a?b", tab) == L"https://Ads.Example/a?b");
    f = webrules::OnLoadFailure(tab, L"https://ads.example:443/elsewhere", true);   // the upgrade comes first
    CHECK(f.kind == webrules::LoadFailure::HttpsWarning && f.warnedKey == L"http|ads.example");
    CHECK(f.shown == L"http://Ads.Example/a?b");
    // the attempt is used up: the same host failing again is an ordinary certificate warning
    f = webrules::OnLoadFailure(tab, L"https://ads.example/a?b", true);
    CHECK(f.kind == webrules::LoadFailure::CertWarning && f.warnedKey == L"cert|ads.example:443");
    CHECK(f.shown == L"https://ads.example/a?b");
}

webrules::AddressVisit Visit(const wchar_t* from, const wchar_t* to, bool pending = false, const wchar_t* errorUrl = L"") {
    return webrules::AddressChanged(from, to, pending, errorUrl);
}

void TheAddressATabMovedTo() {
    // the same site keeps its icon; another one takes it away
    CHECK(!Visit(L"https://news.test/a", L"https://news.test/b?q=1").clearIcon);
    CHECK(Visit(L"https://news.test/", L"https://m.news.test/").clearIcon);
    CHECK(Visit(L"https://news.test/", L"http://news.test/").clearIcon);          // the scheme counts too
    CHECK(Visit(L"https://news.test/", L"https://news.test:8443/").clearIcon);     // and the port
    CHECK(Visit(L"", L"https://news.test/").clearIcon && Visit(L"about:blank", L"https://news.test/").clearIcon);
    CHECK(!Visit(L"about:blank", L"about:blank").clearIcon);

    // the history gets the page, not the failure the tab was showing
    webrules::AddressVisit v = Visit(L"https://news.test/", L"https://news.test/", false, L"https://news.test/story");
    CHECK(!v.clearIcon && !v.errorPending && v.errorUrl.empty() && v.recordVisit);
    v = Visit(L"https://news.test/", L"https://news.test/", false, L"");
    CHECK(!v.errorPending && v.errorUrl.empty() && v.recordVisit);

    // the warning page itself: the failure stays remembered while it is shown
    v = Visit(L"https://news.test/", L"https://neonnet.ui/warning.html", true, L"http://news.test/");
    CHECK(v.clearIcon);
    CHECK(!v.errorPending && v.errorUrl == L"http://news.test/" && !v.recordVisit);
    // then the page that follows ends it, and is recorded
    v = Visit(L"https://neonnet.ui/warning.html", L"http://news.test/", false, L"http://news.test/");
    CHECK(!v.errorPending && v.errorUrl.empty() && v.recordVisit);
    // pending without an address is still a page, and nothing to keep
    v = Visit(L"https://news.test/", L"https://news.test/", true, L"");
    CHECK(!v.errorPending && v.errorUrl.empty() && v.recordVisit);
}

}  // namespace

void WebRulesTests() {
    NothingIsBlockedWithoutAList();   // before the list: it is read once for good
    TheListIsReadOnce();
    ListedHosts();
    AdsAndTrackers();
    ThePageThatAsks();
    ExceptionsAreOfThePagesSite();
    ReferrerToAnotherSite();
    TrackingParameters();
    NavigationsWithTrackingParameters();
    HttpsOnlyAddresses();
    WhenTheSecureAddressFails();
    FailedLoads();
    TheAddressATabMovedTo();
    NoExceptions();
}
