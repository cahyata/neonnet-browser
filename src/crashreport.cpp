// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "crashreport.h"

#include <cctype>

namespace crashreport {
namespace {

std::string Trim(std::string s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

bool IsUnreserved(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.' || c == '~';
}

}  // namespace

bool ParsePending(const std::string& raw, Pending& out) {
    out = Pending{};
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t nl = raw.find('\n', pos);
        std::string line = nl == std::string::npos ? raw.substr(pos) : raw.substr(pos, nl - pos);
        pos = nl == std::string::npos ? raw.size() : nl + 1;
        line = Trim(line);
        if (line.empty()) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(line.substr(0, eq));
        std::string val = Trim(line.substr(eq + 1));
        if (key == "code") out.code = val;
        else if (key == "where") out.where = val;
        else if (key == "time") out.time = val;
    }
    if (out.code.empty()) return false;
    if (out.where.empty()) out.where = "<unknown>";
    return true;
}

std::string PercentEncode(const std::string& s) {
    static const char HEX[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (IsUnreserved(c)) {
            out.push_back((char)c);
        } else {
            out.push_back('%');
            out.push_back(HEX[(c >> 4) & 0xF]);
            out.push_back(HEX[c & 0xF]);
        }
    }
    return out;
}

std::string IssueUrl(const std::string& repo,
                     const std::string& neonnetVer,
                     const std::string& chromiumVer,
                     const std::string& windowsVer,
                     const Pending& crash) {
    const std::string r = repo.empty() ? "cahyata/neonnet-browser" : repo;
    const std::string nv = neonnetVer.empty() ? "unknown" : neonnetVer;
    const std::string cv = chromiumVer.empty() ? "unknown" : chromiumVer;
    const std::string wv = windowsVer.empty() ? "unknown" : windowsVer;
    const std::string code = crash.code.empty() ? "unknown" : crash.code;
    const std::string where = crash.where.empty() ? "<unknown>" : crash.where;

    const std::string title = "Crash: " + code + " (NeonNet " + nv + ")";
    std::string body =
        "**Environment**\n"
        "- NeonNet: " + nv + "\n"
        "- Chromium: " + cv + "\n"
        "- Windows: " + wv + "\n\n"
        "**Crash details**\n"
        "- Error code: " + code + "\n"
        "- Location: " + where + "\n";
    if (!crash.time.empty()) body += "- Time: " + crash.time + "\n";
    body +=
        "\n**What were you doing when this happened?**\n"
        "(Please describe the steps. If you opened crash.log, you may paste the matching entry below after checking it for anything you do not want to share.)";

    return "https://github.com/" + r + "/issues/new?title=" + PercentEncode(title) +
           "&body=" + PercentEncode(body);
}

}  // namespace crashreport
