// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The page effects of NeonNet (see docs/ARCHITECTURE.md, "Page effects", and GLOSSARY.md): the
// accessibility tree, reduced motion, high contrast, scanlines, Force Dark and smooth scrolling. The
// module decides which effects a page gets, when, and with what value, and which pages a changed
// setting or site exception reaches. Facts go in, decisions come out. main.cpp gathers the settings and
// the facts about each page, asks these functions, and carries the answer out with its CEF and DevTools
// calls, in the order the answer lists them.
//
// Within one page the effects are set in this order: accessibility, reduced motion, scanlines, Force
// Dark, smooth scrolling. An effect a decision leaves out is not to be set at that moment. It is not
// switched off.
#pragma once
#include "settings.h"
#include "sites.h"
#include <optional>
#include <string>

namespace pageeffects {

// The settings the effects depend on, as they are now.
struct Snapshot {
    bool accessibility = false;   // the accessibility tree (A11yTree)
    bool reducedMotion = false;   // ReducedMotion
    bool highContrast = false;    // HighContrast
    bool scanlines = false;       // Scanlines
    bool forceDark = false;       // ForceDark
    bool smooth = false;          // SmoothScroll
    int smoothStep = 120;         // SmoothStep: how far one wheel step moves the page, in percent
    int smoothTime = 400;         // SmoothTime: how long the glide takes, in milliseconds
};

// A browser NeonNet owns, as the effects see it.
struct Page {
    bool tab = false;         // a tab of the strip: not the toolbar, the performance panel or a dock app
    bool dock = false;        // a dock app (side panel web app)
    bool hasBrowser = false;  // its browser is open
    bool asleep = false;      // a tab put to sleep: it has no browser until it is selected again
    std::wstring url;         // the address the decision is for: its main frame's, empty when there is none
    bool darkExempt = false;  // its host has a Force Dark exception (main.cpp asks sites::Excepted)
};

// The smooth scrolling settings a page's script is told (message nn.cfg).
struct SmoothConfig {
    bool on = false;
    int step = 120;
    int time = 400;
};

// The effects to set on one page. An empty effect is not to be set at all.
struct Effects {
    std::optional<bool> accessibility;    // the accessibility state: on, or the default
    std::optional<bool> reducedMotion;    // prefers-reduced-motion emulation: reduce, or none
    std::optional<bool> scanlines;        // the scanlines overlay: shown, or removed
    std::optional<bool> forceDark;        // Force Dark: enabled, or the override cleared
    std::optional<SmoothConfig> smooth;   // the smooth scrolling settings
};

// A browser is created (OnAfterCreated): accessibility and reduced motion, when they are on. A new
// browser starts with the default state, so an effect that is off is left out.
Effects OnBrowserCreated(const Snapshot& now);

// A tab's browser is created (OnAfterCreated): Force Dark, when it is on, for the address the page has
// then (it may be empty). Set before the first load.
Effects OnTabCreated(const Page& page, const Snapshot& now);

// A tab's main frame starts to load (OnLoadStart): scanlines and Force Dark, both always, so that a
// setting changed since is taken over by the new page.
Effects OnLoadStart(const Page& page, const Snapshot& now);

// A tab stops loading (OnLoadingStateChange): scanlines again.
Effects OnLoadFinished(const Page& page, const Snapshot& now);

// A renderer reports that a main frame has started (message nn.pid): the smooth scrolling settings.
Effects OnRendererStart(const Snapshot& now);

// A setting changed, whoever changed it. Asked for each page that may be reached: the effects that the
// setting has on that page, if any (the table is in pageeffects.cpp). A browser that is not a tab is
// asked with `tab` false.
Effects OnSettingChanged(settings::Id id, const Page& page, const Snapshot& now);

// A list of site exceptions changed. Asked for each tab: Force Dark for it, when the list is Force Dark's.
Effects OnExceptionsChanged(sites::List list, const Page& page, const Snapshot& now);

// Whether the scanlines overlay is on: when scanlines are on and neither reduced motion nor high contrast is.
bool ScanlinesOn(const Snapshot& now);

// The script that shows the scanlines overlay on a page, or removes it. The two scripts differ only in
// the flag.
std::wstring ScanScript(bool on);

}  // namespace pageeffects
