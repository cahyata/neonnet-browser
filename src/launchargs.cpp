// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "launchargs.h"

namespace launchargs {
namespace {

bool IsSwitch(std::wstring_view arg, std::wstring_view name) {
    if (arg.size() != name.size()) return false;
    for (size_t i = 0; i < arg.size(); i++) {
        wchar_t a = arg[i], b = name[i];
        if (a >= L'A' && a <= L'Z') a = (wchar_t)(a - L'A' + L'a');
        if (a != b) return false;
    }
    return true;
}

// "--neonnet-purge-incognito=<pid>": the pid, or 0 when the argument is not that switch.
uint32_t PurgePid(std::wstring_view arg) {
    const std::wstring_view key = PURGE_INCOGNITO;
    if (arg.substr(0, key.size()) != key) return 0;
    const std::wstring_view digits = arg.substr(key.size());
    if (digits.empty() || digits.size() > 10) return 0;
    unsigned long long value = 0;
    for (wchar_t c : digits) {
        if (c < L'0' || c > L'9') return 0;
        value = value * 10 + (unsigned long long)(c - L'0');
    }
    return value > 0xFFFFFFFFull ? 0 : (uint32_t)value;
}

}  // namespace

Launch Parse(const std::vector<std::wstring>& argv, std::wstring_view raw) {
    Launch launch;
    for (size_t i = 1; i < argv.size(); i++) {
        const std::wstring& arg = argv[i];
        if (arg == SINGLE_ARGUMENT) {
            // As Chromium does: find the switch in the raw line and take what follows its space.
            const size_t at = raw.find(SINGLE_ARGUMENT);
            launch.address.clear();
            if (at == std::wstring_view::npos) break;
            const size_t from = at + std::wstring_view(SINGLE_ARGUMENT).size() + 1;
            if (from >= raw.size()) break;
            std::wstring_view rest = raw.substr(from);
            while (!rest.empty() && (rest.back() == L' ' || rest.back() == L'\t')) rest.remove_suffix(1);
            launch.address = std::wstring(rest);
            break;
        }
        if (IsSwitch(arg, UNINSTALL)) launch.uninstall = true;
        else if (IsSwitch(arg, INCOGNITO)) launch.incognito = true;
        else if (IsSwitch(arg, LOG)) launch.log = true;
        else if (const uint32_t pid = PurgePid(arg)) { if (!launch.purgePid) launch.purgePid = pid; }
        else if (!arg.empty() && arg[0] != L'-' && launch.address.empty()) launch.address = arg;
    }
    return launch;
}

}  // namespace launchargs
