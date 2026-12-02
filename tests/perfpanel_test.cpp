// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the performance panel's memory breakdown (perfpanel.h) through its interface: how the
// memory of the processes NeonNet started splits into the browser, the tabs and dock apps, and the
// engine. No windows, no CEF and no real processes are involved.
// Run with: build.ps1 -Test
#include "perfpanel.h"
#include "test.h"

namespace {

using perfpanel::Breakdown;
using perfpanel::Inputs;

constexpr unsigned long long MB = 1024ull * 1024;

// A process snapshot of three processes: 500 is the toolbar, 600 the panel, 1001 a tab.
Inputs Snapshot() {
    Inputs in;
    in.total = 300 * MB;
    in.browserProcess = 40 * MB;
    in.bytesByPid = { { 500, 20 * MB }, { 600, 10 * MB }, { 1001, 30 * MB } };
    in.chromePid = 500;
    in.panelPid = 600;
    return in;
}

void TabsSharingAProcessCountItOnce() {
    Inputs in;
    in.total = 300 * MB;
    in.bytesByPid = { { 1001, 60 * MB }, { 1002, 40 * MB } };
    in.tabPids = { 1001, 1001 };
    const Breakdown b = perfpanel::Measure(in);
    CHECK(b.users.size() == 1 && b.users.at(1001) == 2);
    CHECK(b.tabs == 60 * MB);   // both tabs count their shared process once
    CHECK(b.browser == 0);
    CHECK(b.engine == 240 * MB);
}

void ADockAppInTheProcessOfATabCountsItOnce() {
    Inputs in;
    in.total = 100 * MB;
    in.bytesByPid = { { 1001, 70 * MB } };
    in.tabPids = { 1001 };
    in.dockPids = { 1001, 0, 0 };
    const Breakdown b = perfpanel::Measure(in);
    CHECK(b.users.size() == 1 && b.users.at(1001) == 2);
    CHECK(b.tabs == 70 * MB);
    CHECK(b.engine == 30 * MB);
}

void EveryTabAndDockAppIsCountedInUsers() {
    Inputs in;
    in.bytesByPid = { { 1001, 10 * MB } };
    in.tabPids = { 1001, 0, 1002, 1001 };   // 0: a tab with no process yet
    in.dockPids = { 1002, 0, 1003 };        // 0: a dock app not started
    const Breakdown b = perfpanel::Measure(in);
    CHECK(b.users.size() == 3);
    CHECK(b.users.at(1001) == 2);
    CHECK(b.users.at(1002) == 2);   // a tab and a dock app share it
    CHECK(b.users.at(1003) == 1);
    CHECK(b.users.count(0) == 0);
    CHECK(b.tabs == 10 * MB);       // only 1001 is still in the snapshot
}

void TheToolbarIsBrowserMemoryUnlessATabUsesIt() {
    Inputs in;
    in.total = 200 * MB;
    in.browserProcess = 50 * MB;
    in.bytesByPid = { { 500, 20 * MB }, { 1001, 30 * MB } };
    in.chromePid = 500;
    Breakdown b = perfpanel::Measure(in);
    CHECK(b.browser == 70 * MB);   // NeonNet's process and the toolbar process
    CHECK(b.tabs == 0);
    CHECK(b.engine == 130 * MB);

    in.tabPids = { 500 };   // a tab runs in the toolbar's process: it is the tab's memory
    b = perfpanel::Measure(in);
    CHECK(b.browser == 50 * MB);
    CHECK(b.tabs == 20 * MB);
    CHECK(b.users.at(500) == 1);
    CHECK(b.engine == 130 * MB);
}

void ThePanelIsCountedOnceAndOnlyWhileNoTabUsesIt() {
    Inputs in = Snapshot();
    Breakdown b = perfpanel::Measure(in);
    CHECK(b.browser == 70 * MB);   // 40 + the toolbar's 20 + the panel's 10
    CHECK(b.tabs == 0);
    CHECK(b.engine == 230 * MB);

    in.panelPid = 500;   // the panel shares the toolbar's process: added once
    b = perfpanel::Measure(in);
    CHECK(b.browser == 60 * MB);
    CHECK(b.engine == 240 * MB);

    in.panelPid = 600;   // a tab runs in the panel's process: the tab counts it
    in.tabPids = { 600 };
    b = perfpanel::Measure(in);
    CHECK(b.browser == 60 * MB);
    CHECK(b.tabs == 10 * MB);
    CHECK(b.users.at(600) == 1);
    CHECK(b.engine == 230 * MB);

    in.tabPids.clear();
    in.panelPid = 0;     // no panel open
    b = perfpanel::Measure(in);
    CHECK(b.browser == 60 * MB);
}

void AProcessThatHasGoneCountsNothing() {
    Inputs in;
    in.total = 90 * MB;
    in.browserProcess = 30 * MB;
    in.bytesByPid = { { 500, 5 * MB } };
    in.chromePid = 500;
    in.tabPids = { 1001 };          // neither is in the snapshot any more
    in.dockPids = { 1002, 0, 0 };
    const Breakdown b = perfpanel::Measure(in);
    CHECK(b.browser == 35 * MB);
    CHECK(b.tabs == 0);
    CHECK(b.users.at(1001) == 1 && b.users.at(1002) == 1);
    CHECK(b.engine == 55 * MB);
}

void TheEngineIsNeverNegative() {
    Inputs in;
    in.total = 100 * MB;
    in.browserProcess = 80 * MB;
    in.bytesByPid = { { 1001, 50 * MB } };
    in.tabPids = { 1001 };
    CHECK(perfpanel::Measure(in).engine == 0);   // the parts are over the total: not below zero

    in.total = 130 * MB;   // exactly the parts
    CHECK(perfpanel::Measure(in).engine == 0);

    in.total = 140 * MB;   // what is left is the engine's
    CHECK(perfpanel::Measure(in).engine == 10 * MB);
}

}  // namespace

void PerfPanelTests() {
    TabsSharingAProcessCountItOnce();
    ADockAppInTheProcessOfATabCountsItOnce();
    EveryTabAndDockAppIsCountedInUsers();
    TheToolbarIsBrowserMemoryUnlessATabUsesIt();
    ThePanelIsCountedOnceAndOnlyWhileNoTabUsesIt();
    AProcessThatHasGoneCountsNothing();
    TheEngineIsNeverNegative();
}
