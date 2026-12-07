// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the sleep policy (sleep.h) through its interface: which tabs the battery saver, the RAM
// limit and "sleep background tabs" may put to sleep, and which renderer processes run at low
// priority. No browsers, windows or processes are involved.
// Run with: build.ps1 -Test
#include "sleep.h"
#include "test.h"
#include <utility>

namespace {

using sleeppolicy::Battery;
using sleeppolicy::DockFacts;
using sleeppolicy::Priorities;
using sleeppolicy::PriorityPlan;
using sleeppolicy::Protection;
using sleeppolicy::TabFacts;

constexpr unsigned long long MB = 1024ull * 1024;

// A tab with a browser, last selected at `lastActive`, with a renderer process of its own (1000 + id).
TabFacts Live(int id, unsigned long long lastActive = 0) {
    TabFacts t;
    t.id = id;
    t.hasBrowser = true;
    t.lastActiveMs = lastActive;
    t.pid = 1000 + static_cast<std::uint32_t>(id);
    return t;
}

// The selected tab: on screen, so never put to sleep.
TabFacts Selected(int id, unsigned long long lastActive = 0) {
    TabFacts t = Live(id, lastActive);
    t.active = true;
    t.inUse = true;
    return t;
}

// A pane of split view: on screen, but not the selected tab.
TabFacts Pane(int id, unsigned long long lastActive = 0) {
    TabFacts t = Live(id, lastActive);
    t.inUse = true;
    return t;
}

Battery Unplugged(int percent) { return Battery{ true, true, percent }; }
Battery Plugged(int percent) { return Battery{ false, true, percent }; }

using Change = std::pair<std::uint32_t, bool>;   // pid, low priority

std::vector<Change> Changes(const PriorityPlan& plan) {
    std::vector<Change> out;
    for (const sleeppolicy::PriorityChange& c : plan.changes) out.push_back({ c.pid, c.low });
    return out;
}

// The tabs of a strip: 1 selected, 2 and 5 in the background, 3 a pane of split view, 4 with no
// process yet.
std::vector<TabFacts> Strip() {
    std::vector<TabFacts> tabs = { Selected(1), Live(2), Pane(3), Live(4), Live(5) };
    tabs[3].pid = 0;
    return tabs;
}

// The dock apps: 501, not started, and 503. `active` is the one the side panel shows while it is open.
DockFacts Dock(bool panelOpen, int active = 0) {
    DockFacts dock;
    dock.pids = { 501u, 0u, 503u };
    dock.panelOpen = panelOpen;
    dock.active = active;
    return dock;
}

std::vector<Change> PlanOf(const std::vector<TabFacts>& tabs, const DockFacts& dock, bool bgLimit, bool batterySaver,
                           const Priorities& applied = {}) {
    return Changes(sleeppolicy::PlanPriorities(tabs, dock, bgLimit, batterySaver, applied));
}

void BatterySaverFollowsTheSwitchAndTheCharge() {
    CHECK(sleeppolicy::BATTERY_SAVER_PERCENT == 25);
    CHECK(sleeppolicy::BatterySaverActive(true, false, Plugged(100)));   // switched on by hand: always
    CHECK(sleeppolicy::BatterySaverActive(true, true, Battery{}));
    CHECK(!sleeppolicy::BatterySaverActive(false, false, Unplugged(5)));   // off, and auto mode off too
    CHECK(sleeppolicy::BatterySaverActive(false, true, Unplugged(25)));    // auto: unplugged and at most 25 percent
    CHECK(sleeppolicy::BatterySaverActive(false, true, Unplugged(0)));
    CHECK(!sleeppolicy::BatterySaverActive(false, true, Unplugged(26)));
    CHECK(!sleeppolicy::BatterySaverActive(false, true, Plugged(5)));                 // on the mains: not saving
    CHECK(!sleeppolicy::BatterySaverActive(false, true, Battery{ true, false, 5 }));  // no battery, or its charge is unknown
    CHECK(!sleeppolicy::BatterySaverActive(false, true, Battery{}));                  // the power status could not be read
}

void BatterySaverSleepsOneIdleTabAtATime() {
    const unsigned long long now = 1000000;
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, now - 179999), Live(3, now - 180000), Live(4, now - 600000) };
    CHECK(sleeppolicy::BatterySleepPick(tabs, false, 0, now) == 0);          // the saver is off
    CHECK(sleeppolicy::BatterySleepPick(tabs, true, now - 4999, now) == 0);  // less than 5 s since the last sleep
    // tab 2 was used 179.999 s ago, so it is not idle long enough; tab 3 is, and comes first in the strip
    CHECK(sleeppolicy::BatterySleepPick(tabs, true, now - 5000, now) == 3);
}

