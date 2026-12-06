// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Which kind of browser a CEF browser id belongs to: NeonNet's toolbar, its side panel, the extension
// popup, the extension control page, one of the workspace docks, or else a web tab. main.cpp keeps the
// ids in the window's state and every CEF callback asks which kind a browser is; this module owns the
// answer, so the question is asked the same way everywhere. Pure: no CEF and no window code.
#pragma once
#include <atomic>

namespace browserkinds {

enum class Kind {
    Tab,        // a web page: the answer for any id that is not bound to something else
    Toolbar,    // NeonNet's own top bar
    Panel,      // NeonNet's own side panel
    ExtPopup,   // the extension popup
    ExtCtl,     // the extension control page
    Dock        // one of the workspace docks (a slot 0..DOCKS-1)
};

constexpr int DOCKS = 3;

// The ids of the bound browsers. Thread-safe: ids are read on CEF threads and written on the window
// thread, so every id is a std::atomic<int>. Id 0 means "none" and never matches any kind.
class Registry {
public:
    Registry();

    // Binds the browser id to the kind. `slot` is used only for Dock (0..DOCKS-1); an out-of-range slot
    // and Kind::Tab are ignored. Binding an id that another kind already holds is a caller bug: Of()
    // then answers the first match in the order Toolbar, Panel, ExtPopup, ExtCtl, Dock.
    void Bind(Kind kind, int browserId, int slot = 0);

    // Puts the kind's id back to 0 (none). Same slot rules as Bind().
    void Unbind(Kind kind, int slot = 0);

    // The id bound to the kind, or 0 when none (also for a bad slot or Kind::Tab).
    int IdOf(Kind kind, int slot = 0) const;

    // The kind of the browser id. Tab when the id is 0 or not bound to anything. For Dock, *slot (when
    // given) receives the dock's slot.
    Kind Of(int browserId, int* slot = nullptr) const;

    // Whether the browser id is of the kind. False for id 0. For Tab: the id is bound to nothing (and is not 0).
    bool Is(Kind kind, int browserId) const;

    // Whether the browser is NeonNet's own UI (Toolbar or Panel), which is what IsUiBrowser() asks in main.cpp.
    bool IsUi(int browserId) const;

private:
    std::atomic<int>* Slot(Kind kind, int slot);
    const std::atomic<int>* Slot(Kind kind, int slot) const;

    std::atomic<int> toolbar_;
    std::atomic<int> panel_;
    std::atomic<int> extPopup_;
    std::atomic<int> extCtl_;
    std::atomic<int> dock_[DOCKS];
};

}  // namespace browserkinds
