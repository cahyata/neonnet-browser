// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What NeonNet is asked to do when it starts: the switches it reads itself and the address to open.
// No CEF and no Windows calls: main.cpp splits the command line (CommandLineToArgvW()) and passes the
// pieces with the raw line.
//
// Windows starts NeonNet for a web link with the command browserreg.h registers,
// "<exe>" --single-argument %1. %1 is the link as the program that opened it wrote it, so it may
// hold quotes and spaces that would otherwise split into switches of their own (--uninstall,
// --neonnet-incognito, or one of Chromium's). Chromium reads everything after "--single-argument "
// as one argument and no switch after it; this module reads the line the same way, so NeonNet and
// Chromium agree on what was asked.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace launchargs {

inline constexpr wchar_t SINGLE_ARGUMENT[] = L"--single-argument";
inline constexpr wchar_t INCOGNITO[] = L"--neonnet-incognito";
inline constexpr wchar_t PURGE_INCOGNITO[] = L"--neonnet-purge-incognito=";
inline constexpr wchar_t UNINSTALL[] = L"--uninstall";
inline constexpr wchar_t LOG[] = L"--neonnet-log";

struct Launch {
    bool uninstall = false;
    bool incognito = false;
    bool log = false;        // write the engine's warnings and errors to debug.log for this run
    uint32_t purgePid = 0;   // the incognito window to clean up after; 0 when this is not the helper
    std::wstring address;    // the first argument that is not a switch, as given; empty when none
};

// argv: the command line split as CommandLineToArgvW() splits it, the program first. raw: the whole
// line (GetCommandLineW()). Switches count only before --single-argument and only as a whole argument
// of their own; the purge helper's needs a non-zero process id of at most ten digits that fits in
// 32 bits. After --single-argument the rest of the raw line, without the space that follows it and
// trimmed of spaces at the end, is the address.
Launch Parse(const std::vector<std::wstring>& argv, std::wstring_view raw);

}  // namespace launchargs
