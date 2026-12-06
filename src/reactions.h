// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What follows from a changed setting (see docs/ARCHITECTURE.md, "Settings"): the reactions
// main.cpp runs for it, and the notice or alert it shows. Facts go in, decisions come out. main.cpp
// reads the new value and the few facts the reactions depend on, asks For(), and carries the plan out
// in the one order it lists. A setting's reactions used to be listed by hand in OnSettingChanged(),
// where one of them could be forgotten in one case; now they are a row in reactions.cpp.
#pragma once
#include "settings.h"
#include <string>

namespace reactions {

// What the setting is now.
struct Change {
    settings::Id id{};
    bool on = false;                  // settings::Flag(id)
    int number = 0;                   // settings::Number(id)
    std::wstring text;                // settings::Text(id)
    bool batterySaverActive = false;  // IsBatterySaverActive() at the time
    bool chromeUp = false;            // g.chrome exists (the old code only showed the ad/tracker alert then)
};

// Every member false/-1/empty = nothing to do.
struct Plan {
    bool createDownloadDir = false;   // DownloadBaseDir(true)
    bool loadBlocklist = false;       // LoadBlocklistAsync()
    bool themeRefresh = false;        // ThemeRefresh()
    bool themeBroadcast = false;      // BroadcastThemeAccent()
    bool cookiePrefs = false;         // ApplyCookiePrefs()
    bool dohPrefs = false;            // ApplyDohPrefs()
    bool a11yBrowsers = false;        // ApplyAccessibilityToBrowsers()
    bool backgroundLimit = false;     // ApplyBackgroundLimit()
    bool tabs = false;                // ApplySettingToTabs(id)  (tabs and dock apps)
    bool networkLimit = false;        // ApplyNetworkLimit()
    int  netSpeed = -1;               // SetNetSpeed(netSpeed != 0) when >= 0
    int  selectDock = -1;             // SelectDockApp(n) when >= 0
    int  dockWidth = -1;              // g.dockWidthDip = n when >= 0 (then layout)
    bool bookmarksBarDirty = false;   // g.bmBarDirty = true
    bool resetSideRegion = false;     // the side reach is cleared (g.chromeOverlay), before the layout (the hover strip is off)
    bool layout = false;              // Layout()
    bool state = false;               // SendState()
    bool repaintStatus = false;       // InvalidateStatus() + repaint the toast when it is visible
    bool perfTimer = false;           // UpdatePerfTimer()
    bool perfPanel = false;           // PushPerf()
    std::wstring notice;              // ShowNotice(notice) when not empty
    std::wstring alert;               // ShowAlert(alert) when not empty
};

// The reactions one changed setting calls for.
Plan For(const Change& change);

}  // namespace reactions
