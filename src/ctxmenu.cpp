// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "ctxmenu.h"

namespace ctxmenu {
namespace {

// The links and sources NeonNet opens itself, as the old handlers checked them: a plain prefix.
bool Http(const std::wstring& url) {
    return url.rfind(L"http://", 0) == 0 || url.rfind(L"https://", 0) == 0;
}

// The selection as one line, shortened for the menu text. The command still searches the whole text.
std::wstring OneLine(const std::wstring& text) {
    std::wstring one = text;
    for (auto& c : one) if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
    if (one.size() > 28) { one.resize(27); one += L"\x2026"; }
    return one;
}

Item Separator() { return Item{ Id::None, L"", true }; }

// A web page may not open one of NeonNet's own pages, not even through this menu.
bool MayOpenLink(const Facts& facts) { return facts.fromOwnPage || !facts.linkIsOwnPage; }
bool MayOpenSource(const Facts& facts) { return facts.fromOwnPage || !facts.sourceIsOwnPage; }

}  // namespace

Plan For(const Facts& facts) {
    Plan plan;
    // In display order. Each group was inserted at the top of the model in turn, so the search ends
    // above the links and the links above the media.
    if (facts.selection && !facts.selectionText.empty()) {
        plan.top.push_back({ Id::SearchSelection,
                             L"Search " + facts.engineName + L" for \"" + OneLine(facts.selectionText) + L"\"" });
        plan.top.push_back(Separator());
    }
    if (!facts.linkUrl.empty()) {
        const size_t before = plan.top.size();
        if (MayOpenLink(facts)) {
            plan.top.push_back({ Id::OpenLinkTab, L"Open link in new tab" });
            if (facts.splitActive)
                plan.top.push_back({ Id::OpenLinkOtherPane, L"Open link in other pane" });
            if (!facts.incognitoWindow && Http(facts.linkUrl))
                plan.top.push_back({ Id::OpenLinkIncognito, L"Open link in incognito window" });
        }
        if (Http(facts.linkUrl)) plan.top.push_back({ Id::CopyCleanLink, L"Copy clean link" });
        if (plan.top.size() > before) plan.top.push_back(Separator());
    }
    if ((facts.mediaKind == Media::Video || facts.mediaKind == Media::Audio) && Http(facts.sourceUrl)) {
        plan.top.push_back({ Id::OpenPlayer, L"Open in system player" });
        plan.top.push_back(Separator());
    }
    if (facts.mediaKind == Media::Image && Http(facts.sourceUrl) && MayOpenSource(facts)) {
        plan.top.push_back({ Id::OpenImageTab, L"Open image in new tab" });
        plan.top.push_back(Separator());
    }
    if (facts.page && !facts.link && !facts.media && !facts.selection && !facts.editable)
        plan.bottom.push_back({ Id::ViewSource, L"View page source" });
    plan.bottom.push_back({ Id::Inspect, L"Inspect" });
    return plan;
}

Action Command(Id id, const Facts& facts) {
    Action action;
    action.action = id;
    switch (id) {
    case Id::OpenLinkTab:
    case Id::OpenLinkOtherPane:
        action.handled = true;
        if (facts.linkUrl.rfind(L"http", 0) == 0 && MayOpenLink(facts)) action.url = facts.linkUrl;
        break;
    case Id::ViewSource:
        action.handled = true;
        if (facts.pageUrl.rfind(L"http", 0) == 0 || facts.pageUrl.rfind(L"file:", 0) == 0)
            action.url = L"view-source:" + facts.pageUrl;
        break;
    case Id::OpenImageTab:
        action.handled = true;
        if (facts.sourceUrl.rfind(L"http", 0) == 0 && MayOpenSource(facts)) action.url = facts.sourceUrl;
        break;
    case Id::OpenLinkIncognito:
        action.handled = true;
        if (facts.linkUrl.rfind(L"http", 0) == 0 && MayOpenLink(facts)) action.url = facts.linkUrl;
        break;
    case Id::CopyCleanLink:
        action.handled = true;
        if (facts.linkUrl.rfind(L"http", 0) == 0) action.url = facts.linkUrl;
        break;
    case Id::SearchSelection:
        action.handled = true;
        if (!facts.selectionText.empty() && facts.selectionText.size() < 2000) action.url = facts.selectionText;
        break;
    case Id::OpenPlayer:
        action.handled = true;
        action.url = facts.sourceUrl;
        break;
    case Id::Inspect:
        action.handled = true;
        break;
    case Id::None:
        break;
    }
    return action;
}

}  // namespace ctxmenu
