// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the right-click menu module (ctxmenu.h) through its interface: no CEF and no window.
// Run with: build.ps1 -Test
#include "ctxmenu.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

using ctxmenu::Action;
using ctxmenu::Facts;
using ctxmenu::Id;
using ctxmenu::Item;
using ctxmenu::Media;
using ctxmenu::Plan;

// The items as one line, in display order: a separator is "-", anything else its label.
std::wstring Shown(const std::vector<Item>& items) {
    std::wstring line;
    for (const Item& item : items) {
        if (!line.empty()) line += L" | ";
        line += item.separator ? L"-" : item.label;
    }
    return line;
}

Facts Page() {
    Facts facts;
    facts.page = true;
    facts.engineName = L"Google";
    facts.pageUrl = L"https://example.com/page";
    return facts;
}

Facts Link(const wchar_t* url) {
    Facts facts;
    facts.link = true;
    facts.linkUrl = url;
    return facts;
}

// A plain page click: Chromium's menu with View page source and Inspect below it.
void APlainPage() {
    Plan plan = ctxmenu::For(Page());
    CHECK(plan.top.empty());
    CHECK(Shown(plan.bottom) == L"View page source | Inspect");
    CHECK(plan.bottom.size() == 2 && plan.bottom[0].id == Id::ViewSource && plan.bottom[1].id == Id::Inspect);
    CHECK(plan.separatorWhenNotEmpty);
}

// A click that is not on a page (a frame, an image inside a link, ...) gets no View page source.
void ViewPageSourceIsForAPlainPageOnly() {
    Plan plan = ctxmenu::For(Facts{});
    CHECK(plan.top.empty());
    CHECK(Shown(plan.bottom) == L"Inspect");

    Facts facts = Page();
    facts.page = false;
    CHECK(Shown(ctxmenu::For(facts).bottom) == L"Inspect");

    facts = Page();
    facts.link = true;
    facts.linkUrl = L"https://example.com/";
    CHECK(Shown(ctxmenu::For(facts).bottom) == L"Inspect");

    facts = Page();
    facts.media = true;
    facts.mediaKind = Media::Image;
    facts.sourceUrl = L"https://example.com/i.png";
    CHECK(Shown(ctxmenu::For(facts).bottom) == L"Inspect");

    facts = Page();
    facts.selection = true;
    facts.selectionText = L"cat";
    CHECK(Shown(ctxmenu::For(facts).bottom) == L"Inspect");

    facts = Page();
    facts.editable = true;
    CHECK(Shown(ctxmenu::For(facts).bottom) == L"Inspect");
}

void ALinkInANormalWindow() {
    Facts facts = Page();
    facts.link = true;
    facts.linkUrl = L"https://example.com/a?b=1";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Open link in new tab | Open link in incognito window | Copy clean link | -");
    CHECK(plan.top.size() == 4 && plan.top[0].id == Id::OpenLinkTab && plan.top[1].id == Id::OpenLinkIncognito &&
          plan.top[2].id == Id::CopyCleanLink && plan.top[3].separator);
    CHECK(Shown(plan.bottom) == L"Inspect");
}

void ALinkInAnIncognitoWindow() {
    Facts facts = Page();
    facts.link = true;
    facts.linkUrl = L"http://example.com/";
    facts.incognitoWindow = true;
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Open link in new tab | Copy clean link | -");
    CHECK(plan.top.size() == 3 && plan.top[1].id == Id::CopyCleanLink && plan.top[2].separator);
}

void ANonHttpLink() {
    Facts facts = Page();
    facts.link = true;
    facts.linkUrl = L"ftp://example.com/file";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Open link in new tab | -");
    CHECK(plan.top.size() == 2 && plan.top[0].id == Id::OpenLinkTab && plan.top[1].separator);

    facts.linkUrl = L"mailto:me@example.com";
    CHECK(Shown(ctxmenu::For(facts).top) == L"Open link in new tab | -");

    facts.linkUrl = L"https://example.com/";
    CHECK(Shown(ctxmenu::For(facts).top) ==
          L"Open link in new tab | Open link in incognito window | Copy clean link | -");
}

