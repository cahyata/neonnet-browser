// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The messages the toolbar page (ui/chrome.html) sends to the window: a command word, then optionally
// a newline and its argument, which may hold more lines. Parse() reads one into a Request; main.cpp
// (OnChromeCommand) carries it out. Pure: no CEF, no window code, so the argument rules can be tested.
#pragma once
#include <string>

namespace toolbarcmd {

enum class Kind {
    Unknown, Ready, Navigate, Back, Forward, Reload, Stop, NewTab, Mute, ProxyToggle, ProxySelect, ProxyWebRtc,
    EngineSelect, Palette, Split, SplitSwap, SplitRotate, SplitWith, SplitDrag, SplitDrop, Reader, Wa, DarkExempt, ShieldRefresh, ShieldAds, ShieldTrackers,
    ShieldSiteAds, ShieldSiteTrackers, Exec, ExtPopup, Perf, PerfCommand, Home, Dropdown, SitePerm, OpenTab, Close, Pin, Move,
    TabMenu, BmMenu, WsMenu, WsCreate, WsUpdate, WsSwitch, WsDelete, Select, Scan, Bookmark, TabLayout, SideCollapse, SideRegion,
    SideWidth, AddrWidth, Find, FindNext, FindPrev, FindCase, FindClose, FocusPage, Min, Max, Quit, Drag, Menu, Scrim
};

// What each kind reads. "f0", "f1" ... are the lines of the argument (split on every '\n').
// Numbers are _wtoi (0 for a bad or missing number); a missing line reads as "" or 0.
//   text   = arg:  Navigate (valid only if not empty), NewTab, EngineSelect, Exec, OpenTab, TabLayout, AddrWidth
//   text   = arg, cut to 1000:  Find
//   text   = name, n0 = number:  ExtPopup (valid only with a second line)
//   text, text2 = before / after the first line:  SitePerm (text2 keeps any later lines)
//   text = arg, name = command word:  PerfCommand ("perf.<anything>")
//   n0:  Mute, SplitWith, SplitDrop, Close, Pin, WsSwitch, WsDelete, ProxySelect, SideWidth (valid only 160..400), SideRegion (0..400)
//   n0, flag:  ProxyToggle (n0 = -1 empty, 1 for "1", else 0);  ProxyWebRtc (flag = arg is "1")
//   n0..n3:  SplitDrag (n0: 2 floating ghost, 1 inside the strip, 0 over; n1 = tab id; n2, n3 =
//            grab offset, CSS px from the tab's top left). "splitdrag\n1" and "splitdrag\n0" still read.
//   flag:  Scrim (flag = arg is "1": dim the page behind the command palette; else take the dimming away)
//   n0, flag:  Select (flag = no second line, the "nofocus" form)
//   n0..n4:  Dropdown: f0 bottom (0..2400), f1 x0, f2 x1, f3 y0 (each >= 0), f4 cut (0..40); all zero if n0 is 0
//   n0, n1:  Move (valid if 2+ lines)
//   n0..n2, ratio:  TabMenu, WsMenu (valid if 4+ lines; ratio = f3)
//   id64, flag, text, n0, n1, ratio:  BmMenu (valid if 6+ lines: f0 id, f1 "1" flag, f2 text, f3, f4, f5 ratio)
//   text, text2, text3:  WsCreate (valid if 3+ lines)
//   n0, text, text2, text3:  WsUpdate (valid if 4+ lines)
//   n0, n1, ratio:  Menu (n1 and ratio optional; ratio outside 0.5..8 becomes 0)
//   text:  TabLayout ("top"/"side" only), AddrWidth ("full"/"short" only); SideCollapse valid only as "toggle"
// Every other kind has no argument rule: valid, nothing read.
struct Request {
    Kind kind = Kind::Unknown;
    bool valid = false;            // false: the arguments are missing or out of range; do nothing
    std::wstring name;             // the command word as sent (needed for PerfCommand, e.g. "perf.limit")
    std::wstring text, text2, text3;   // see the table
    long long id64 = 0;
    int n[5] = {0, 0, 0, 0, 0};
    double ratio = 0;
    bool flag = false;
};

// msg = command word, then optionally '\n' and its argument. An unknown word gives Kind::Unknown, valid false.
Request Parse(const std::wstring& msg);

}  // namespace toolbarcmd
