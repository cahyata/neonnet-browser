// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The userscript rules of usrules.h, moved from userscripts.cpp. Behaviour is unchanged: every
// function is the same code, with the shared text helpers of listtext.h where they were identical.
#include "usrules.h"
#include "listtext.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>

namespace usrules {
namespace {

// userscripts' own TrimW removes every whitespace character, including the \r of a CRLF line;
// listtext::TrimW removes only spaces and tabs, so the metadata blocks keep this copy.
std::wstring TrimW(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) a++;
    while (b > a && iswspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}

// listtext::Json() is the list JSON, which also writes '<' as \u003c; these two keep the exact
// escaping the userscript JSON had (named \b and \f, no '<').
std::string JsonStrUtf8(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"':  o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\b': o += "\\b"; break;
        case '\f': o += "\\f"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                o += buf;
            } else {
                o += (char)c;
            }
        }
    }
    o += "\"";
    return o;
}

std::string JsonStrW(const std::wstring& w) { return JsonStrUtf8(listtext::Utf8(w)); }

}  // namespace

bool WildcardMatch(const std::wstring& pat, const std::wstring& str, bool caseInsensitive) {
    size_t pi = 0, si = 0, star = std::wstring::npos, match = 0;
    while (si < str.size()) {
        if (pi < pat.size() && pat[pi] == L'*') {
            star = pi++;
            match = si;
        } else if (pi < pat.size() &&
                   (caseInsensitive ? towlower(pat[pi]) == towlower(str[si]) : pat[pi] == str[si])) {
            pi++;
            si++;
        } else if (star != std::wstring::npos) {
            pi = star + 1;
            si = ++match;
        } else {
            return false;
        }
    }
    while (pi < pat.size() && pat[pi] == L'*') pi++;
    return pi == pat.size();
}

bool SplitHttpUrl(const std::wstring& url, std::wstring& scheme, std::wstring& host, std::wstring& path) {
    size_t sep = url.find(L"://");
    if (sep == std::wstring::npos) return false;
    scheme = listtext::Lower(url.substr(0, sep));
    if (scheme != L"http" && scheme != L"https") return false;
    size_t hostStart = sep + 3;
    size_t slash = url.find_first_of(L"/?#", hostStart);
    std::wstring auth = slash == std::wstring::npos ? url.substr(hostStart) : url.substr(hostStart, slash - hostStart);
    size_t at = auth.rfind(L'@');
    if (at != std::wstring::npos) auth = auth.substr(at + 1);
    if (!auth.empty() && auth.front() == L'[') {
        size_t close = auth.find(L']');
        host = close == std::wstring::npos ? listtext::Lower(auth) : listtext::Lower(auth.substr(0, close + 1));
    } else {
        size_t colon = auth.rfind(L':');
        host = listtext::Lower(colon == std::wstring::npos ? auth : auth.substr(0, colon));
    }
    if (host.empty()) return false;
    path = (slash == std::wstring::npos || url[slash] != L'/') ? L"/" : url.substr(slash);
    return true;
}

bool MatchPattern(const std::wstring& rawPat, const std::wstring& url) {
    std::wstring pat = TrimW(rawPat);
    if (pat.empty()) return false;
    if (pat == L"<all_urls>" || pat == L"*") return true;

    std::wstring uScheme, uHost, uPath;
    if (!SplitHttpUrl(url, uScheme, uHost, uPath)) return false;

    size_t sep = pat.find(L"://");
    if (sep == std::wstring::npos) return WildcardMatch(pat, url, true);

    std::wstring pScheme = listtext::Lower(pat.substr(0, sep));
    if (pScheme == L"*") {
        // matches http and https
    } else if (pScheme.find(L'*') != std::wstring::npos) {
        if (!WildcardMatch(pScheme, uScheme, true)) return false;
    } else if (pScheme != uScheme) {
        return false;
    }

    size_t restStart = sep + 3;
    size_t slash = pat.find(L'/', restStart);
    std::wstring pHost = listtext::Lower(slash == std::wstring::npos ? pat.substr(restStart) : pat.substr(restStart, slash - restStart));
    std::wstring pPath = slash == std::wstring::npos ? L"/*" : pat.substr(slash);
    if (pHost.empty()) return false;

    // Strip optional port in pattern host if any (when not IPv6 bracketed)
    if (pHost.front() != L'[') {
        size_t colon = pHost.rfind(L':');
        if (colon != std::wstring::npos) pHost.resize(colon);
    }

    bool hostOk = false;
    if (pHost == L"*") {
        hostOk = true;
    } else if (pHost.rfind(L"*.", 0) == 0 && pHost.find(L'*', 2) == std::wstring::npos) {
        std::wstring base = pHost.substr(2);
        if (uHost == base) hostOk = true;
        else if (uHost.size() > base.size() + 1 &&
                 uHost.compare(uHost.size() - base.size(), base.size(), base) == 0 &&
                 uHost[uHost.size() - base.size() - 1] == L'.') {
            hostOk = true;
        }
    } else if (pHost.find(L'*') != std::wstring::npos) {
        hostOk = WildcardMatch(pHost, uHost, true);
    } else {
        hostOk = (pHost == uHost);
    }
    if (!hostOk) return false;

    return WildcardMatch(pPath, uPath, false);
}