void BatterySaverLeavesTheProtectedTabsAlone() {
    const unsigned long long now = 1000000;
    std::vector<TabFacts> tabs = { Selected(1, now) };
    for (int id = 2; id <= 9; id++) tabs.push_back(Live(id, now - 600000));   // all idle for ten minutes
    tabs[1].audioUntilMs = now + 1;   // 2: plays sound
    tabs[2].typedText = true;         // 3: typed text
    tabs[3].keptAwake = true;         // 4: kept awake
    tabs[4].inUse = true;             // 5: a pane of split view
    tabs[5].loading = true;           // 6: loading
    tabs[6].discarded = true;         // 7: asleep already
    tabs[7].hasBrowser = false;       // 8: no browser
    CHECK(sleeppolicy::BatterySleepPick(tabs, true, 0, now) == 9);   // only 9 is left
    tabs[8].audioUntilMs = now;       // its sound ended at this very tick
    CHECK(sleeppolicy::BatterySleepPick(tabs, true, 0, now) == 9);
    tabs[8].typedText = true;
    CHECK(sleeppolicy::BatterySleepPick(tabs, true, 0, now) == 0);
}

void RamLimitSleepsTheLeastRecentlyUsedTab() {
    const unsigned long long now = 100000;
    std::vector<TabFacts> tabs = { Selected(1, 0), Live(2, 1000), Live(3, 1000), Live(4, 9000) };
    CHECK(sleeppolicy::RamSleepPick(tabs, 0, 9999 * MB, 0, now).tab == 0);      // no limit
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 512 * MB, 0, now).tab == 0);     // exactly the limit is not over it
    // over it: the selected tab is never chosen, however old; of two equally old tabs, the first
    sleeppolicy::RamPick pick = sleeppolicy::RamSleepPick(tabs, 512, 512 * MB + 1, 0, now);
    CHECK(pick.tab == 2 && pick.blocked == 0);
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, now - 4999, now).tab == 0);   // cooldown
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, now - 5000, now).tab == 2);   // 5 s is enough
    // no idle time is needed: a tab used 10 ms ago goes if it is the oldest left
    std::vector<TabFacts> recent = { Selected(1), Live(2, now - 10) };
    CHECK(sleeppolicy::RamSleepPick(recent, 512, 600 * MB, 0, now).tab == 2);
}

void RamLimitSkipsProtectedTabsAndCountsThem() {
    const unsigned long long now = 100000;
    std::vector<TabFacts> tabs = { Selected(1), Live(2, 1000), Live(3, 2000), Live(4, 3000), Live(5, 4000), Live(6, 500) };
    tabs[1].audioUntilMs = now + 1;   // 2: plays sound
    tabs[2].typedText = true;         // 3: typed text
    tabs[3].keptAwake = true;         // 4: kept awake
    tabs[5].loading = true;           // 6: loading, so not even looked at
    sleeppolicy::RamPick pick = sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now);
    CHECK(pick.tab == 5 && pick.blocked == 3);
    tabs[4].keptAwake = true;         // 5: kept awake too
    pick = sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now);
    CHECK(pick.tab == 0 && pick.blocked == 4);   // nothing left to sleep, and all four counted
    // while the cooldown runs, the limit looks at nothing, so it counts nothing
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, now - 1, now).blocked == 0);
}

void RamLimitPrefersATabThatFreesItsProcess() {
    const unsigned long long now = 100000;
    // 2 was used longest ago, but it shares its process with the selected 3, which stays awake, so
    // sleeping it would free nothing; 4 owns process 20 alone and goes instead, although it is newer.
    std::vector<TabFacts> tabs = { Live(1, now), Live(2, 1000), Selected(3, now), Live(4, 9000) };
    tabs[1].pid = 10;
    tabs[2].pid = 10;
    tabs[3].pid = 20;
    sleeppolicy::RamPick pick = sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now);
    CHECK(pick.tab == 4 && pick.blocked == 0);
}

void RamLimitTreatsTabsThatShareACandidateProcessAsFreeingIt() {
    const unsigned long long now = 100000;
    // 2 and 3 both pass the candidate tests and share process 10: neither holds the other awake, and
    // the process is freed when the last of them sleeps, so both are in the group that frees one.
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, 1000), Live(3, 5000), Live(4, 9000) };
    tabs[1].pid = 10;
    tabs[2].pid = 10;
    tabs[3].pid = 20;
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 2);
}