void AnImageWithAnHttpSource() {
    Facts facts = Page();
    facts.media = true;
    facts.mediaKind = Media::Image;
    facts.sourceUrl = L"https://cdn.example.com/i.png";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Open image in new tab | -");
    CHECK(plan.top.size() == 2 && plan.top[0].id == Id::OpenImageTab && plan.top[1].separator);
    CHECK(Shown(plan.bottom) == L"Inspect");
}

void MediaWithANonHttpSourceOffersNothing() {
    Facts facts = Page();
    facts.media = true;
    facts.mediaKind = Media::Image;
    facts.sourceUrl = L"data:image/png;base64,AAAA";
    CHECK(ctxmenu::For(facts).top.empty());

    facts.mediaKind = Media::Video;
    facts.sourceUrl = L"blob:https://example.com/1234";
    CHECK(ctxmenu::For(facts).top.empty());

    facts.mediaKind = Media::Audio;
    facts.sourceUrl = L"file:///C:/music.mp3";
    CHECK(ctxmenu::For(facts).top.empty());

    facts.mediaKind = Media::None;
    facts.sourceUrl = L"https://example.com/";
    CHECK(ctxmenu::For(facts).top.empty());
}

void VideoAndAudioWithAnHttpSource() {
    Facts facts = Page();
    facts.media = true;
    facts.mediaKind = Media::Video;
    facts.sourceUrl = L"https://cdn.example.com/v.mp4";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Open in system player | -");
    CHECK(plan.top.size() == 2 && plan.top[0].id == Id::OpenPlayer && plan.top[1].separator);

    facts.mediaKind = Media::Audio;
    facts.sourceUrl = L"http://cdn.example.com/a.mp3";
    CHECK(Shown(ctxmenu::For(facts).top) == L"Open in system player | -");
}

void AShortSelection() {
    Facts facts = Page();
    facts.selection = true;
    facts.selectionText = L"hello world";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) == L"Search Google for \"hello world\" | -");
    CHECK(plan.top.size() == 2 && plan.top[0].id == Id::SearchSelection && plan.top[1].separator);
    CHECK(Shown(plan.bottom) == L"Inspect");
}

void ALongSelectionIsShortened() {
    Facts facts = Page();
    facts.selection = true;
    facts.selectionText = L"abcdefghijklmnopqrstuvwxyz0123";   // 30 characters
    CHECK(Shown(ctxmenu::For(facts).top) == L"Search Google for \"abcdefghijklmnopqrstuvwxyz0\x2026\" | -");

    facts.selectionText = L"abcdefghijklmnopqrstuvwxyz01";   // 28: still whole
    CHECK(Shown(ctxmenu::For(facts).top) == L"Search Google for \"abcdefghijklmnopqrstuvwxyz01\" | -");

    facts.selectionText = L"abcdefghijklmnopqrstuvwxyz012";   // 29: 27 and an ellipsis
    CHECK(Shown(ctxmenu::For(facts).top) == L"Search Google for \"abcdefghijklmnopqrstuvwxyz0\x2026\" | -");
}

void ASelectionOnManyLinesIsOneLine() {
    Facts facts = Page();
    facts.selection = true;
    facts.selectionText = L"a\r\nb\tc";
    CHECK(Shown(ctxmenu::For(facts).top) == L"Search Google for \"a  b c\" | -");

    // Shortened after the line breaks became spaces, not before.
    facts.selectionText = L"one two three four five six seven";   // 33 characters
    CHECK(Shown(ctxmenu::For(facts).top) == L"Search Google for \"one two three four five six\x2026\" | -");
}

void NoSearchWithoutASelection() {
    Facts facts = Page();
    facts.selection = true;   // the flag, but no text
    CHECK(ctxmenu::For(facts).top.empty());

    facts = Page();
    facts.selection = false;
    facts.selectionText = L"cat";   // text, but no selection flag
    CHECK(ctxmenu::For(facts).top.empty());
}