namespace {

// NeonNet's own pages: neonnet.ui and every host under it, over either scheme, with or without a
// port, a path, a trailing dot or `user@` in front of the host.
bool IsOwnPageHost(std::wstring host) {
    while (!host.empty() && host.back() == L'.') host.pop_back();
    static const std::wstring own = L"neonnet.ui";
    if (host == own) return true;
    return host.size() > own.size() && host.compare(host.size() - own.size() - 1, std::wstring::npos, L"." + own) == 0;
}

}  // namespace

bool MatchesUrl(const userscripts::Script& s, const std::wstring& url) {
    std::wstring scheme, host, path;
    if (!SplitHttpUrl(url, scheme, host, path)) return false;
    // Never allow userscripts to run on NeonNet's internal privileged UI pages.
    if (IsOwnPageHost(host)) return false;

    for (const auto& ex : s.excludes) {
        if (MatchPattern(ex, url)) return false;
    }
    for (const auto& m : s.matches) {
        if (MatchPattern(m, url)) return true;
    }
    for (const auto& inc : s.includes) {
        if (MatchPattern(inc, url)) return true;
    }
    return false;
}

userscripts::Script ParseMeta(const std::string& utf8Code) {
    userscripts::Script s;
    std::wstring w = listtext::Wide(utf8Code);
    size_t pos = 0;
    if (!w.empty() && w[0] == 0xFEFF) pos = 1;   // a UTF-8 BOM (Notepad writes one) is not part of the first line
    bool inBlock = false;
    while (pos < w.size()) {
        size_t end = w.find(L'\n', pos);
        if (end == std::wstring::npos) end = w.size();
        std::wstring line = TrimW(w.substr(pos, end - pos));
        pos = end + 1;

        if (!inBlock) {
            if (line.rfind(L"// ==UserScript==", 0) == 0) inBlock = true;
            continue;
        }
        if (line.rfind(L"// ==/UserScript==", 0) == 0) break;
        if (line.rfind(L"//", 0) != 0) continue;
        std::wstring body = TrimW(line.substr(2));
        if (body.empty() || body[0] != L'@') continue;
        size_t sp = body.find_first_of(L" \t");
        std::wstring key = listtext::Lower(sp == std::wstring::npos ? body.substr(1) : body.substr(1, sp - 1));
        std::wstring val = sp == std::wstring::npos ? L"" : TrimW(body.substr(sp + 1));
        if (key == L"name" && !val.empty()) s.name = val;
        else if (key == L"namespace") s.namespaceUri = val;
        else if (key == L"version") s.version = val;
        else if (key == L"author") s.author = val;
        else if (key == L"description") s.description = val;
        else if (key == L"run-at") {
            std::wstring v = listtext::Lower(val);
            if (v == L"document-start") s.runAt = userscripts::RUN_START;
            else if (v == L"document-idle") s.runAt = userscripts::RUN_IDLE;
            else s.runAt = userscripts::RUN_END;
        } else if (key == L"match" && !val.empty()) s.matches.push_back(val);
        else if (key == L"include" && !val.empty()) s.includes.push_back(val);
        else if (key == L"exclude" && !val.empty()) s.excludes.push_back(val);
        else if (key == L"grant" && !val.empty()) s.grants.push_back(val);
    }
    if (s.name.empty()) s.name = L"Untitled script";
    return s;
}

