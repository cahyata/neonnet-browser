// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "popups.h"

namespace popups {

namespace {

bool IsWebAddress(const std::wstring& url) {
    return url.rfind(L"http://", 0) == 0 || url.rfind(L"https://", 0) == 0;
}

}  // namespace

Popup ForPopup(const Facts& f) {
    Popup p;
    // the chrome UI never opens popups, and neither does a window that is closing
    if (f.fromUi || f.closing) return p;
    // a web page may not open one of NeonNet's own pages in a window of its own
    if (!f.ownOpener && f.targetIsOwnPage) return p;
    if (f.openerIsWaPanel) {
        if (!f.targetUrl.empty() && IsWebAddress(f.targetUrl)) {
            p.decision = Decision::OpenTab;
            p.url = f.targetUrl;
        }
        return p;
    }
    if (f.offTheRecord) {
        if (!f.targetUrl.empty() && IsWebAddress(f.targetUrl)) {
            p.decision = f.thisWindowIncognito ? Decision::OpenTab : Decision::LaunchIncognito;
            p.url = f.targetUrl;
        }
        return p;
    }
    if (f.openerPopupsBlocked) {
        p.decision = Decision::RefuseWithNotice;
        p.notice = L"POP-UP BLOCKED: " + f.openerHost;
        return p;
    }
    // Keep the popup (so window.opener works for logins) but host it as a new tab.
    p.decision = Decision::HostAsTab;
    p.url = f.targetUrl;
    p.webOpened = !f.ownOpener;
    return p;
}

bool RefuseBrowse(const Browse& b) {
    if (!b.targetIsOwnPage) return false;
    if (b.redirect) return true;
    if (b.directOrHistory) return false;
    const bool blank = b.fromUrl.empty() || b.fromUrl == L"about:blank";
    return !b.openerIsOwnPage && (!blank || b.webOpened);
}

bool RefuseOpenFromWeb(bool openerIsOwnPage, bool targetIsOwnPage) {
    return !openerIsOwnPage && targetIsOwnPage;
}

}  // namespace popups
