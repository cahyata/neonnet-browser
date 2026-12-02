// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "perfpanel.h"

namespace perfpanel {

namespace {

// The bytes of `pid` in the snapshot, 0 when it is not there any more.
unsigned long long BytesOf(const Inputs& in, std::uint32_t pid) {
    const auto it = in.bytesByPid.find(pid);
    return it == in.bytesByPid.end() ? 0 : it->second;
}

}  // namespace

Breakdown Measure(const Inputs& in) {
    // Tabs and dock apps per process: tabs that share a process (same site, related windows) count
    // once for it, and so does a dock app in the process of a tab.
    Breakdown b;
    for (std::uint32_t pid : in.tabPids) if (pid) b.users[pid]++;
    for (std::uint32_t pid : in.dockPids) if (pid) b.users[pid]++;
    for (const auto& u : b.users) b.tabs += BytesOf(in, u.first);

    // The toolbar and the panel are NeonNet itself, unless a tab or dock app runs in them. The panel
    // may share the toolbar's process, which is then added once.
    unsigned long long ui = 0;
    if (in.chromePid && !b.users.count(in.chromePid)) ui += BytesOf(in, in.chromePid);
    if (in.panelPid && in.panelPid != in.chromePid && !b.users.count(in.panelPid)) ui += BytesOf(in, in.panelPid);
    b.browser = in.browserProcess + ui;

    // Everything else that NeonNet started: the GPU, the network and the utility processes.
    const unsigned long long counted = b.browser + b.tabs;
    b.engine = in.total > counted ? in.total - counted : 0;
    return b;
}

}  // namespace perfpanel