std::string SanitizeLabelUtf8(const std::wstring& name) {
    std::string u = listtext::Utf8(name);
    std::string out;
    for (unsigned char c : u) {
        if (isalnum(c) || c == '-' || c == '_') out += (char)c;
        else if (c == ' ' && !out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 48) break;
    }
    return out.empty() ? "script" : out;
}

std::string WrapScript(const userscripts::Script& s, const wchar_t* appVersion) {
    std::string ver = listtext::Utf8(appVersion ? appVersion : L"");
    std::string out;
    out.reserve(s.code.size() + 2048);
    out += "(function(){\n"
           "  var w = window;\n"
           "  var reg = w.__nnUs;\n"
           "  if (!reg) { reg = Object.create(null); try { Object.defineProperty(w, '__nnUs', { value: reg }); } catch(e) { w.__nnUs = reg; } }\n"
           "  var key = ";
    out += std::to_string(s.id);
    out += ";\n"
           "  if (reg[key]) return;\n"
           "  reg[key] = 1;\n"
           "  var unsafeWindow = w;\n"
           "  var GM_info = { script: { name: " + JsonStrW(s.name) +
           ", version: " + JsonStrW(s.version) +
           ", description: " + JsonStrW(s.description) +
           ", namespace: " + JsonStrW(s.namespaceUri) +
           ", author: " + JsonStrW(s.author) +
           " }, scriptHandler: 'NeonNet', version: " + JsonStrUtf8(ver) + " };\n"
           "  var __pfx = '__nn_gm_' + key + '_';\n"
           "  function GM_addStyle(css){\n"
           "    var st = document.createElement('style');\n"
           "    st.textContent = String(css || '');\n"
           "    var tgt = document.head || document.documentElement;\n"
           "    if (tgt) tgt.appendChild(st);\n"
           "    else document.addEventListener('DOMContentLoaded', function(){ (document.head || document.documentElement).appendChild(st); }, { once: true });\n"
           "    return st;\n"
           "  }\n"
           "  function GM_getValue(k, def){\n"
           "    try { var raw = localStorage.getItem(__pfx + k); return raw === null ? def : JSON.parse(raw); } catch(e){ return def; }\n"
           "  }\n"
           "  function GM_setValue(k, v){\n"
           "    try { localStorage.setItem(__pfx + k, JSON.stringify(v)); } catch(e){}\n"
           "  }\n"
           "  function GM_deleteValue(k){\n"
           "    try { localStorage.removeItem(__pfx + k); } catch(e){}\n"
           "  }\n"
           "  function GM_listValues(){\n"
           "    var out = [];\n"
           "    try { for (var i = 0; i < localStorage.length; i++){ var k = localStorage.key(i); if (k && k.indexOf(__pfx) === 0) out.push(k.slice(__pfx.length)); } } catch(e){}\n"
           "    return out;\n"
           "  }\n"
           "  function GM_openInTab(u){ return w.open(String(u), '_blank', 'noopener'); }\n"
           "  var GM = {\n"
           "    info: GM_info,\n"
           "    addStyle: GM_addStyle,\n"
           "    openInTab: GM_openInTab,\n"
           "    getValue: function(k, d){ return Promise.resolve(GM_getValue(k, d)); },\n"
           "    setValue: function(k, v){ GM_setValue(k, v); return Promise.resolve(); },\n"
           "    deleteValue: function(k){ GM_deleteValue(k); return Promise.resolve(); },\n"
           "    listValues: function(){ return Promise.resolve(GM_listValues()); }\n"
           "  };\n"
           "  function __run(){\n"
           "    try {\n";
    out += s.code;
    out += "\n    } catch(e) { console.error('[NeonNet Userscript] ' + GM_info.script.name + ':', e); }\n"
           "  }\n";
    if (s.runAt == userscripts::RUN_IDLE) {
        out += "  setTimeout(__run, 0);\n";
    } else {
        out += "  __run();\n";
    }
    out += "})();\n";
    return out;
}

