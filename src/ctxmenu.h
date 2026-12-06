// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The right-click menu: which of NeonNet's own items go where, and what a chosen one does. Chromium
// builds its menu first; this module decides only the items NeonNet adds at the top and at the
// bottom, and the action behind each of its commands. No CEF and no Windows types: main.cpp reads
// the CefContextMenuParams into Facts, inserts the Plan into the CefMenuModel, and carries out the
// Action.
//
// The order, top to bottom: the search of the selection, a separator, the link items, a separator,
// the media item and its separator, Chromium's own items, a separator when the menu is not empty,
// and View page source (a plain page click only) and Inspect.
#pragma once
#include <string>
#include <vector>

namespace ctxmenu {

enum class Id {
    None,
    OpenLinkTab,
    OpenLinkOtherPane,
    Inspect,
    OpenPlayer,
    ViewSource,
    OpenImageTab,
    OpenLinkIncognito,
    SearchSelection,
    CopyCleanLink,
};

enum class Media { None, Image, Video, Audio };

// What main.cpp reads from the context menu parameters, plus the window's own state.
struct Facts {
    bool page = false;        // CM_TYPEFLAG_PAGE
    bool link = false;        // CM_TYPEFLAG_LINK
    bool media = false;       // CM_TYPEFLAG_MEDIA
    bool selection = false;   // CM_TYPEFLAG_SELECTION
    bool editable = false;    // CM_TYPEFLAG_EDITABLE
    std::wstring linkUrl;     // GetLinkUrl()
    std::wstring sourceUrl;   // GetSourceUrl()
    Media mediaKind = Media::None;
    std::wstring selectionText;   // GetSelectionText(), not shortened
    bool incognitoWindow = false;
    bool splitActive = false;
    std::wstring engineName;  // the search engine's name, for the search item
    std::wstring pageUrl;     // the page's address, for View page source
    // One of NeonNet's own pages (IsOwnPageAddress() in main.cpp): the page and frame clicked on, the
    // link and the image. A web page may not open NeonNet's pages, so its link or image to one gets
    // no open items, and their commands open nothing.
    bool fromOwnPage = false;
    bool linkIsOwnPage = false;
    bool sourceIsOwnPage = false;
};

struct Item {
    Id id = Id::None;
    std::wstring label;          // empty for a separator
    bool separator = false;
};

struct Plan {
    std::vector<Item> top;      // NeonNet's items above Chromium's, in the order they are shown
    std::vector<Item> bottom;   // ... and below them
    // A separator between Chromium's items and the bottom ones, added when the menu is not empty.
    // Always true: the bottom is never empty, and it should not touch Chromium's items.
    bool separatorWhenNotEmpty = true;
};

// The menu for a right-click. An empty top is Chromium's menu with NeonNet's bottom items.
Plan For(const Facts& facts);

// What a chosen command does. handled is false only for an id that is not NeonNet's. url is empty
// when the command's own check turns it down (a link that is not http, a selection too long, ...);
// main.cpp then does nothing, as the old handler did.
struct Action {
    Id action = Id::None;
    bool handled = false;
    std::wstring url;   // the address to open, "view-source:..." included, or the text to search for
};

Action Command(Id id, const Facts& facts);

}  // namespace ctxmenu
