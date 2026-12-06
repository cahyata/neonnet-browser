// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the launchargs module (src/launchargs.h): what NeonNet reads from its command line.
// Run with: build.ps1 -Test

#include "launchargs.h"
#include "test.h"

using launchargs::Launch;
using launchargs::Parse;

namespace {

const std::wstring EXE = L"C:\\NeonNet\\NeonNet.exe";

Launch Of(std::vector<std::wstring> args, const std::wstring& raw) {
    args.insert(args.begin(), EXE);
    return Parse(args, raw);
}

void Switches() {
    Launch l = Of({}, L"\"C:\\NeonNet\\NeonNet.exe\"");
    CHECK(!l.uninstall && !l.incognito && l.purgePid == 0 && l.address.empty());

    l = Of({ L"--uninstall" }, L"NeonNet.exe --uninstall");
    CHECK(l.uninstall);
    l = Of({ L"--NeonNet-Incognito", L"https://example.com/" }, L"NeonNet.exe --NeonNet-Incognito https://example.com/");
    CHECK(l.incognito && l.address == L"https://example.com/");

    l = Of({ L"--neonnet-purge-incognito=1234" }, L"");
    CHECK(l.purgePid == 1234);
    l = Of({ L"--neonnet-purge-incognito=4294967295" }, L"");
    CHECK(l.purgePid == 4294967295u);
    for (const wchar_t* bad : { L"--neonnet-purge-incognito=", L"--neonnet-purge-incognito=0", L"--neonnet-purge-incognito=12a",
                                L"--neonnet-purge-incognito=4294967296", L"--neonnet-purge-incognito=00000000001",
                                L"--neonnet-purge-incognito=-1", L"x--neonnet-purge-incognito=12" })
        CHECK(Of({ bad }, L"").purgePid == 0);

    l = Of({ L"--NeonNet-Log" }, L"NeonNet.exe --NeonNet-Log");
    CHECK(l.log && !l.incognito && l.address.empty());
    CHECK(!Of({ L"--neonnet-log=1" }, L"").log && !Of({ L"--enable-logging" }, L"").log);

    // the first address counts; other switches are Chromium's
    l = Of({ L"--enable-logging", L"example.com", L"other.com" }, L"");
    CHECK(l.address == L"example.com");
}

void SingleArgument() {
    // a link that closes the quote and adds switches of its own stays one address
    const std::wstring link = L"https://example.com/\" --uninstall --neonnet-incognito --neonnet-log --gpu-launcher=\"calc";
    const std::wstring raw = L"\"" + EXE + L"\" --single-argument " + link;
    Launch l = Of({ L"--single-argument", L"https://example.com/ --uninstall", L"--neonnet-incognito", L"--neonnet-log", L"--gpu-launcher=calc" }, raw);
    CHECK(!l.uninstall && !l.incognito && !l.log && l.purgePid == 0);
    CHECK(l.address == link);

    l = Of({ L"--single-argument", L"--neonnet-purge-incognito=99" },
           L"\"" + EXE + L"\" --single-argument --neonnet-purge-incognito=99");
    CHECK(l.purgePid == 0 && l.address == L"--neonnet-purge-incognito=99");

    // spaces in a file path stay; spaces at the end go
    l = Of({ L"--single-argument", L"C:\\My", L"Pages\\a.html" }, L"NeonNet.exe --single-argument C:\\My Pages\\a.html  ");
    CHECK(l.address == L"C:\\My Pages\\a.html");

    // switches before it still count (the incognito window is started this way)
    l = Of({ L"--neonnet-incognito", L"--single-argument", L"https://example.com/" },
           L"NeonNet.exe --neonnet-incognito --single-argument https://example.com/");
    CHECK(l.incognito && l.address == L"https://example.com/");

    // nothing after it: no address
    l = Of({ L"--single-argument" }, L"NeonNet.exe --single-argument");
    CHECK(l.address.empty());
    l = Of({ L"--single-argument" }, L"NeonNet.exe --single-argument ");
    CHECK(l.address.empty());
}

}  // namespace

void LaunchArgsTests() {
    Switches();
    SingleArgument();
}