void SelectionAboveLinkAboveMedia() {
    Facts facts = Page();
    facts.selection = true;
    facts.selectionText = L"cat";
    facts.link = true;
    facts.linkUrl = L"https://example.com/";
    facts.media = true;
    facts.mediaKind = Media::Image;
    facts.sourceUrl = L"https://example.com/i.png";
    Plan plan = ctxmenu::For(facts);
    CHECK(Shown(plan.top) ==
          L"Search Google for \"cat\" | - | Open link in new tab | Open link in incognito window | Copy clean link | - | "
          L"Open image in new tab | -");
    CHECK(Shown(plan.bottom) == L"Inspect");
}

void AnEditableFieldGetsNoNeonNetItems() {
    Facts facts = Page();
    facts.editable = true;
    Plan plan = ctxmenu::For(facts);
    CHECK(plan.top.empty());
    CHECK(Shown(plan.bottom) == L"Inspect");
}

void OpenLinkCommands() {
    Facts facts = Link(L"https://example.com/x");
    Action action = ctxmenu::Command(Id::OpenLinkTab, facts);
    CHECK(action.handled && action.action == Id::OpenLinkTab && action.url == L"https://example.com/x");

    facts.linkUrl = L"http://example.com/";
    CHECK(ctxmenu::Command(Id::OpenLinkTab, facts).url == L"http://example.com/");

    facts.linkUrl = L"ftp://example.com/file";
    action = ctxmenu::Command(Id::OpenLinkTab, facts);
    CHECK(action.handled && action.action == Id::OpenLinkTab && action.url.empty());

    facts.linkUrl.clear();
    action = ctxmenu::Command(Id::OpenLinkTab, facts);
    CHECK(action.handled && action.url.empty());

    facts.linkUrl = L"https://example.com/x";
    action = ctxmenu::Command(Id::OpenLinkIncognito, facts);
    CHECK(action.handled && action.action == Id::OpenLinkIncognito && action.url == L"https://example.com/x");

    facts.linkUrl = L"mailto:me@example.com";
    action = ctxmenu::Command(Id::OpenLinkIncognito, facts);
    CHECK(action.handled && action.url.empty());

    facts.linkUrl = L"https://example.com/x";
    action = ctxmenu::Command(Id::CopyCleanLink, facts);
    CHECK(action.handled && action.action == Id::CopyCleanLink && action.url == L"https://example.com/x");

    facts.linkUrl = L"javascript:alert(1)";
    action = ctxmenu::Command(Id::CopyCleanLink, facts);
    CHECK(action.handled && action.url.empty());
}

void AWebPageCannotOpenNeonNetPages() {
    Facts facts = Link(L"https://neonnet.ui/warning.html?kind=http");
    facts.linkIsOwnPage = true;   // on a web page: only the copy item is left
    Plan plan = ctxmenu::For(facts);
    CHECK(plan.top.size() == 2 && plan.top[0].id == Id::CopyCleanLink && plan.top[1].separator);
    CHECK(ctxmenu::Command(Id::OpenLinkTab, facts).url.empty());
    CHECK(ctxmenu::Command(Id::OpenLinkIncognito, facts).url.empty());
    CHECK(ctxmenu::Command(Id::CopyCleanLink, facts).url == facts.linkUrl);

    facts.fromOwnPage = true;     // one of NeonNet's own pages may
    plan = ctxmenu::For(facts);
    CHECK(plan.top.size() == 4 && plan.top[0].id == Id::OpenLinkTab);
    CHECK(ctxmenu::Command(Id::OpenLinkTab, facts).url == facts.linkUrl);
    CHECK(ctxmenu::Command(Id::OpenLinkIncognito, facts).url == facts.linkUrl);

    facts = Page();
    facts.media = true;
    facts.mediaKind = Media::Image;
    facts.sourceUrl = L"https://neonnet.ui/settings.html";
    facts.sourceIsOwnPage = true;
    plan = ctxmenu::For(facts);
    CHECK(plan.top.empty());
    CHECK(ctxmenu::Command(Id::OpenImageTab, facts).url.empty());
    facts.fromOwnPage = true;
    CHECK(ctxmenu::For(facts).top.size() == 2);
    CHECK(ctxmenu::Command(Id::OpenImageTab, facts).url == facts.sourceUrl);
}

