// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What NeonNet does with the web requests of a tab: cancelling advertising and tracking requests,
// trimming the Referer sent to another site, taking tracking parameters out of addresses and
// HTTPS-only mode. The module only decides: the caller says what it knows about a request and carries
// the answer out. Which hosts are one site, and the site exceptions, come from sites.h.
#pragma once
#include <functional>
#include <set>
#include <string>

namespace webrules {

// ---- block list

// Reads the list of advertising and tracking hosts, one a line ('#' starts a comment line). `read`
// puts the whole text into its argument, or returns false: a later call then tries again. The first
// list read stays for good, and `read` is not asked again.
// Any thread: calls wait for each other.
void LoadBlocklist(const std::function<bool(std::string& text)>& read);
bool BlocklistReady();   // any thread

// ---- a request a page makes (any thread: NeonNet asks on the IO thread)

// What a decision may need to know and costs something to find out. Asked on the calling thread, and
// only when the answer depends on it: most requests need neither.
class RequestFacts {
public:
    virtual std::string PageAddress() = 0;   // of the main frame; empty when there is none
    virtual std::string Referrer() = 0;
protected:
    ~RequestFacts() = default;
};

// What the user has switched on.
struct Protections {
    bool blockAds = false, blockTrackers = false, trimReferrer = false;
};

struct Verdict {
    enum Action { Allow, Block, TrimReferrer };
    Action action = Allow;
    bool tracker = false;   // Block: a tracker, not an advertisement
    std::string host;       // Block: the listed host that was asked for
    std::string referrer;   // TrimReferrer: what to send instead
};

// A request is blocked when its host or a parent domain is listed, blocking of that kind is on, it is
// not a navigation, the page that makes it is not one of NeonNet's and belongs to another site, and
// that site is not an exception. A request that is not blocked, and goes to another site than its
// referrer, may only tell that site's origin. Nothing is blocked before the block list is ready, and
// only http and https requests are looked at.
Verdict CheckRequest(const std::string& address, bool navigation, const Protections& on, RequestFacts& facts);

// ---- tracking parameters (any thread)

struct Cleaned {
    std::wstring address;   // as given when nothing was removed
    int removed = 0;        // parameters taken out
};

// Takes the parameters that only follow the user (utm_*, fbclid, gclid ...) out of an http or https
// address. Site exceptions are not looked at: this is also "Copy clean link".
Cleaned StripTrackingParams(const std::wstring& address);

// ---- a page about to be loaded in a tab

// A main frame navigation, and what the user has switched on.
struct Navigation {
    const std::wstring& address;
    bool get = false;   // a GET: only that can be started again from its address
    bool stripTracking = false, httpsOnly = false;
};

// Cancel the navigation and load `address` instead; empty: let it go on.
struct Redirect {
    std::wstring address;
    int removed = 0;   // tracking parameters taken out
};

// HTTPS-only mode's memory of one tab: the https address it is trying instead of an http one. It
// belongs to the thread that uses it (NeonNet's tabs: the UI thread).
class HttpsUpgrade {
public:
    // The load of `address` failed. True when that was the https address being tried (the same host
    // and port): `asked` gets the http address the user asked for, and the attempt is forgotten.
    bool Failed(const std::wstring& address, std::wstring& asked);
private:
    friend Redirect CheckNavigation(const Navigation&, const std::set<std::wstring>&, HttpsUpgrade&);
    std::wstring from_, to_;
};

// Tracking parameters go first (not on a site that is an exception of tracker blocking). Otherwise
// HTTPS-only mode may send an http address to https, unless its host cannot have a certificate (this
// computer, the local network, an address literal, a single word) or is in `plainHosts`, those the
// user chose to open over plain http. Reads nothing but its arguments and the site exceptions: the
// thread is the one `plainHosts` and `tab` belong to.
Redirect CheckNavigation(const Navigation& navigation, const std::set<std::wstring>& plainHosts, HttpsUpgrade& tab);

// ---- a page that failed to load

// What a failed main frame load shows, and what the tab remembers about it.
struct LoadFailure {
    enum Kind { Error, HttpsWarning, CertWarning };
    Kind kind = Error;
    std::wstring warnedKey;   // the tab's "do not ask again" key: "http|" + host, "cert|" + host:port; empty for none
    std::wstring shown;       // the address the page is about; the tab keeps it as its errorUrl
};

// `certError` says the code is a certificate error (the caller knows CEF's codes). An HTTPS-only
// attempt that failed comes first: it explains the failure better than the certificate would.
LoadFailure OnLoadFailure(HttpsUpgrade& tab, const std::wstring& url, bool certError);

// ---- a tab that moved to another address

// What the tab should do with a new address, and the failure it should still remember.
struct AddressVisit {
    bool clearIcon = false;     // another site: the old icon does not belong to this page
    bool recordVisit = false;   // the address goes into the history (the failure page does not)
    bool errorPending = false;  // the failure survives the page that shows it, and ends after that
    std::wstring errorUrl;      // what it was about; empty once it has ended
};

// `from` is the address the tab showed before, `to` the one it is on now.
AddressVisit AddressChanged(const std::wstring& from, const std::wstring& to, bool errorPending, const std::wstring& errorUrl);

}  // namespace webrules
