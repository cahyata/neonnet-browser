// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The memory breakdown of the performance panel (see docs/ARCHITECTURE.md, "Performance panel"): how
// the memory of the processes NeonNet started splits into NeonNet's own browser (its process, the
// toolbar and the panel), the tabs and dock apps, and the engine (GPU, network, utility). Facts go
// in, figures come out. No windows, no CEF and no processes: main.cpp reads the process snapshot
// (perf::Sample()) and asks here.
//
// Memory is in bytes, and a pid of 0 means that there is no such process.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace perfpanel {

struct Inputs {
    unsigned long long total = 0;            // all processes, bytes
    unsigned long long browserProcess = 0;   // NeonNet's own process
    std::map<std::uint32_t, unsigned long long> bytesByPid;
    std::vector<std::uint32_t> tabPids;      // one entry per tab, 0 = no process; repeats when tabs share one
    std::array<std::uint32_t, 3> dockPids{}; // the dock apps, 0 = not started
    std::uint32_t chromePid = 0, panelPid = 0;
};

struct Breakdown {
    unsigned long long browser = 0;   // NeonNet itself: its process plus the toolbar and panel processes no tab or dock app uses
    unsigned long long tabs = 0;      // the processes of tabs and dock apps, each counted once
    unsigned long long engine = 0;    // the rest (GPU, network, utility), never below 0
    std::map<std::uint32_t, int> users;   // tabs and dock apps per process
};

// The breakdown of a process snapshot. Tabs that share a process count that process once, and so
// does a dock app in the process of a tab. A process that has already gone counts as 0 bytes.
Breakdown Measure(const Inputs& in);

}  // namespace perfpanel
