// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// bench_perf_sample [children]
// Times what the performance panel's process sample costs (docs/PERF-AUDIT.md, finding 1).
// It does not start NeonNet and does not touch its profile. `children` (default 0) dummy `ping`
// processes are started first, to stand in for renderer processes, and are ended on exit.
//
// Build (from the repository root, in an MSVC x64 prompt):
//   cl /nologo /O2 /EHsc /std:c++17 /I src tools\bench_perf_sample.cpp src\perf.cpp
//      /Fobuild\obj\ /Febuild\bench_perf_sample.exe /link ntdll.lib psapi.lib
//
// It prints three things:
//   1. perf::Sample() from src/perf.cpp as it is, p50 / p95 / max over 200 calls, and one
//      perf::TrimWorkingSets();
//   2. where the time of a sample goes: the Toolhelp snapshot, walking it, and the single
//      NtQuerySystemInformation call that holds the same figures (the parked alternative);
//   3. whether the private working set from NtQuerySystemInformation equals the one from
//      GetProcessMemoryInfo, for this process and for the first dummy child.
// Compare numbers only between runs on the same machine, at the same load and the same child count.

#include "perf.h"

#include <tlhelp32.h>
#include <psapi.h>
#include <winternl.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#pragma comment(lib, "ntdll.lib")
#pragma comment(lib, "psapi.lib")

namespace {

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

void Report(const char* name, std::vector<double>& t) {
    std::sort(t.begin(), t.end());
    printf("  %-34s p50=%7.3f  p95=%7.3f  max=%7.3f ms\n", name, t[t.size() / 2], t[t.size() * 95 / 100], t.back());
}

// x64 layout of SYSTEM_PROCESS_INFORMATION as far as the sample needs it (winternl.h hides these fields).
struct SystemProcess {
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LONGLONG WorkingSetPrivateSize;
    ULONG HardFaultCount;
    ULONG NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LONGLONG CreateTime, UserTime, KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    ULONG pad;
    HANDLE UniqueProcessId;
    HANDLE InheritedFromUniqueProcessId;
};

struct Row {
    DWORD pid, parent;
    unsigned long long privateBytes, cpuTime;
};

std::vector<BYTE> g_buf(1 << 20);

bool NtRows(std::vector<Row>& rows) {
    rows.clear();
    for (int tries = 0; tries < 4; tries++) {
        ULONG need = 0;
        const NTSTATUS st = NtQuerySystemInformation(SystemProcessInformation, g_buf.data(), (ULONG)g_buf.size(), &need);
        if (st == (NTSTATUS)0xC0000004L) { g_buf.resize(need + (64 << 10)); continue; }   // STATUS_INFO_LENGTH_MISMATCH
        if (st < 0) return false;
        const BYTE* p = g_buf.data();
        for (;;) {
            const SystemProcess* e = reinterpret_cast<const SystemProcess*>(p);
            rows.push_back({ (DWORD)(ULONG_PTR)e->UniqueProcessId, (DWORD)(ULONG_PTR)e->InheritedFromUniqueProcessId,
                             (unsigned long long)e->WorkingSetPrivateSize, (unsigned long long)(e->UserTime + e->KernelTime) });
            if (!e->NextEntryOffset) break;
            p += e->NextEntryOffset;
        }
        return true;
    }
    return false;
}

// PROCESS_MEMORY_COUNTERS_EX2, spelled out as in perf.cpp.
struct MemCountersEx2 {
    DWORD cb; DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage,
           QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage,
           PrivateUsage, PrivateWorkingSetSize;
    ULONG64 SharedCommitUsage;
};

void ComparePrivate(const std::vector<Row>& rows, DWORD pid, const char* what) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return;
    MemCountersEx2 m{}; m.cb = sizeof(m);
    const BOOL ok = GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS*)&m, sizeof(m));
    CloseHandle(h);
    for (const Row& r : rows) {
        if (r.pid != pid) continue;
        printf("  %-6s pid %5lu  private WS: GetProcessMemoryInfo=%llu KB (ok=%d)  Nt=%llu KB\n",
               what, pid, (unsigned long long)m.PrivateWorkingSetSize / 1024, ok, r.privateBytes / 1024);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const int n = argc > 1 ? atoi(argv[1]) : 0;
    std::vector<PROCESS_INFORMATION> kids;
    for (int i = 0; i < n; i++) {
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        wchar_t cmd[] = L"ping.exe -n 60 127.0.0.1";
        if (CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) kids.push_back(pi);
    }
    Sleep(800);   // let the children start

    printf("children=%d\n1. perf::Sample() as it is\n", (int)kids.size());
    perf::Sample();   // the first call only primes the CPU baseline
    std::vector<double> t;
    size_t sampled = 0;
    for (int i = 0; i < 200; i++) {
        const auto a = Clock::now();
        const perf::Snapshot s = perf::Sample();
        const auto b = Clock::now();
        sampled = s.byPid.size();
        t.push_back(Ms(a, b));
    }
    printf("  processes sampled: %zu\n", sampled);
    Report("perf::Sample()", t);
    {
        const auto a = Clock::now();
        const int trimmed = perf::TrimWorkingSets();
        printf("  TrimWorkingSets(): %d processes, %.3f ms\n", trimmed, Ms(a, Clock::now()));
    }

    printf("2. where the time goes\n");
    std::vector<double> tSnap, tWalk, tNt;
    size_t toolhelpCount = 0;
    for (int i = 0; i < 200; i++) {
        const auto a = Clock::now();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        const auto b = Clock::now();
        size_t c = 0;
        PROCESSENTRY32W e{ sizeof(e) };
        if (Process32FirstW(snap, &e)) do { c++; } while (Process32NextW(snap, &e));
        const auto d = Clock::now();
        CloseHandle(snap);
        toolhelpCount = c;
        tSnap.push_back(Ms(a, b));
        tWalk.push_back(Ms(b, d));
    }
    std::vector<Row> rows;
    for (int i = 0; i < 200; i++) {
        const auto a = Clock::now();
        NtRows(rows);
        tNt.push_back(Ms(a, Clock::now()));
    }
    printf("  system processes: %zu (Toolhelp), %zu (Nt)\n", toolhelpCount, rows.size());
    Report("CreateToolhelp32Snapshot", tSnap);
    Report("Process32First/Next walk", tWalk);
    Report("NtQuerySystemInformation (all)", tNt);

    printf("3. same private working set?\n");
    ComparePrivate(rows, GetCurrentProcessId(), "self");
    if (!kids.empty()) ComparePrivate(rows, kids[0].dwProcessId, "child");

    for (auto& k : kids) { TerminateProcess(k.hProcess, 0); CloseHandle(k.hProcess); CloseHandle(k.hThread); }
    return 0;
}