void ViewPageSourceCommands() {
    Facts facts;
    facts.pageUrl = L"https://example.com/page";
    Action action = ctxmenu::Command(Id::ViewSource, facts);
    CHECK(action.handled && action.action == Id::ViewSource && action.url == L"view-source:https://example.com/page");

    facts.pageUrl = L"http://example.com/";
    CHECK(ctxmenu::Command(Id::ViewSource, facts).url == L"view-source:http://example.com/");

    facts.pageUrl = L"file:///C:/page.html";
    CHECK(ctxmenu::Command(Id::ViewSource, facts).url == L"view-source:file:///C:/page.html");

    facts.pageUrl = L"about:blank";
    action = ctxmenu::Command(Id::ViewSource, facts);
    CHECK(action.handled && action.url.empty());

    facts.pageUrl = L"chrome://settings/";
    action = ctxmenu::Command(Id::ViewSource, facts);
    CHECK(action.handled && action.url.empty());
}

void OpenImageCommands() {
    Facts facts;
    facts.sourceUrl = L"https://cdn.example.com/i.png";
    Action action = ctxmenu::Command(Id::OpenImageTab, facts);
    CHECK(action.handled && action.action == Id::OpenImageTab && action.url == L"https://cdn.example.com/i.png");

    facts.sourceUrl = L"data:image/png;base64,AAAA";
    action = ctxmenu::Command(Id::OpenImageTab, facts);
    CHECK(action.handled && action.url.empty());

    facts.sourceUrl = L"https://cdn.example.com/v.mp4";
    CHECK(ctxmenu::Command(Id::OpenPlayer, facts).url == L"https://cdn.example.com/v.mp4");
}

void SearchSelectionCommands() {
    Facts facts;
    facts.selectionText = L"hello world";
    Action action = ctxmenu::Command(Id::SearchSelection, facts);
    CHECK(action.handled && action.action == Id::SearchSelection && action.url == L"hello world");

    facts.selectionText = L"a\r\nb\tc";   // the command searches the text as it is
    CHECK(ctxmenu::Command(Id::SearchSelection, facts).url == L"a\r\nb\tc");

    facts.selectionText.clear();
    action = ctxmenu::Command(Id::SearchSelection, facts);
    CHECK(action.handled && action.url.empty());

    facts.selectionText = std::wstring(1999, L'a');   // just under the limit
    CHECK(ctxmenu::Command(Id::SearchSelection, facts).url.size() == 1999);

    facts.selectionText = std::wstring(2000, L'a');   // 2000 is too long
    action = ctxmenu::Command(Id::SearchSelection, facts);
    CHECK(action.handled && action.url.empty());
}

void PlayerAndInspectCommands() {
    Facts facts;
    facts.sourceUrl = L"https://cdn.example.com/v.mp4";
    Action action = ctxmenu::Command(Id::OpenPlayer, facts);
    CHECK(action.handled && action.action == Id::OpenPlayer && action.url == L"https://cdn.example.com/v.mp4");

    action = ctxmenu::Command(Id::Inspect, Facts{});
    CHECK(action.handled && action.action == Id::Inspect && action.url.empty());

    action = ctxmenu::Command(Id::None, Facts{});
    CHECK(!action.handled && action.action == Id::None);
}

}  // namespace

void CtxMenuTests() {
    APlainPage();
    ViewPageSourceIsForAPlainPageOnly();
    ALinkInANormalWindow();
    ALinkInAnIncognitoWindow();
    ANonHttpLink();
    AnImageWithAnHttpSource();
    MediaWithANonHttpSourceOffersNothing();
    VideoAndAudioWithAnHttpSource();
    AShortSelection();
    ALongSelectionIsShortened();
    ASelectionOnManyLinesIsOneLine();
    NoSearchWithoutASelection();
    SelectionAboveLinkAboveMedia();
    AnEditableFieldGetsNoNeonNetItems();
    OpenLinkCommands();
    AWebPageCannotOpenNeonNetPages();
    ViewPageSourceCommands();
    OpenImageCommands();
    SearchSelectionCommands();
    PlayerAndInspectCommands();
}
