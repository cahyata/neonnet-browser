# Performance audit

Work notes from the performance and memory-management audit of 2026-12-07 (`src/` and `ui/`). It records what was measured, what was only read from the code, and what is still unmeasured. Read it before proposing a performance change, so an idea that was already tried or rejected is not run again.

> [!NOTE]
> Scope and limits: static reading of `src/perf.cpp`, `src/sleep.cpp`, `src/webrules.cpp`, `src/history.cpp`, the timers and containers in `src/main.cpp`, and the polling and animation code in `ui/`, plus two micro-benchmarks of the Windows calls (`tools/bench_perf_sample.cpp`). NeonNet itself was not started, because `build/app` shares its profile with the installed browser (see `AGENTS.md`). No figure below is a live RAM or CPU measurement of the browser.

## Verdict

The memory management is sound by design. What is measured to be wrong is one cost on the window thread (finding 1). What is a product decision is that every limiter is off by default (finding 2).

What already works well:

- **Right metric.** `perf.cpp` reads the private working set of each process, so shared memory is not counted twice.
- **Tested policy.** `sleep.cpp` has no CEF and no window code and is covered by `tests/sleep_test.cpp`. Tabs with sound, typed text or a keep-awake site are protected. The selected tab and the panes of split view are never put to sleep. Automatic sleeps are 5 seconds apart.
- **Process priority.** Background tabs and the hidden dock apps run at below-normal priority with EcoQoS.
- **Bounded data.** History 20,000, closed tabs 25, downloads 500, hosts per tab 40. `g_tabBlocks` is erased when a browser closes.
- **Cheap hot paths.** The blocklist is one arena of `string_view`s found by binary search, loaded on a thread. History is saved on a thread.
- **Quiet when idle.** The panel is a browser only while open, and `TIMER_PERF` is killed when nothing needs it. The downloads page polls only while visible, and the new tab cat stops blinking when the page is hidden.

## Findings

| # | Finding | Status |
|---|---|---|
| 1 | `perf::Sample()` ran on the window thread from `WM_TIMER` (`OnPerfTimer()`). | Fixed in code and merged; the app builds and the tests pass, but the effect in the running app is not measured. |
| 2 | Every limiter is off by default: `RamLimitMB` 0, `BgLimit`, `BatterySaver` and `BatteryAuto` off (`settings.cpp`). Out of the box no tab is ever put to sleep. | Open. Product decision, not a bug. Turning `BatteryAuto` on by default would only act at 25% charge or less, unplugged. |
| 3 | `RamSleepPick()` was plain least-recently-used. It ignored whether a tab's renderer process is shared, so it could put to sleep an old tab whose process another awake tab holds, which frees little. | Fixed in code and merged (tests cover the rule); the saving in the running app is not measured. It still ignores how much memory a tab holds, on purpose. |
| 4 | `TrimWorkingSets()` ran on the window thread: 65 ms for 61 processes. Only the Clean memory button starts it, and the result is not a lasting saving (the page already says so). | Fixed in code and merged; not run in the app. |
| 5 | `docs/ARCHITECTURE.md` gave 4 s for the panel timer and 1.2 s for the trim delay. The code uses 10 s (`UpdatePerfTimer()`) and 900 ms (`CleanMemory()`). | Fixed. |
| 6 | The profile folder is 827 MB, of which Code Cache is 449 MB, Cache 132 MB and Service Worker 90 MB. This is disk, not RAM. | Checked, not a problem. Chromium bounds each of these caches, nothing in it is stale, and "Clear cache" empties it. No change needed. See "Finding 6: checked" below. |
| 7 | The sentence about the 10 s timer in "Performance panel" said the app pushes data every 10 s when only a limiter is on, but `PushPerf()` returns early while the panel is closed. | Fixed: the sentence now says the timer samples every 2 s (panel open) or 10 s (closed, a limiter on), and the push happens only while the panel is open. |

### Finding 1: measured

