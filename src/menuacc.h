// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Screen-reader support for the owner-drawn menu windows (winui.cpp): a window painted with
// GDI has no controls, so Narrator and other assistive tools see nothing unless it answers
// WM_GETOBJECT with an IAccessible of its own. This file is that object. It knows nothing
// about the menu's layout: winui.cpp describes the rows through MenuAccSource.

#pragma once

#include <windows.h>

#include <memory>
#include <string>

namespace winui {

// One row as a screen reader sees it. rect is in the menu window's client coordinates, where
// the row is drawn now (scrolled).
struct AccRow {
    std::wstring name, keys;
    bool separator = false, disabled = false, checked = false, hot = false, visible = true;
    RECT rect{};
};

// What the accessible object reads from the menu, and the two things it may do to it.
class MenuAccSource {
public:
    virtual ~MenuAccSource() = default;
    virtual std::wstring AccTitle() const = 0;
    virtual int AccRowCount() const = 0;
    virtual AccRow AccGetRow(int i) const = 0;   // i in [0, count)
    virtual void AccSelect(int i) = 0;           // move the highlight to row i
    virtual void AccInvoke(int i) = 0;           // choose row i, as Enter does
};

// The link between a menu window and the accessible objects clients may keep after it closes.
// The window owns it and calls Detach() before it goes away; after that the objects answer
// "not available" instead of touching freed memory.
struct MenuAccLink {
    HWND hwnd = nullptr;
    MenuAccSource* src = nullptr;
    void Detach() { src = nullptr; }
};

std::shared_ptr<MenuAccLink> MakeMenuAccLink(HWND hwnd, MenuAccSource* src);

// Answers WM_GETOBJECT for OBJID_CLIENT. Returns 0 when the request is not for the menu (the
// caller then lets the default window procedure answer).
LRESULT AnswerMenuGetObject(const std::shared_ptr<MenuAccLink>& link, WPARAM wp, LPARAM lp);

} // namespace winui
