// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the rules for a new window and for a web page's move to one of NeonNet's own pages
// (popups.h), through its interface: no CEF, no window.
// Run with: build.ps1 -Test
#include "popups.h"
#include "test.h"
#include <string>

namespace {

using popups::Decision;

// A window asked for by a web page on https://example.com.
popups::Facts Asked() {
    popups::Facts f;
    f.targetUrl = L"https://other.example/";
    return f;
}

// A load of one of NeonNet's own pages, asked for by a web page.
popups::Browse AskedForOwnPage() {
    popups::Browse b;
    b.targetIsOwnPage = true;
    b.fromUrl = L"https://example.com/";
    return b;
}

void TheChromeUiAndAClosingWindowRefuse() {
    popups::Popup p = popups::ForPopup(Asked());
    CHECK(p.decision == Decision::HostAsTab);   // the facts of a plain web popup

    popups::Facts f = Asked();
    f.fromUi = true;
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.url.empty() && p.notice.empty() && !p.webOpened);

    // nothing below the first check is reached, however much else is set
    f.openerIsWaPanel = true;
    f.offTheRecord = true;
    f.openerPopupsBlocked = true;
    f.ownOpener = true;
    f.targetIsOwnPage = true;
    CHECK(popups::ForPopup(f).decision == Decision::Refuse);

    f = Asked();
    f.closing = true;
    f.openerIsWaPanel = true;   // closing wins over the WhatsApp panel
    f.targetUrl = L"https://other.example/";
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.url.empty());

    f = Asked();
    f.closing = true;
    f.offTheRecord = true;
    CHECK(popups::ForPopup(f).decision == Decision::Refuse);
}

void AWebPageCannotOpenAnOwnPage() {
    popups::Facts f = Asked();
    f.targetIsOwnPage = true;
    f.targetUrl = L"https://neonnet.ui/settings.html";
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.url.empty());

    // the own-page rule comes before the WhatsApp panel and the blocked origin
    f.openerIsWaPanel = true;
    CHECK(popups::ForPopup(f).decision == Decision::Refuse);
    f.openerIsWaPanel = false;
    f.openerPopupsBlocked = true;
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.notice.empty());   // no notice for it

    // one of NeonNet's own pages may open one
    f = Asked();
    f.ownOpener = true;
    f.targetIsOwnPage = true;
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::HostAsTab && p.url == f.targetUrl && !p.webOpened);
}

void TheWhatsAppPanelOpensAWebAddressAsATab() {
    popups::Facts f = Asked();
    f.openerIsWaPanel = true;
    f.targetUrl = L"http://other.example/";
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::OpenTab && p.url == L"http://other.example/");

    f.targetUrl = L"https://other.example/path?q=1";
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::OpenTab && p.url == L"https://other.example/path?q=1");

    // anything else opens nothing, and the popup is never kept
    const wchar_t* notWeb[] = { L"neonnet.ui/settings.html", L"about:blank", L"mailto:me@example.com",
                                L"javascript:alert(1)", L"file:///C:/x.html" };
    for (const wchar_t* url : notWeb) {
        f.targetUrl = url;
        p = popups::ForPopup(f);
        CHECK(p.decision == Decision::Refuse && p.url.empty());
    }
    f.targetUrl.clear();
    CHECK(popups::ForPopup(f).decision == Decision::Refuse);

    // the panel comes before the incognito choice and the blocked origin
    f = Asked();
    f.openerIsWaPanel = true;
    f.offTheRecord = true;
    CHECK(popups::ForPopup(f).decision == Decision::OpenTab);
    f.offTheRecord = false;
    f.openerPopupsBlocked = true;
    CHECK(popups::ForPopup(f).decision == Decision::OpenTab);
}

void AnOffTheRecordWindowOpensOnlyWebAddresses() {
    popups::Facts f = Asked();
    f.offTheRecord = true;
    f.targetUrl = L"file:///C:/secret.txt";
    CHECK(popups::ForPopup(f).decision == Decision::Refuse);

    f.targetUrl = L"javascript:alert(1)";
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.url.empty());

    f.targetUrl = L"https://example.com/";
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::LaunchIncognito && p.url == L"https://example.com/");

    f.thisWindowIncognito = true;
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::OpenTab && p.url == L"https://example.com/");
}

