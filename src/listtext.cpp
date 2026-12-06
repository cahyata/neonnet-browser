// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The text helpers of listtext.h. Behaviour is the same as the copies that used to live in
// store.cpp.
#include "listtext.h"

#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace listtext {

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::wstring Lower(std::wstring s) { for (auto& c : s) c = towlower(c); return s; }

std::wstring Clean(const std::wstring& s, size_t max) {
    std::wstring o;
    for (wchar_t c : s) o += (c < 0x20) ? L' ' : c;
    if (o.size() > max) o.resize(max);
    return o;
}

std::wstring TrimW(std::wstring s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t')) b--;
    return s.substr(a, b - a);
}

std::string Esc(const std::wstring& w) {
    std::string u = Utf8(w);
    if (u.find_first_of("\\\t\n\r") == std::string::npos) return u;   // the usual case: nothing to escape
    std::string o;
    o.reserve(u.size() + 8);
    for (char c : u) {
        switch (c) {
        case '\\': o += "\\\\"; break;
        case '\t': o += "\\t"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        default: o += c;
        }
    }
    return o;
}

std::wstring Unesc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            o += n == 't' ? '\t' : n == 'n' ? '\n' : n == 'r' ? '\r' : n;
        } else o += s[i];
    }
    return Wide(o);
}

void Json(std::string& o, const std::wstring& w) {
    o += '"';
    for (char c : Utf8(w)) {
        unsigned char u = (unsigned char)c;
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '<') o += "\\u003c";   // keep the JSON safe to inline anywhere
        else if (u < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", u); o += b; }
        else o += c;
    }
    o += '"';
}

std::string HtmlEsc(const std::wstring& w) {
    std::string o;
    for (char c : Utf8(w)) {
        switch (c) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        default: o += c;
        }
    }
    return o;
}

void AppendCodePoint(std::wstring& out, unsigned cp) {
    if (cp == 0 || cp > 0x10FFFF) return;
    if (cp <= 0xFFFF) { out += (wchar_t)cp; return; }
    cp -= 0x10000;
    out += (wchar_t)(0xD800 + (cp >> 10));
    out += (wchar_t)(0xDC00 + (cp & 0x3FF));
}

std::wstring HtmlUnesc(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != L'&') { out += s[i]; continue; }
        size_t semi = s.find(L';', i + 1);
        if (semi == std::wstring::npos || semi - i > 12) { out += s[i]; continue; }
        std::wstring ent = s.substr(i + 1, semi - i - 1);
        std::wstring low = Lower(ent);
        if (low == L"amp") out += L'&';
        else if (low == L"lt") out += L'<';
        else if (low == L"gt") out += L'>';
        else if (low == L"quot") out += L'"';
        else if (low == L"apos") out += L'\'';
        else if (low == L"nbsp") out += L' ';
        else if (!ent.empty() && ent[0] == L'#') {
            unsigned cp = 0;
            if (ent.size() > 2 && (ent[1] == L'x' || ent[1] == L'X')) cp = (unsigned)wcstoul(ent.c_str() + 2, nullptr, 16);
            else cp = (unsigned)wcstoul(ent.c_str() + 1, nullptr, 10);
            AppendCodePoint(out, cp);
        } else {
            out += s[i];
            continue;
        }
        i = semi;
    }
    return out;
}

std::wstring DecodeHtmlBytes(const std::string& raw) {
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {
        std::wstring w((raw.size() - 2) / 2, L'\0');
        memcpy(w.data(), raw.data() + 2, w.size() * 2);
        return w;
    }
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFE && (unsigned char)raw[1] == 0xFF) {
        size_t n = (raw.size() - 2) / 2;
        std::wstring w(n, L'\0');
        for (size_t i = 0; i < n; i++) w[i] = ((unsigned char)raw[2 + i * 2] << 8) | (unsigned char)raw[3 + i * 2];
        return w;
    }
    size_t off = (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) ? 3 : 0;
    return Wide(raw.substr(off));
}

std::wstring HtmlAttr(const std::wstring& tag, const wchar_t* name) {
    std::wstring low = Lower(tag);
    std::wstring key = Lower(name) + L"=";
    size_t pos = 0;
    while (pos < low.size()) {
        size_t p = low.find(key, pos);
        if (p == std::wstring::npos) return {};
        if (p > 0 && iswalnum(low[p - 1])) { pos = p + 1; continue; }
        size_t v = p + key.size();
        while (v < tag.size() && iswspace(tag[v])) v++;
        if (v >= tag.size()) return {};
        if (tag[v] == L'"' || tag[v] == L'\'') {
            wchar_t q = tag[v++];
            size_t e = tag.find(q, v);
            if (e == std::wstring::npos) return {};
            return HtmlUnesc(tag.substr(v, e - v));
        }
        size_t e = v;
        while (e < tag.size() && !iswspace(tag[e]) && tag[e] != L'>') e++;
        return HtmlUnesc(tag.substr(v, e - v));
    }
    return {};
}

std::wstring StripTags(const std::wstring& html) {
    std::wstring out;
    bool inTag = false;
    for (wchar_t c : html) {
        if (c == L'<') inTag = true;
        else if (c == L'>') inTag = false;
        else if (!inTag) out += c;
    }
    return TrimW(HtmlUnesc(out));
}

bool ContainsI(std::wstring_view hay, std::wstring_view needleLower) {
    if (needleLower.empty()) return true;
    if (hay.size() < needleLower.size()) return false;
    for (size_t i = 0; i + needleLower.size() <= hay.size(); i++) {
        size_t j = 0;
        while (j < needleLower.size() && (wchar_t)towlower(hay[i + j]) == needleLower[j]) j++;
        if (j == needleLower.size()) return true;
    }
    return false;
}

std::wstring Bare(const std::wstring& url) {
    std::wstring s = Lower(url);
    size_t p = s.find(L"://");
    if (p != std::wstring::npos && p < 12) s.erase(0, p + 3);
    if (s.rfind(L"www.", 0) == 0) s.erase(0, 4);
    while (!s.empty() && s.back() == L'/') s.pop_back();
    return s;
}

std::wstring QueryParam(const std::wstring& query, const wchar_t* name) {
    std::wstring key = std::wstring(name) + L"=";
    for (size_t p = 0; p < query.size();) {
        size_t amp = query.find(L'&', p);
        if (amp == std::wstring::npos) amp = query.size();
        if (query.compare(p, key.size(), key) == 0) return PercentDecode(query.substr(p + key.size(), amp - p - key.size()));
        p = amp + 1;
    }
    return {};
}

bool HasQueryParam(const std::wstring& query, const wchar_t* name) {
    std::wstring key = std::wstring(name) + L"=";
    for (size_t p = 0; p < query.size();) {
        size_t amp = query.find(L'&', p);
        if (amp == std::wstring::npos) amp = query.size();
        if (query.compare(p, key.size(), key) == 0) return true;
        p = amp + 1;
    }
    return false;
}

std::wstring PercentDecode(const std::wstring& in) {
    std::string bytes;
    std::string raw = Utf8(in);
    for (size_t i = 0; i < raw.size(); i++) {
        if (raw[i] == '%' && i + 2 < raw.size() && isxdigit((unsigned char)raw[i + 1]) && isxdigit((unsigned char)raw[i + 2])) {
            char hex[3] = { raw[i + 1], raw[i + 2], 0 };
            bytes += (char)strtol(hex, nullptr, 16);
            i += 2;
        } else if (raw[i] == '+') bytes += ' ';
        else bytes += raw[i];
    }
    return Wide(bytes);
}

}  // namespace listtext
