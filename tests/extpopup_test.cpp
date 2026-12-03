// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extpopup module (src/extpopup.h). Run with: build.ps1 -Test

#include "extpopup.h"
#include "test.h"
#include <cctype>
#include <cstring>
#include <string>

namespace {

bool RectEq(const extpopup::Rect& a, const extpopup::Rect& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

void PlaceNormalAndAnchorRight() {
    const extpopup::Rect bounds{0, 80, 1280, 800};
    const extpopup::Rect r = extpopup::Place(bounds, 1200, 400, 300, 96);
    CHECK(RectEq(r, {800, 80, 1200, 380}));
}

void PlaceSizeClampsAndDpi() {
    const extpopup::Rect bounds{0, 0, 2000, 2000};

    // 96 DPI: min 25x25, max 800x600.
    CHECK(RectEq(extpopup::Place(bounds, 1000, 10, 15, 96), {975, 0, 1000, 25}));
    CHECK(RectEq(extpopup::Place(bounds, 1000, 900, 700, 96), {200, 0, 1000, 600}));

    // 144 DPI (1.5x): min 38x38, max 1200x900.
    CHECK(RectEq(extpopup::Place(bounds, 1500, 10, 10, 144), {1462, 0, 1500, 38}));
    CHECK(RectEq(extpopup::Place(bounds, 1500, 1500, 1200, 144), {300, 0, 1500, 900}));

    // 192 DPI (2x): min 50x50, max 1600x1200.
    CHECK(RectEq(extpopup::Place(bounds, 1800, 20, 20, 192), {1750, 0, 1800, 50}));
    CHECK(RectEq(extpopup::Place(bounds, 1800, 1800, 1500, 192), {200, 0, 1800, 1200}));
}

void PlaceTooWideOrTallForBounds() {
    // 500x400 bounds at 96 DPI -> 8 DIP margin on every side leaves 484x384.
    const extpopup::Rect bounds{100, 50, 600, 450};
    const extpopup::Rect r = extpopup::Place(bounds, 590, 700, 550, 96);
    CHECK(r.right - r.left == 484);
    CHECK(r.bottom - r.top == 384);
    CHECK(r.left >= bounds.left && r.right <= bounds.right);
    CHECK(r.top >= bounds.top && r.bottom <= bounds.bottom);
}

void PlaceClampedToLeftAndRightEdges() {
    const extpopup::Rect bounds{100, 50, 1100, 750};

    // Anchor near the left edge: panel is shifted right so left == bounds.left.
    const extpopup::Rect leftEdge = extpopup::Place(bounds, 150, 300, 200, 96);
    CHECK(RectEq(leftEdge, {100, 50, 400, 250}));

    // Anchor past the right edge: panel is shifted left so right == bounds.right.
    const extpopup::Rect rightEdge = extpopup::Place(bounds, 1200, 300, 200, 96);
    CHECK(RectEq(rightEdge, {800, 50, 1100, 250}));
}

void PlaceTinyBoundsAndUnknownDefault() {
    // Tiny bounds smaller than min (25x25 at 96 DPI) returns bounds itself.
    const extpopup::Rect tiny{10, 20, 30, 35};
    CHECK(RectEq(extpopup::Place(tiny, 25, 320, 240, 96), tiny));

    // Unknown size (0, 0) uses 320x240 DIP default.
    const extpopup::Rect bounds{0, 0, 1280, 800};
    CHECK(RectEq(extpopup::Place(bounds, 1000, 0, 0, 96), {680, 0, 1000, 240}));
    CHECK(RectEq(extpopup::Place(bounds, 1000, 0, 0, 144), {520, 0, 1000, 360}));
}

void DecideAllRequests() {
    using extpopup::Decide;
    using extpopup::Request;
    CHECK(Decide(L"", L"ext-a") == Request::Open);
    CHECK(Decide(L"ext-a", L"ext-a") == Request::Close);
    CHECK(Decide(L"ext-a", L"ext-b") == Request::Switch);
}

void ReactAllEvents() {
    using extpopup::Event;
    using extpopup::React;
    using extpopup::Reaction;
    CHECK(React(Event::WindowResized) == Reaction::Reposition);
    CHECK(React(Event::WindowMoved) == Reaction::Reposition);
    CHECK(React(Event::ClickOutside) == Reaction::Close);
    CHECK(React(Event::Escape) == Reaction::Close);
    CHECK(React(Event::TabSelected) == Reaction::Close);
    CHECK(React(Event::TabNavigated) == Reaction::Close);
    CHECK(React(Event::TabClosed) == Reaction::Close);
    CHECK(React(Event::WindowMinimized) == Reaction::Close);
    CHECK(React(Event::PageClosedItself) == Reaction::Close);
    CHECK(React(Event::ExtensionRemoved) == Reaction::Close);
}

void PopupScriptSanity() {
    const char* raw = extpopup::PopupScript();
    CHECK(raw != nullptr);
    const std::string s(raw);
    CHECK(!s.empty());
    CHECK(s.find("lastFocusedWindow") != std::string::npos);
    CHECK(s.find("currentWindow") != std::string::npos);
    CHECK(s.find("__nnExtPopupSize") != std::string::npos);
    CHECK(s.size() >= 5 && s.compare(s.size() - 5, 5, "})();") == 0);

    std::string lower = s;
    for (char& ch : lower) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    CHECK(lower.find("</script") == std::string::npos);
}

const std::wstring A = L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", B = L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

void SessionOpensSwitchesAndClosesOnTheSameButton() {
    extpopup::Session s;
    const extpopup::Rect bounds{0, 80, 1280, 800};
    extpopup::Plan p = s.Request(A, 1200, bounds, 96);
    CHECK(p.open && !p.close && !p.move);
    CHECK(RectEq(p.rect, extpopup::Place(bounds, 1200, 0, 0, 96)));
    CHECK(s.OpenId() == A);

    p = s.Request(B, 1180, bounds, 96);   // another extension: the first one goes, the second opens
    CHECK(p.close && p.open);
    CHECK(s.OpenId() == B);

    p = s.Request(B, 1180, bounds, 96);   // the same button again closes it
    CHECK(p.close && !p.open);
    CHECK(s.OpenId().empty());

    p = s.Request(A, 1200, bounds, 96);   // and the next request opens fresh, without a stale size
    CHECK(p.open && !p.close);
}

void SessionFollowsTheSizeTheExtensionAsksFor() {
    extpopup::Session s;
    const extpopup::Rect bounds{0, 80, 1280, 800};
    CHECK(!s.Resize(400, 300, bounds, 96).move);   // nothing open: nothing to move
    s.Request(A, 1200, bounds, 96);
    extpopup::Plan p = s.Resize(400, 300, bounds, 96);
    CHECK(p.move && !p.open && !p.close);
    CHECK(RectEq(p.rect, extpopup::Place(bounds, 1200, 400, 300, 96)));
    CHECK(!s.Resize(400, 300, bounds, 96).move);   // the same size again: no move
}

void SessionEvents() {
    extpopup::Session s;
    const extpopup::Rect bounds{0, 80, 1280, 800};
    CHECK(!s.On(extpopup::Event::Escape, bounds, 96).close);   // nothing open
    s.Request(A, 1200, bounds, 96);
    CHECK(!s.On(extpopup::Event::WindowResized, bounds, 96).move);   // same window: the place did not change
    const extpopup::Rect smaller{0, 80, 900, 700};
    extpopup::Plan p = s.On(extpopup::Event::WindowResized, smaller, 96);
    CHECK(p.move && !p.close);
    CHECK(RectEq(p.rect, extpopup::Place(smaller, 1200, 0, 0, 96)));
    p = s.On(extpopup::Event::ClickOutside, bounds, 96);
    CHECK(p.close && !p.move);
    CHECK(s.OpenId().empty());
    CHECK(!s.On(extpopup::Event::ClickOutside, bounds, 96).close);   // closed already
}

void SessionClosedByItself() {
    extpopup::Session s;
    const extpopup::Rect bounds{0, 80, 1280, 800};
    s.Request(A, 1200, bounds, 96);
    s.Closed();   // the page called window.close(), or the panel could not be made
    CHECK(s.OpenId().empty());
    const extpopup::Plan p = s.Request(A, 1200, bounds, 96);
    CHECK(p.open && !p.close);   // nothing is left to close
}

void PopupScriptNamesThePageItWasOpenedFor() {
    const std::string s = extpopup::PopupScriptFor("https://example.com/a?b=\"c\"&d=<e>\\");
    CHECK(s.rfind("window.__nnExtPopupPage=\"", 0) == 0);
    CHECK(s.find("\\\"c\\\"") != std::string::npos);                 // a quote in the address cannot end the string
    CHECK(s.find("\\u003c") != std::string::npos && s.find("<e>") == std::string::npos);
    CHECK(s.find("\\\\\";") != std::string::npos);                    // a trailing backslash is escaped
    CHECK(s.find(extpopup::PopupScript()) != std::string::npos);     // and the script follows it
    CHECK(extpopup::PopupScriptFor("").rfind("window.__nnExtPopupPage=\"\";", 0) == 0);
}

}  // namespace

void ExtpopupTests() {
    PopupScriptNamesThePageItWasOpenedFor();
    SessionOpensSwitchesAndClosesOnTheSameButton();
    SessionFollowsTheSizeTheExtensionAsksFor();
    SessionEvents();
    SessionClosedByItself();
    PlaceNormalAndAnchorRight();
    PlaceSizeClampsAndDpi();
    PlaceTooWideOrTallForBounds();
    PlaceClampedToLeftAndRightEdges();
    PlaceTinyBoundsAndUnknownDefault();
    DecideAllRequests();
    ReactAllEvents();
    PopupScriptSanity();
}
