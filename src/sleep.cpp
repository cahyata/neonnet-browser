// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "sleep.h"
#include <cstddef>
#include <set>

namespace sleeppolicy {

namespace {

// The automatic sleeps (battery saver, RAM limit) only take a tab with a browser that is neither
// asleep, nor on screen, nor loading.
bool AutoSleepable(const TabFacts& t) { return t.hasBrowser && !t.discarded && !t.inUse && !t.loading; }

// Whether putting `candidate` to sleep frees its renderer process: no other tab that stays awake
// holds the same process. A tab that is asleep already (no browser) does not hold it, and neither
// does another candidate, which goes in turn. A tab with no process (pid 0) frees nothing and is
// held by nothing, so it counts as one, as before. Dock apps are not tabs and are left out.
bool FreesProcess(const std::vector<TabFacts>& tabs, const TabFacts& candidate, unsigned long long nowMs) {
    if (!candidate.pid) return true;
    for (const TabFacts& t : tabs) {
        if (&t == &candidate || t.pid != candidate.pid) continue;
        if (!t.hasBrowser || t.discarded) continue;
        if (!AutoSleepable(t) || ProtectionOf(t, nowMs) != Protection::None) return false;
    }
    return true;
}

}  // namespace

bool BatterySaverActive(bool manual, bool batteryAuto, const Battery& battery) {
    if (manual) return true;
    return batteryAuto && battery.onBattery && battery.hasLevel && battery.percent <= BATTERY_SAVER_PERCENT;
}

Protection ProtectionOf(const TabFacts& tab, unsigned long long nowMs) {
    if (nowMs < tab.audioUntilMs) return Protection::Audio;
    if (tab.typedText) return Protection::Form;
    if (tab.keptAwake) return Protection::KeptAwake;
    return Protection::None;
}

PriorityPlan PlanPriorities(const std::vector<TabFacts>& tabs, const DockFacts& dock, bool bgLimit,
                            bool batterySaver, const Priorities& applied) {
    // Processes that must not slow down: those of the tabs on screen, and the dock app the open side panel shows.
    std::set<std::uint32_t> inUse;
    for (const TabFacts& t : tabs) {
        if (t.pid && t.inUse) inUse.insert(t.pid);
    }
    if (dock.panelOpen && dock.active >= 0 && dock.active < DOCK_APPS && dock.pids[static_cast<std::size_t>(dock.active)]) {
        inUse.insert(dock.pids[static_cast<std::size_t>(dock.active)]);
    }

    PriorityPlan plan;
    Priorities state = applied;     // the priorities once the changes so far are made
    std::set<std::uint32_t> live;   // the processes that some tab or dock app still uses
    // A change is made only when the process is not at that priority yet, and `state` follows each one.
    auto want = [&](std::uint32_t pid, bool low) {
        live.insert(pid);
        const auto it = state.find(pid);
        const bool isLow = it != state.end() && it->second;
        if (isLow == low) return;
        plan.changes.push_back({ pid, low });
        state[pid] = low;
    };
    const bool limiterOn = bgLimit || batterySaver;
    for (const TabFacts& t : tabs) {
        if (t.pid) want(t.pid, limiterOn && !inUse.count(t.pid));
    }
    for (std::uint32_t pid : dock.pids) {
        if (pid) want(pid, !inUse.count(pid));   // a hidden dock app always runs low
    }
    for (const auto& entry : applied) {
        if (!live.count(entry.first)) plan.gone.push_back(entry.first);
    }
    return plan;
}

int WantedNetLimitKB(int limitKB, bool limitAllTabs, bool inUse) {
    const bool cap = limitKB > 0 && (limitAllTabs || !inUse);
    return cap ? limitKB : -1;
}

int BatterySleepPick(const std::vector<TabFacts>& tabs, bool batterySaver, unsigned long long lastSleepMs,
                     unsigned long long nowMs) {
    if (!batterySaver || nowMs - lastSleepMs < SLEEP_COOLDOWN_MS) return 0;
    for (const TabFacts& t : tabs) {
        if (!AutoSleepable(t) || nowMs - t.lastActiveMs < IDLE_BEFORE_SLEEP_MS) continue;
        if (ProtectionOf(t, nowMs) != Protection::None) continue;
        return t.id;
    }
    return 0;
}

RamPick RamSleepPick(const std::vector<TabFacts>& tabs, int limitMb, unsigned long long totalBytes,
                     unsigned long long lastSleepMs, unsigned long long nowMs) {
    RamPick pick;
    if (!limitMb || totalBytes <= static_cast<unsigned long long>(limitMb) * 1024 * 1024) return pick;
    if (nowMs - lastSleepMs < SLEEP_COOLDOWN_MS) return pick;
    const TabFacts* freeOldest = nullptr;     // its process goes with it: no tab that stays awake uses it
    const TabFacts* sharedOldest = nullptr;   // it shares its process with a tab that stays awake
    for (const TabFacts& t : tabs) {
        if (!AutoSleepable(t)) continue;
        if (ProtectionOf(t, nowMs) != Protection::None) {
            pick.blocked++;
            continue;
        }
        const TabFacts*& oldest = FreesProcess(tabs, t, nowMs) ? freeOldest : sharedOldest;
        if (!oldest || t.lastActiveMs < oldest->lastActiveMs) oldest = &t;
    }
    if (freeOldest) pick.tab = freeOldest->id;
    else if (sharedOldest) pick.tab = sharedOldest->id;
    return pick;
}

BackgroundUnload PlanUnloadBackground(const std::vector<TabFacts>& tabs, unsigned long long nowMs) {
    BackgroundUnload plan;
    for (const TabFacts& t : tabs) {
        if (t.active || !t.hasBrowser || t.discarded) continue;
        if (ProtectionOf(t, nowMs) != Protection::None) {
            plan.kept++;
            continue;
        }
        if (!t.inUse) plan.tabs.push_back(t.id);   // a pane of split view stays on screen
    }
    return plan;
}

}  // namespace sleeppolicy