void RamLimitFallsBackToTheOldestWhenNoTabFreesItsProcess() {
    const unsigned long long now = 100000;
    // 2 shares the selected tab's process and 3 shares the split-view pane's, so both stay: the
    // oldest of them, 3, is picked, not 2, which comes first in the strip.
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, 5000), Live(3, 1000), Pane(4, now) };
    tabs[0].pid = 10;
    tabs[1].pid = 10;
    tabs[2].pid = 20;
    tabs[3].pid = 20;
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 3);
}

void RamLimitTreatsATabWithNoProcessAsFreeingOne() {
    const unsigned long long now = 100000;
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, 1000), Live(3, 9000) };
    tabs[0].pid = 10;
    tabs[1].pid = 10;   // 2 shares the selected tab's process
    tabs[2].pid = 0;    // 3 has no process yet, as before, so it frees one
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 3);
}

void RamLimitKeepsATabWhoseOnlySharerIsProtected() {
    const unsigned long long now = 100000;
    // 2 shares process 20 with 3, and 3 stays awake: it holds the process, so 2 is not in the group
    // that frees one. 4 owns its process alone and goes, newer or not.
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, 1000), Live(3, now), Live(4, 9000) };
    tabs[0].pid = 30;
    tabs[1].pid = 20;
    tabs[2].pid = 20;
    tabs[2].typedText = true;
    tabs[3].pid = 40;
    sleeppolicy::RamPick pick = sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now);
    CHECK(pick.tab == 4 && pick.blocked == 1);   // 3 is still counted as a protected tab it skipped
    tabs[2].typedText = false;
    tabs[2].audioUntilMs = now + 1;   // sound keeps the sharer awake too
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 4);
}

void RamLimitIgnoresASharerThatHasNoBrowser() {
    const unsigned long long now = 100000;
    // 3 shares process 20 with 2 but is asleep: it no longer holds the process, so 2 frees it and
    // goes, though 4 owns its process alone too and is only newer.
    std::vector<TabFacts> tabs = { Selected(1, now), Live(2, 1000), Live(3, now), Live(4, 9000) };
    tabs[0].pid = 30;
    tabs[1].pid = 20;
    tabs[2].pid = 20;
    tabs[3].pid = 40;
    tabs[2].discarded = true;
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 2);
    tabs[2].discarded = false;
    tabs[2].hasBrowser = false;   // no browser at all means the same
    CHECK(sleeppolicy::RamSleepPick(tabs, 512, 600 * MB, 0, now).tab == 2);
}

void SleepBackgroundTabsKeepsWhatMustStayAwake() {
    const unsigned long long now = 500000;
    std::vector<TabFacts> tabs;
    tabs.push_back(Selected(1));    // 1: selected: left out, even with sound
    tabs.push_back(Live(2));        // 2: sleeps
    tabs.push_back(Live(3));        // 3: sound
    tabs.push_back(Live(4));        // 4: typed text
    tabs.push_back(Live(5));        // 5: kept awake
    tabs.push_back(Pane(6));        // 6: a pane of split view, not protected: left alone
    tabs.push_back(Pane(7));        // 7: a pane of split view with sound: counted
    tabs.push_back(Live(8));        // 8: asleep already
    tabs.push_back(Live(9));        // 9: loading: sleeps too, this command does not check it
    tabs.push_back(Live(10));       // 10: no browser
    tabs[0].audioUntilMs = now + 1000;
    tabs[2].audioUntilMs = now + 1000;
    tabs[3].typedText = true;
    tabs[4].keptAwake = true;
    tabs[6].audioUntilMs = now + 1000;
    tabs[7].discarded = true;
    tabs[8].loading = true;
    tabs[9].hasBrowser = false;
    const sleeppolicy::BackgroundUnload plan = sleeppolicy::PlanUnloadBackground(tabs, now);
    CHECK((plan.tabs == std::vector<int>{ 2, 9 }) && plan.kept == 4);   // kept: 3, 4, 5 and 7
}

void ProtectionNamesTheFirstReason() {
    TabFacts t = Live(1);
    CHECK(sleeppolicy::ProtectionOf(t, 0) == Protection::None);
    t.keptAwake = true;
    CHECK(sleeppolicy::ProtectionOf(t, 0) == Protection::KeptAwake);
    t.typedText = true;
    CHECK(sleeppolicy::ProtectionOf(t, 0) == Protection::Form);
    t.audioUntilMs = 101;
    CHECK(sleeppolicy::ProtectionOf(t, 100) == Protection::Audio);
    CHECK(sleeppolicy::ProtectionOf(t, 101) == Protection::Form);   // the sound counts up to its tick, not after it
}

