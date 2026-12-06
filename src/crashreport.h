// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Pure helpers for post-crash reporting: parses the crash.pending marker written by crash.cpp,
// percent-encodes query values, and builds the GitHub new-issue URL without including crash.log
// contents, local file paths, or visited URLs. No CEF and no Windows calls.
#pragma once

#include <string>

namespace crashreport {

struct Pending {
    std::string code;   // e.g. "0xC0000005 (EXCEPTION_ACCESS_VIOLATION)" or "SIGABRT"
    std::string where;  // e.g. "NeonNet.dll+0x12345" or "<unknown>"
    std::string time;   // e.g. "2026-12-06 18:15:00"
};

// Parses key=value lines from crash.pending. Returns true when a non-empty `code` was found.
bool ParsePending(const std::string& raw, Pending& out);

// RFC 3986 percent-encoding for URL query values (unreserved A-Za-z0-9-_.~ stay as-is).
std::string PercentEncode(const std::string& s);

// Builds https://github.com/<repo>/issues/new?title=...&body=... with pre-filled crash details.
std::string IssueUrl(const std::string& repo,
                     const std::string& neonnetVer,
                     const std::string& chromiumVer,
                     const std::string& windowsVer,
                     const Pending& crash);

}  // namespace crashreport
