// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The sleep policy of the performance panel (see docs/ARCHITECTURE.md, "Performance panel"): which
// tabs the battery saver, the RAM limit and "sleep background tabs" may put to sleep, and which
// renderer processes run at low priority. Facts go in, decisions come out. A policy only decides:
// main.cpp gathers the facts from its tabs, calls these functions, and carries out the answer
// (UnloadTab, perf::SetBackground, the notices).
//
// Times are GetTickCount64() values in milliseconds, memory is in bytes.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace sleeppolicy {

constexpr int DOCK_APPS = 3;                                  // the apps of the dock (main.cpp)
constexpr unsigned long long IDLE_BEFORE_SLEEP_MS = 180000;   // the battery saver sleeps a tab idle this long
constexpr unsigned long long SLEEP_COOLDOWN_MS = 5000;        // the automatic sleeps come at most this often
constexpr int BATTERY_SAVER_PERCENT = 25;                     // auto mode: unplugged at or below this charge

// What the policy needs to know about one tab.
struct TabFacts {
    int id = 0;                             // never 0
    bool active = false;                    // the selected tab
    bool inUse = false;                     // the selected tab or a pane of split view: on screen
    bool hasBrowser = false;                // a browser is open (a tab asleep has none)
    bool discarded = false;                 // asleep: it gets a browser again when it is selected
    bool loading = false;                   // its page is still loading
    bool typedText = false;                 // a text field on it holds text the user typed
    bool keptAwake = false;                 // its site is on the keep-awake list
    unsigned long long audioUntilMs = 0;   // the page plays sound until this tick, muted or not
    unsigned long long lastActiveMs = 0;   // the tick it was last the selected tab
    std::uint32_t pid = 0;                  // its renderer process, 0 when it has none
};

// The dock apps: the renderer process of each (0 when not started), and the one the side panel shows.
struct DockFacts {
    std::array<std::uint32_t, DOCK_APPS> pids{};
    int active = 0;
    bool panelOpen = false;
};

// The battery, as Windows reports it.
struct Battery {
    bool onBattery = false;   // not plugged in
    bool hasLevel = false;    // a battery is there and its charge is known
    int percent = 0;          // 0 to 100, when hasLevel
};

// Why a tab must stay awake on its own. The user can still put any tab to sleep by hand.
enum class Protection { None, Audio, Form, KeptAwake };

// Processes at low priority, by pid. A pid that is not in the map runs at normal priority.
using Priorities = std::map<std::uint32_t, bool>;

struct PriorityChange {
    std::uint32_t pid = 0;
    bool low = false;
};

struct PriorityPlan {
    std::vector<PriorityChange> changes;   // in the order they are to be made
    std::vector<std::uint32_t> gone;       // in `applied`, but no tab or dock app uses them any more
};

struct RamPick {
    int tab = 0;       // the tab to put to sleep, 0 for none
    int blocked = 0;   // background tabs skipped only because they are protected
};

struct BackgroundUnload {
    std::vector<int> tabs;   // the tabs to put to sleep, in strip order
    int kept = 0;            // background tabs left awake, for the reason given by ProtectionOf()
};

// Whether the battery saver is on: always when it is switched on by hand, and in auto mode while
// unplugged on a battery at or below BATTERY_SAVER_PERCENT.
bool BatterySaverActive(bool manual, bool batteryAuto, const Battery& battery);

// Why the tab must stay awake on its own at `nowMs`. Sound comes first, then typed text, then a
// site kept awake. Sound counts until its tick is reached, so a muted tab with sound still counts.
Protection ProtectionOf(const TabFacts& tab, unsigned long long nowMs);

// The priority changes that match the settings. A process runs low while a limiter is on
// (`bgLimit` or the battery saver), except when a tab on screen uses it or the open side panel shows
// its dock app. The hidden dock apps always run low. `applied` is what was set before.
PriorityPlan PlanPriorities(const std::vector<TabFacts>& tabs, const DockFacts& dock, bool bgLimit,
                            bool batterySaver, const Priorities& applied);

// The download cap of a tab in the network limiter: `limitKB` while the cap applies, -1 for no cap.
// There is no cap while `limitKB` is 0. The cap covers every tab when `limitAllTabs` is set, and
// otherwise only the tabs not on screen (`inUse`: the selected tab or a pane of split view).
int WantedNetLimitKB(int limitKB, bool limitAllTabs, bool inUse);

// The tab the battery saver puts to sleep now, 0 for none: the first in strip order that has been
// idle for IDLE_BEFORE_SLEEP_MS and is not protected. Nothing while the saver is off, or within
// SLEEP_COOLDOWN_MS of `lastSleepMs`. The automatic sleeps leave out loading tabs and tabs on screen.
int BatterySleepPick(const std::vector<TabFacts>& tabs, bool batterySaver, unsigned long long lastSleepMs,
                     unsigned long long nowMs);

// The tab the RAM limit puts to sleep, 0 for none. It takes the unprotected background tabs in two
// groups: those that free their renderer process, which no tab that stays awake shares, and the rest,
// which share their process with such a tab. It picks the one used longest ago in the first group, or
// in the second when the first is empty. Only while `totalBytes` is over `limitMb` (0: no limit) and
// at least SLEEP_COOLDOWN_MS after `lastSleepMs`. `blocked` counts the protected ones it skipped; it
// is 0 when it did not look.
RamPick RamSleepPick(const std::vector<TabFacts>& tabs, int limitMb, unsigned long long totalBytes,
                     unsigned long long lastSleepMs, unsigned long long nowMs);

// "Sleep background tabs": every background tab with a browser goes to sleep, except the protected
// ones, which are counted in `kept`. The selected tab is left out. A pane of split view stays on
// screen, so it is not listed, and it is counted only when protected. Loading tabs are included.
BackgroundUnload PlanUnloadBackground(const std::vector<TabFacts>& tabs, unsigned long long nowMs);

}  // namespace sleeppolicy
