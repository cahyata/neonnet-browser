// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for crashreport: marker parsing, percent-encoding, and GitHub issue URL generation.
// Run with: build.ps1 -Test
#include "crashreport.h"
#include "test.h"

namespace {

using crashreport::IssueUrl;
using crashreport::ParsePending;
using crashreport::Pending;
using crashreport::PercentEncode;

void ParsesValidMarker() {
    Pending p;
    const std::string raw =
        "code=0xC0000005 (EXCEPTION_ACCESS_VIOLATION)\r\n"
        "where=NeonNet.dll+0x12345\r\n"
        "time=2026-12-06 18:15:00\r\n";
    CHECK(ParsePending(raw, p));
    CHECK(p.code == "0xC0000005 (EXCEPTION_ACCESS_VIOLATION)");
    CHECK(p.where == "NeonNet.dll+0x12345");
    CHECK(p.time == "2026-12-06 18:15:00");
}

void ParsesSigabrtAndDefaultsWhere() {
    Pending p;
    CHECK(ParsePending("code=SIGABRT\n", p));
    CHECK(p.code == "SIGABRT");
    CHECK(p.where == "<unknown>");
    CHECK(p.time.empty());
}

void RejectsEmptyOrMissingCode() {
    Pending p;
    CHECK(!ParsePending("", p));
    CHECK(!ParsePending("where=NeonNet.dll+0x10\ntime=2026-12-06 18:15:00\n", p));
    CHECK(!ParsePending("code=   \nwhere=NeonNet.dll+0x10\n", p));
    CHECK(!ParsePending("not a key value line\n", p));
}

void PercentEncodesOddCharacters() {
    CHECK(PercentEncode("abcXYZ019-_.~") == "abcXYZ019-_.~");
    CHECK(PercentEncode("a b+c&d=e?f#g/h:i(j)k%l") ==
          "a%20b%2Bc%26d%3De%3Ff%23g%2Fh%3Ai%28j%29k%25l");
    CHECK(PercentEncode("line1\r\nline2") == "line1%0D%0Aline2");
    CHECK(PercentEncode("\xC3\xA9") == "%C3%A9");
}

void BuildsIssueUrlSafely() {
    Pending p;
    p.code = "0xC0000005 (EXCEPTION_ACCESS_VIOLATION)";
    p.where = "NeonNet.dll+0x1A2B";
    p.time = "2026-12-06 18:15:00";

    const std::string url = IssueUrl("cahyata/neonnet-browser", "1.11.2", "158.0.0.0", "10.0.26100", p);
    CHECK(url.rfind("https://github.com/cahyata/neonnet-browser/issues/new?title=", 0) == 0);
    CHECK(url.find("title=Crash%3A%200xC0000005%20%28EXCEPTION_ACCESS_VIOLATION%29%20%28NeonNet%201.11.2%29") != std::string::npos);
    CHECK(url.find("&body=") != std::string::npos);
    CHECK(url.find("NeonNet.dll%2B0x1A2B") != std::string::npos);
    CHECK(url.find("158.0.0.0") != std::string::npos);
    CHECK(url.find("10.0.26100") != std::string::npos);
    // No raw spaces, newlines, or local path hints
    CHECK(url.find(' ') == std::string::npos);
    CHECK(url.find('\n') == std::string::npos);
    CHECK(url.find("AppData") == std::string::npos);
    CHECK(url.find("LOCALAPPDATA") == std::string::npos);
}

}  // namespace

void CrashReportTests() {
    ParsesValidMarker();
    ParsesSigabrtAndDefaultsWhere();
    RejectsEmptyOrMissingCode();
    PercentEncodesOddCharacters();
    BuildsIssueUrlSafely();
}