std::string ScriptToJson(const userscripts::Script& s) {
    std::string o = "{\"id\":" + std::to_string(s.id) +
                    ",\"enabled\":" + (s.enabled ? "true" : "false") +
                    ",\"name\":" + JsonStrW(s.name) +
                    ",\"namespace\":" + JsonStrW(s.namespaceUri) +
                    ",\"version\":" + JsonStrW(s.version) +
                    ",\"author\":" + JsonStrW(s.author) +
                    ",\"description\":" + JsonStrW(s.description) +
                    ",\"runAt\":" + JsonStrUtf8(s.runAt == userscripts::RUN_START ? "document-start" : s.runAt == userscripts::RUN_IDLE ? "document-idle" : "document-end");
    auto addArr = [&](const char* k, const std::vector<std::wstring>& v) {
        o += ",\""; o += k; o += "\":[";
        for (size_t i = 0; i < v.size(); i++) { if (i) o += ","; o += JsonStrW(v[i]); }
        o += "]";
    };
    addArr("matches", s.matches);
    addArr("includes", s.includes);
    addArr("excludes", s.excludes);
    addArr("grants", s.grants);
    o += ",\"code\":" + JsonStrUtf8(s.code) + "}";
    return o;
}

// Tiny no-exception JSON helpers for flat {"id":..., "enabled":..., "code":"..."} payloads.
const char* SkipWs(const char* p, const char* end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

bool ParseJsonStringAt(const char*& p, const char* end, std::string& out) {
    out.clear();
    if (p >= end || *p != '"') return false;
    p++;
    auto appendUtf8 = [&](unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    };
    auto hex4 = [&](const char* q, unsigned& val) -> bool {
        if (q + 4 > end) return false;
        val = 0;
        for (int i = 0; i < 4; i++) {
            char c = q[i];
            unsigned d = 0;
            if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
            else return false;
            val = (val << 4) | d;
        }
        return true;
    };
    while (p < end) {
        char c = *p++;
        if (c == '"') return true;
        if (c == '\\') {
            if (p >= end) return false;
            char e = *p++;
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned cp = 0;
                if (!hex4(p, cp)) return false;
                p += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= end && p[0] == '\\' && p[1] == 'u') {
                    unsigned lo = 0;
                    if (hex4(p + 2, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                        p += 6;
                    }
                }
                appendUtf8(cp);
                break;
            }
            default: out += e; break;
            }
        } else {
            out += c;
        }
    }
    return false;
}

bool SkipJsonValue(const char*& p, const char* end) {
    p = SkipWs(p, end);
    if (p >= end) return false;
    if (*p == '"') { std::string dummy; return ParseJsonStringAt(p, end, dummy); }
    if (*p == '{' || *p == '[') {
        char open = *p++, close = open == '{' ? '}' : ']';
        int depth = 1;
        while (p < end && depth > 0) {
            if (*p == '"') { std::string dummy; if (!ParseJsonStringAt(p, end, dummy)) return false; }
            else {
                if (*p == open) depth++;
                else if (*p == close) depth--;
                p++;
            }
        }
        return depth == 0;
    }
    while (p < end && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p)) p++;
    return true;
}

bool ParseSavePayload(const std::string& body, long long& idOut, bool& hasEnabled, bool& enabledOut, bool& hasCode, std::string& codeOut) {
    idOut = 0; hasEnabled = false; enabledOut = true; hasCode = false; codeOut.clear();
    const char* p = body.data();
    const char* end = body.data() + body.size();
    p = SkipWs(p, end);
    if (p >= end || *p != '{') return false;
    p++;
    while (p < end) {
        p = SkipWs(p, end);
        if (p < end && *p == '}') return true;
        std::string key;
        if (!ParseJsonStringAt(p, end, key)) return false;
        p = SkipWs(p, end);
        if (p >= end || *p != ':') return false;
        p = SkipWs(p + 1, end);
        if (p >= end) return false;
        if (key == "id") {
            const char* numStart = p;
            if (*p == '-') p++;
            while (p < end && isdigit((unsigned char)*p)) p++;
            if (p == numStart) return false;
            idOut = _atoi64(std::string(numStart, p).c_str());
        } else if (key == "enabled") {
            if (end - p >= 4 && memcmp(p, "true", 4) == 0) { enabledOut = true; hasEnabled = true; p += 4; }
            else if (end - p >= 5 && memcmp(p, "false", 5) == 0) { enabledOut = false; hasEnabled = true; p += 5; }
            else return false;
        } else if (key == "code") {
            if (!ParseJsonStringAt(p, end, codeOut)) return false;
            hasCode = true;
        } else {
            if (!SkipJsonValue(p, end)) return false;
        }
        p = SkipWs(p, end);
        if (p < end && *p == ',') p++;
        else if (p < end && *p == '}') return true;
        else return false;
    }
    return false;
}

}  // namespace usrules
