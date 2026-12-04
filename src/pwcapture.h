// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Deciding what the password manager does with a message from a page: which saved user names to
// offer, which login to fill in, which login to keep until the page shows whether it worked, and
// whether to ask the user to save it. The saved logins themselves are in passwords.h. Nothing here
// touches Windows, CEF or the page: main.cpp supplies a Host and the payload is read by
// DecodeSubmit() below.
//
// The rules: a submitted login is kept only when saving is on, the site is not on the never-save
// list, the password is 1..500 characters, the user name at most 300, and it is not the saved one.
// It is offered only while it is fresh (25 seconds) and the page says the login worked; otherwise
// it is wiped. A pending login is wiped once it is offered or no longer needed.
#pragma once
#include <string>
#include <vector>

namespace pwcapture {

// A login the user just sent, waiting to see whether it worked before NeonNet offers to save it.
struct Pending {
    std::wstring origin, user, pass;
    unsigned long long at = 0;
};

// The window, as the module sees it.
class Host {
public:
    virtual ~Host() = default;
    virtual std::vector<std::wstring> Users(const std::wstring& origin) = 0;
    virtual bool Find(const std::wstring& origin, const std::wstring& user, std::wstring& pass) = 0;
    virtual bool Never(const std::wstring& origin) = 0;
    virtual bool Same(const std::wstring& origin, const std::wstring& user, const std::wstring& pass) = 0;
    virtual bool SavePasswordsOn() = 0;
    virtual unsigned long long NowMs() = 0;
};

// What to send back to the page: "list" with `text` (a JSON array of user names), "fill" with
// `user` and `pass`, or nothing when `kind` is empty.
struct Reply {
    std::wstring kind, user, pass, text;
};

// The login to offer to save; an empty `origin` means no question.
struct Ask {
    std::wstring origin, user, pass;
};

struct Result {
    Reply reply;
    Ask ask;
};

// One message from the page. `origin` is the frame's, as the browser knows it. `a` and `b` are the
// message's arguments: for "get" the user name, for "submit" the user name and the password, for
// "page" its flag. `pending` is the tab's login, updated in place.
Result Handle(Host& host, const std::wstring& origin, const std::wstring& kind,
              const std::wstring& a, const std::wstring& b, Pending& pending);

// The "submit" message's payload, {"u":"...","p":"..."}: the user name and the password, both empty
// when the object has no such string. False when it is not a JSON object.
bool DecodeSubmit(const std::string& json, std::wstring& user, std::wstring& pass);

}  // namespace pwcapture