`perf::Sample()` was called with 0, 10 and 30 dummy child processes on a machine with 289 system processes. 200 samples each, release build (`/O2`).

| Children | Sampled | p50 | p95 | max |
|---|---|---|---|---|
| 0 | 1 | 13.5 ms | 19.2 ms | 46.1 ms |
| 10 | 21 | 13.8 ms | 18.7 ms | 50.8 ms |
| 30 | 61 | 15.7 ms | 21.7 ms | 68.3 ms |

The cost does not grow with the number of NeonNet processes. It is the snapshot of the whole system. One 60 Hz frame is 16.6 ms, so a tick can drop a frame.

| Step | p50 |
|---|---|
| `CreateToolhelp32Snapshot` | 8.6 ms |
| Walking the process list | 4.2 ms |
| One `NtQuerySystemInformation(SystemProcessInformation)` for everything | 5.9 ms |

`NtQuerySystemInformation` returns parent id, private working set and CPU time in one call. Its private working set matched `GetProcessMemoryInfo` exactly for this process (1748 KB) and for a child (1236 KB). It would save about 7 ms per sample and the per-process `OpenProcess` calls, but it is a semi-documented API and still 6 ms on the window thread. Moving the sample to a worker thread removes the stall, so that is the chosen fix. The `NtQuerySystemInformation` route is parked.

### Finding 6: checked

Measured on the profile of the installed browser, NeonNet closed, folder contents read only (2026-12-07):

| Folder | Size | Files |
|---|---|---|
| `Default\Code Cache\js` | 297.5 MB | 2046 |
| `Default\Code Cache\wasm` | 151.9 MB | 38 |
| `Default\Cache\Cache_Data` (HTTP cache) | 132.8 MB | 837 |

What was found out:

- **It is bounded.** Chromium issue 40127596 (a Code Cache that grew to 100,000 files) says the size of each of the HTTP, JS and WASM caches comes from the free space of the disk, capped at 480 MB each, not counting overhead. Each of the three above is under that. The cap is the figure from 2020 and was not re-checked for CEF 158.
- **Nothing in it is stale.** V8 cannot reuse cached code across versions, so entries from before a CEF update would be dead weight. Every js and wasm file is dated 1 December 2026 or later, the day of the update to Chromium 158 (`cef_version.txt`), so none predates it. The cache refilled to 449 MB in about six days of use.
- **It is not padded on disk.** The js files take 302 MB of NTFS clusters for 297 MB of data (4 KB clusters). The issue's report of twice the size does not apply here.
- **"Clear cache" removes it.** NeonNet's clear-data step sends `Network.clearBrowserCache` (`WinEraser::ClearCache()`). In Chromium's current source that command removes `DATA_TYPE_CACHE`, which calls both `ClearHttpCache` and `storage_partition->ClearCodeCaches`. This was read from the `main` branch, not from branch 158, and was not tried in the running app.

So no change is needed. What stays unknown: whether the Code Cache has a cap different from 480 MB in CEF 158, and whether "Clear cache" really empties the folder in the app (a quick check once the profile is backed up: clear the cache, then look at the folder).

### Ledger

| Idea | Baseline to result | Verdict | Why |
|---|---|---|---|
| Sample on a worker thread | 13.5 ms (46-68 ms spikes) on the window thread to 0 | Merged, not yet measured | The window thread no longer calls `perf::Sample()`, which the code shows. Revert it if a run of the app shows the panel's numbers changed or the tick is still there. |
| One `NtQuerySystemInformation` instead of the toolhelp snapshot | 13.5 ms to about 6 ms | Parked | Smaller gain than the thread move and a less stable API. Revisit only if the sample must stay on the window thread. |
| Trim the working sets on a worker thread | 65 ms for 61 processes on the window thread to 0 | Merged, not yet measured | Same pattern as the sample. Only the Clean memory button uses it. |
| RAM limit prefers a tab that frees its renderer process | not measured | Merged, not yet measured | Assumes that putting to sleep a tab that shares a process with an awake tab frees little. That was not measured: the tab's own page memory is released either way. Cost: a recently used tab with its own process can now go before an older tab that shares one. Revert it if a run shows the old order saved as much RAM, or if people notice recent tabs sleeping. |
| Rank the RAM limit's pick by how much memory a tab holds | not tried | Rejected for now | A big tab used a moment ago would go before a small one left alone for days. That is a product decision, not a performance one. |

