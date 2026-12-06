// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What Chromium asks the user, and what goes back to it (see docs/ARCHITECTURE.md). The rules used to
// sit in ShowDlgReq(), OnDialogMsg(), PermKeys() and AskMedia() in main.cpp, next to the CEF callback
// objects. Now the rules are here: which request gets which dialog, which answer means what, which answer
// is kept for a site, what a request gets when it is not shown, and the order they are shown in.
//
// main.cpp still receives the callbacks, builds the texts, shows the dialogs (winui::RunDialog,
// MessageBoxW), selects the tab, and calls Continue()/Cancel() on the CEF objects. No CEF or window
// types appear here, so the rules can be tested alone (tests/asks_test.cpp).
#pragma once
#include "permissions.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace asks {

// One kind per request. A page's JavaScript dialog is Alert, Confirm or Prompt.
enum class Kind {
    Alert,     // alert()
    Confirm,   // confirm()
    Prompt,    // prompt(), with a text field
    Unload,    // "leave this site?" (beforeunload); reloads have their own words
    Perm,      // a permission prompt: location, notifications, sensors ...
    Media,     // a page asks for the camera, the microphone or the screen (getUserMedia)
    PwSave,    // a login NeonNet caught: save the password?
};

// The ids a dialog returns. 1 is the answer that accepts, 0 the one that cancels, and 2 the second
// answer of a dialog that has one (BLOCK for a permission, NEVER FOR THIS SITE for a password).
constexpr int kCancelButton = 0, kAcceptButton = 1, kSecondButton = 2;

// Which button Enter picks and which one Esc picks. A permission prompt defaults to the second button,
// BLOCK: Enter gives the safe answer.
struct Layout { int defaultButton; int cancelButton; };
Layout LayoutOf(Kind kind);

// JavaScript dialogs and the "leave this site?" question: the page is continued with this answer (and,
// for a prompt, the text the user typed).
bool Accepted(int button);

// A permission prompt: Accept lets the browser grant it, Deny refuses it and the choice is kept for the
// site, Dismiss refuses this time only (the browser may ask again).
enum class PermReply { Accept, Deny, Dismiss };
PermReply PermissionReply(int button);

// A password dialog: Store saves it, NeverForSite stops NeonNet asking on that site, Nothing keeps
// nothing.
enum class PwReply { Store, NeverForSite, Nothing };
PwReply PasswordReply(int button);

// A permission prompt answered with ALLOW or BLOCK is kept for the site, and the value kept is the
// answer itself. A dismissal, or a request with no origin to keep it under, keeps nothing and returns
// permissions::ASK. Only permission and media prompts are kept.
int SiteAnswerFor(int button, bool hasOrigin);

// The site's answers already saved, one per permission the request asks for. Only permission and media
// requests are answered from them. A BLOCK among them denies the request even when others are not
// answered; when all of them are ALLOW it is allowed without a prompt; otherwise it is asked. An empty
// list counts as all ALLOW, the same as before. hasOrigin: the request came from a site (not a file or
// a page with no origin), so there are answers to look at.
enum class Saved { Ask, Allow, Deny };
Saved SavedFor(Kind kind, bool hasOrigin, const std::vector<int>& answers);

// The answer when a request is not shown: the window is closing, or the request could not be queued.
// A page's question is refused, "leave this site?" lets the page go, and a permission prompt is
// dismissed rather than denied, so it can come back later.
enum class Unshown { Refuse, Leave, Dismiss };
Unshown UnshownAnswer(Kind kind);

// A video NeonNet cannot play: the user picks open in the media player (Open), save it to the Downloads
// folder (Save), or neither (Nothing). With a page that wants the video, Nothing cancels the download;
// without one, Nothing starts nothing.
enum class MediaReply { Open, Save, Nothing };
MediaReply MediaAnswer(bool yes, bool no);

// What one permission bit answers to: `bit` for a page's request, `media` for a getUserMedia request.
// Zero means no request of that kind is answered by this row.
struct PermBits { uint32_t bit, media; };

// The permissions a request asks for, as permissions::Kind values in the order of the kinds. A bit no
// row answers to, or a request with no bit at all, counts as Other. `rows` holds one row per
// permissions::Kind, in its order (count == permissions::Kind::Count).
std::vector<permissions::Kind> PermissionKinds(bool media, uint32_t perms, const PermBits* rows, std::size_t count);

// Requests shown one after the other, in the order they came: a page that opens several dialogs, or two
// tabs asking at once, gets them in turn. Push() returns true when nothing is on screen and the caller
// must start showing: every later Push() returns false while busy, and the caller keeps taking items
// with Pop(). Pop() returns the next item; when none is left it returns false and the queue is idle.
template <class T>
class Serial {
public:
    bool Push(T item) {
        items_.push_back(std::move(item));
        if (busy_) return false;
        busy_ = true;
        return true;
    }
    bool Pop(T& out) {
        if (items_.empty()) { busy_ = false; return false; }
        out = std::move(items_.front());
        items_.pop_front();
        return true;
    }
    bool Busy() const { return busy_; }
    std::size_t Size() const { return items_.size(); }

private:
    std::deque<T> items_;
    bool busy_ = false;
};

}  // namespace asks