void PrioritiesFollowTheLimiters() {
    const std::vector<TabFacts> tabs = Strip();
    // no limiter: only the hidden dock apps run low
    CHECK((PlanOf(tabs, Dock(false), false, false) == std::vector<Change>{ { 501, true }, { 503, true } }));
    // the open side panel keeps the app it shows normal
    CHECK((PlanOf(tabs, Dock(true), false, false) == std::vector<Change>{ { 503, true } }));
    // a limiter, the switch or the battery saver: the background tabs, then the hidden dock app
    const std::vector<Change> low = PlanOf(tabs, Dock(true), true, false);
    CHECK((low == std::vector<Change>{ { 1002, true }, { 1005, true }, { 503, true } }));
    CHECK((PlanOf(tabs, Dock(true), false, true) == low));
    // already set: nothing more to do; switched off: the background tabs go back to normal
    const Priorities applied = { { 1002, true }, { 1005, true }, { 503, true } };
    CHECK(PlanOf(tabs, Dock(true), true, false, applied).empty());
    const PriorityPlan off = sleeppolicy::PlanPriorities(tabs, Dock(true), false, false, applied);
    CHECK((Changes(off) == std::vector<Change>{ { 1002, false }, { 1005, false } }));   // 503 stays low: it is hidden
    CHECK(off.gone.empty());
    // a process that no tab or dock app uses any more is forgotten
    Priorities stale = applied;
    stale[999] = true;
    const PriorityPlan gone = sleeppolicy::PlanPriorities(tabs, Dock(true), true, false, stale);
    CHECK((gone.gone == std::vector<std::uint32_t>{ 999 }) && gone.changes.empty());
}

void ProcessesOnScreenAndSharedWithADockAppStayNormal() {
    // the selected tab shares the process of dock app 0, which the open side panel shows: it stays normal
    std::vector<TabFacts> tabs = Strip();
    tabs[0].pid = 501;
    CHECK((PlanOf(tabs, Dock(true), false, false) == std::vector<Change>{ { 503, true } }));

    // a background tab shares the process of a hidden dock app: the tab wants it normal, the dock app low
    tabs = Strip();
    tabs[1].pid = 501;
    CHECK((PlanOf(tabs, Dock(false), false, false) == std::vector<Change>{ { 501, true }, { 503, true } }));

    // with the limiter on, the background tab makes the shared process low, and the dock app agrees
    CHECK((PlanOf(tabs, Dock(false), true, false) == std::vector<Change>{ { 501, true }, { 1005, true }, { 503, true } }));

    // a dock index that is not one of the apps shows none of them
    tabs = Strip();
    CHECK((PlanOf(tabs, Dock(true, 7), false, false) == std::vector<Change>{ { 501, true }, { 503, true } }));
}

void NetworkLimitCapsTheTabsItShould() {
    CHECK(sleeppolicy::WantedNetLimitKB(0, false, false) == -1);    // no limit: no cap anywhere
    CHECK(sleeppolicy::WantedNetLimitKB(0, true, true) == -1);
    CHECK(sleeppolicy::WantedNetLimitKB(512, false, true) == -1);   // background tabs only: a tab on screen is left alone
    CHECK(sleeppolicy::WantedNetLimitKB(512, false, false) == 512); // a background tab
    CHECK(sleeppolicy::WantedNetLimitKB(512, true, true) == 512);   // all tabs: the tab on screen too
    CHECK(sleeppolicy::WantedNetLimitKB(512, true, false) == 512);
}

}  // namespace

void SleepTests() {
    BatterySaverFollowsTheSwitchAndTheCharge();
    BatterySaverSleepsOneIdleTabAtATime();
    BatterySaverLeavesTheProtectedTabsAlone();
    RamLimitSleepsTheLeastRecentlyUsedTab();
    RamLimitSkipsProtectedTabsAndCountsThem();
    RamLimitPrefersATabThatFreesItsProcess();
    RamLimitTreatsTabsThatShareACandidateProcessAsFreeingIt();
    RamLimitFallsBackToTheOldestWhenNoTabFreesItsProcess();
    RamLimitTreatsATabWithNoProcessAsFreeingOne();
    RamLimitKeepsATabWhoseOnlySharerIsProtected();
    RamLimitIgnoresASharerThatHasNoBrowser();
    SleepBackgroundTabsKeepsWhatMustStayAwake();
    ProtectionNamesTheFirstReason();
    PrioritiesFollowTheLimiters();
    ProcessesOnScreenAndSharedWithADockAppStayNormal();
    NetworkLimitCapsTheTabsItShould();
}