void AnOffTheRecordWindowOpensIncognito() {
    popups::Facts f = Asked();
    f.offTheRecord = true;
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::LaunchIncognito && p.url == f.targetUrl && p.notice.empty());

    f.thisWindowIncognito = true;   // already incognito: a tab is enough
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::OpenTab && p.url == f.targetUrl);

    f.targetUrl.clear();            // nothing to open, but the popup is refused all the same
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::Refuse && p.url.empty());

    f = Asked();
    f.offTheRecord = true;
    f.openerPopupsBlocked = true;   // the incognito choice comes first
    CHECK(popups::ForPopup(f).decision == Decision::LaunchIncognito);
}

void APopupBlockedOriginIsRefusedWithANotice() {
    popups::Facts f = Asked();
    f.openerPopupsBlocked = true;
    f.openerHost = L"EXAMPLE.COM";
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::RefuseWithNotice);
    CHECK(p.notice == L"POP-UP BLOCKED: EXAMPLE.COM");
    CHECK(p.url.empty());

    f.ownOpener = true;   // the notice is shown for a blocked origin whatever opened it
    CHECK(popups::ForPopup(f).notice == L"POP-UP BLOCKED: EXAMPLE.COM");
}

void OtherwiseThePopupIsHostedAsATab() {
    popups::Facts f = Asked();
    popups::Popup p = popups::ForPopup(f);
    CHECK(p.decision == Decision::HostAsTab);
    CHECK(p.url == L"https://other.example/" && p.webOpened && p.notice.empty());

    f.ownOpener = true;   // opened by one of NeonNet's own pages, so not by the web
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::HostAsTab && !p.webOpened);

    f.targetUrl = L"about:blank";   // still a tab of its own
    p = popups::ForPopup(f);
    CHECK(p.decision == Decision::HostAsTab && p.url == L"about:blank");
}

void BrowseRefusesOwnPagesForTheWeb() {
    popups::Browse b;
    CHECK(!popups::RefuseBrowse(b));   // any other address

    b = AskedForOwnPage();
    CHECK(popups::RefuseBrowse(b));    // a web page may not take its window there

    b.directOrHistory = true;          // what NeonNet loads itself, and back or forward, may
    CHECK(!popups::RefuseBrowse(b));

    b = AskedForOwnPage();
    b.fromUrl.clear();                 // a blank tab is allowed to, until the web opened it
    CHECK(!popups::RefuseBrowse(b));
    b.fromUrl = L"about:blank";
    CHECK(!popups::RefuseBrowse(b));
    b.webOpened = true;
    CHECK(popups::RefuseBrowse(b));
    b.fromUrl.clear();
    CHECK(popups::RefuseBrowse(b));

    b = AskedForOwnPage();
    b.openerIsOwnPage = true;          // one of NeonNet's own pages may
    CHECK(!popups::RefuseBrowse(b));
    b.webOpened = true;
    CHECK(!popups::RefuseBrowse(b));

    b = AskedForOwnPage();
    b.fromUrl = L"about:blank";
    b.directOrHistory = true;
    CHECK(!popups::RefuseBrowse(b));

    // a server redirect to one of NeonNet's pages, even on a typed load or from one of its pages
    b = AskedForOwnPage();
    b.redirect = true;
    CHECK(popups::RefuseBrowse(b));
    b.directOrHistory = true;
    CHECK(popups::RefuseBrowse(b));
    b.openerIsOwnPage = true;
    b.fromUrl = L"https://neonnet.ui/newtab.html";
    CHECK(popups::RefuseBrowse(b));
    b.fromUrl.clear();
    CHECK(popups::RefuseBrowse(b));
    b.targetIsOwnPage = false;         // a redirect anywhere else is not this module's business
    CHECK(!popups::RefuseBrowse(b));
}

void OpenFromTabRefusesOwnPagesForTheWeb() {
    CHECK(popups::RefuseOpenFromWeb(false, true));
    CHECK(!popups::RefuseOpenFromWeb(true, true));
    CHECK(!popups::RefuseOpenFromWeb(false, false));
    CHECK(!popups::RefuseOpenFromWeb(true, false));
}

}  // namespace

void PopupsTests() {
    TheChromeUiAndAClosingWindowRefuse();
    AWebPageCannotOpenAnOwnPage();
    TheWhatsAppPanelOpensAWebAddressAsATab();
    AnOffTheRecordWindowOpensIncognito();
    AnOffTheRecordWindowOpensOnlyWebAddresses();
    APopupBlockedOriginIsRefusedWithANotice();
    OtherwiseThePopupIsHostedAsATab();
    BrowseRefusesOwnPagesForTheWeb();
    OpenFromTabRefusesOwnPagesForTheWeb();
}
