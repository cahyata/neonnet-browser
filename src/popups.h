// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What happens to a new window a page asks for, and to a web page that tries to take its window to
// one of NeonNet's own pages (see docs/ARCHITECTURE.md, "New windows and own pages"). The rules
// used to sit in the handlers of Client in main.cpp; now the facts go in and a decision comes out.
//
// main.cpp still looks things up (IsOwnPageAddress(), OriginOf(), the "popups" site permission) and
// carries the answer out (CreateTab(), LaunchIncognito(), ShowNotice(), the tab strip, ChildInfo(),
// BrowserSettings()).
#pragma once
#include <string>

namespace popups {

// The window, the page and the request, as main.cpp sees them.
struct Facts {
    bool fromUi = false;               // IsUiBrowser(): the toolbar, the performance panel, DevTools
    bool closing = false;              // g.closing
    bool ownOpener = false;            // the opener frame is one of NeonNet's own pages
    bool targetIsOwnPage = false;      // IsOwnPageAddress(targetUrl)
    bool openerIsWaPanel = false;      // IsWaPanel(): the opener is the WhatsApp panel
    std::wstring targetUrl;            // the address the window was asked for
    bool offTheRecord = false;         // the disposition is CEF_WOD_OFF_THE_RECORD
    bool thisWindowIncognito = false;  // g.incognito
    bool openerPopupsBlocked = false;  // the opener's origin has "popups" set to BLOCK
    std::wstring openerHost;           // that origin's host, upper-cased; only read for the notice
};

enum class Decision {
    Refuse,            // the window does not open
    OpenTab,           // the window does not open; url opens as a foreground tab instead
    LaunchIncognito,   // the window does not open; url opens in a new incognito window
    RefuseWithNotice,  // the window does not open; notice is shown
    HostAsTab,         // the window is kept, and hosted as a new tab
};

struct Popup {
    Decision decision = Decision::Refuse;
    std::wstring url;       // OpenTab, LaunchIncognito: the address to open
    std::wstring notice;    // RefuseWithNotice: "POP-UP BLOCKED: <host>"
    bool webOpened = false; // HostAsTab: the web opened the tab, not one of NeonNet's own pages
};

// OnBeforePopup(): what becomes of the window the page asks for. The checks run in order: the
// chrome UI and a closing window refuse; a web page may not open one of NeonNet's own pages; the
// WhatsApp panel opens a web address as a tab; an off-the-record window opens incognito; an origin
// that blocks pop-ups gets a notice; otherwise the popup is kept and hosted as a tab.
Popup ForPopup(const Facts& facts);

// OnBeforeBrowse(): the page shown and the address it asks for.
struct Browse {
    bool targetIsOwnPage = false;  // IsOwnPageAddress(targetUrl)
    bool openerIsOwnPage = false;  // IsOwnPageAddress(fromUrl)
    std::wstring fromUrl;          // frame->GetURL()
    bool directOrHistory = false;  // the transition is a direct load or forward/back
    bool webOpened = false;        // Tab::webOpened: the web opened this tab
    bool redirect = false;         // a server redirected the load here
};

// True when the load is refused: a web page may not take its window to one of NeonNet's own pages,
// but a blank tab is allowed to until the web has opened it, and a direct load or going back or
// forward is allowed too. A server redirect to one of them is always refused: the web chose that
// address, even when the load it answers was typed or started on one of NeonNet's pages, and NeonNet's
// own pages never redirect.
bool RefuseBrowse(const Browse& browse);

// OnOpenURLFromTab(): true when the open is refused, for the same rule.
bool RefuseOpenFromWeb(bool openerIsOwnPage, bool targetIsOwnPage);

}  // namespace popups
