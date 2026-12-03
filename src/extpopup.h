// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Where an extension's popup panel sits, when it opens or closes, and the script that keeps
// `currentWindow` pointing at the browser's active tab instead of the popup itself.
//
// Each CefBrowser is its own Chromium window, so inside a popup `chrome.tabs.query({currentWindow:
// true})` would answer with the popup instead of the page behind it. All placement, lifecycle, and
// script-text decisions live here so `tests/extpopup_test.cpp` can check them without a window.
#pragma once
#include <string>

namespace extpopup {

struct Rect {
    int left = 0, top = 0, right = 0, bottom = 0;  // device pixels
};

// Where the panel goes inside `bounds` (the page area of the window). `anchorRight` is the x of
// the right edge of the toolbar button. `wantW`/`wantH` are the size the popup page asked for in
// device pixels (0 = not known yet, uses a 320x240 DIP default). Size is clamped to Chrome's popup
// limits (min 25x25, max 800x600 DIP; DIP = dpi/96 scale), then to `bounds` minus an 8 DIP margin
// on every side (if `bounds` is smaller than the minimum, the panel is `bounds`). Its right edge
// sits on `anchorRight` and its top on `bounds.top`; it is then moved left/up as needed to lie
// inside `bounds`. Never returns an empty or inverted rect for a valid non-empty `bounds`.
Rect Place(const Rect& bounds, int anchorRight, int wantW, int wantH, int dpi);

// What a request from the toolbar for extension `id` means while `openId` ("" = none) is open.
enum class Request { Open, Close, Switch };
Request Decide(const std::wstring& openId, const std::wstring& id);

// What happens to an open panel on an event.
enum class Event {
    ClickOutside,
    Escape,
    TabSelected,
    TabNavigated,
    TabClosed,
    WindowResized,
    WindowMoved,
    WindowMinimized,
    PageClosedItself,
    ExtensionRemoved,
};
enum class Reaction { Keep, Reposition, Close };
Reaction React(Event e);

// The script that runs first in the popup page (before the extension's own scripts) in the page's
// main world. Returned as UTF-8 text.
const char* PopupScript();
// The same, told which page the popup was opened for: the address (UTF-8) of the tab that was showing. The
// script looks that tab up first, because the popup's own browser may already count as the last focused window.
std::string PopupScriptFor(const std::string& pageUrl);

// What main.cpp has to do after a request or an event, in this order: close the open panel, open one
// for the requested extension, then put the open panel at `rect`.
struct Plan {
    bool close = false;
    bool open = false;
    bool move = false;
    Rect rect;   // where the new or the moved panel goes
};

// The one panel that may be open, and every rule about it. main.cpp reports what happened (a click on
// the toolbar button, the popup page's size, an event of the window) and carries out the Plan it gets
// back; it holds no rule of its own. Not thread-safe: the window thread only.
class Session {
public:
    // The toolbar asked for the popup of `id`, whose button ends at `anchorRight` (device px).
    Plan Request(const std::wstring& id, int anchorRight, const Rect& bounds, int dpi);
    // The popup page reports the size it wants (device px, from the script of PopupScript()).
    Plan Resize(int wantW, int wantH, const Rect& bounds, int dpi);
    // Something happened that React() has an answer to.
    Plan On(Event e, const Rect& bounds, int dpi);
    // The panel is gone without our asking (the page closed itself, or it could not be made).
    void Closed();
    const std::wstring& OpenId() const { return id_; }

private:
    Plan Move(const Rect& bounds, int dpi);

    std::wstring id_;
    int anchor_ = 0, wantW_ = 0, wantH_ = 0;
    Rect placed_;   // where it was last put: an unchanged place is not moved again
};

}  // namespace extpopup