## Reproducing the numbers

`tools/bench_perf_sample.cpp` is the harness behind finding 1. It links `src/perf.cpp` as it is, starts N dummy `ping` processes to stand in for renderers, and prints the three tables above (the sample, where its time goes, and whether the two private working sets agree). It does not start NeonNet and does not touch its profile. The build command is in the file header. Compare runs only on the same machine, at the same load, with the same child count: a run on the same machine a few hours later gave 14.1 ms p50 at 10 children, against 13.8 ms above, so differences under about 1 ms are noise.

## Not measured

These need NeonNet running, after `HKCU\Software\NeonNet` and `%LOCALAPPDATA%\NeonNet` are backed up:

- RAM per tab, and the browser's idle RAM with N tabs.
- Whether a sleeping tab really gives its renderer memory back, in particular when two tabs share a process.
- Idle CPU and wake-ups per second with the panel closed and every limiter off.
- The effect of turning `BatteryAuto` on, on a laptop.
- For finding 6: after "Clear cache" in the app, `Default\Code Cache\js` and `wasm` are empty or nearly so.
- For finding 3: with two tabs of one site and two of another open, the RAM limit puts to sleep the pair that frees a process before one that does not, and the RAM total falls faster than with the old order.
- For finding 4: pressing Clean memory with the panel open does not stall the window, and the panel shows the figures from after the trim.
- For the fix to finding 1: the panel shows the same memory and CPU figures as before, and opening it shows figures at once; closing NeonNet with the panel open and a sample in flight is quick and clean (no hang, no crash report); the RAM limit and the background limiter still act; and the window-thread time per tick is gone from a trace, for example the frame time with the panel open at the 2 s timer.

## Review of the thread move (finding 1)

The worker-thread change was merged on 2026-12-07 (`perf(main): take the process snapshot off the window thread`). After the merge the app built and the tests passed (53317 checks, 0 failed). The app was not started. This is the review of its diff in `src/main.cpp`:

- One sample at a time: `s_perfBusy.exchange(true)` guards the only call to `perf::Sample()`, which is inside the worker. A request that arrives while one runs waits in `s_perfWaiting` and gets a fresh sample afterwards, so the follow-up after the trim still sees post-trim figures.
- All `g.*` perf fields and the tab fields are written in `ApplyPerfSnapshot()` on the window thread. The worker touches only `perf::Sample()` and `PostMessageW`.
- Closing: `BeginClose()` sets `g.closing`, then joins the thread. A second join after `CefRunMessageLoop()` covers a window torn down without `BeginClose()`. A queued result is dropped by the `WM_APP_PERF` handler. The join cannot deadlock, because the worker never waits on the window thread.
- A failed `PostMessageW` deletes the posted function.
- Order inside the completion is the same as before: priorities, RAM limit, panel push.
- No synchronous `perf::Sample()` is left. The four old callers (`OnPerfTimer`, `SetPanelOpen`, `OnPerfCommand`, the `TIMER_TRIM` handler) now use `RequestPerfSample()`. `perf::TrimWorkingSets()` and `perf::Started()` use no module state, so they may still run on the window thread.

Small points, none blocking:

- `SetPanelOpen(true)` now also pushes the figures when the sample arrives. Before it only sampled.
- If `PostMessageW` ever failed while the window is alive (full message queue), `s_perfBusy` would stay set and sampling would stop for the rest of the run. Very unlikely.
- A result posted but not yet handled when the loop ends leaks one small object at exit.
- Nothing tests this code. It is glue in `main.cpp`, so the unit tests only prove it compiles. Only a run of the app shows that it works.
