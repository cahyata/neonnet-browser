// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The small text helpers the saved lists share: UTF-8 and UTF-16 conversion, the file escaping,
// JSON and HTML quoting, the address normalisation the address bar uses, and reading a URL's query
// string. They were in store.cpp and are now here because the bookmark list and the address-bar
// ranking need the same rules.
//
// Nothing here touches a file, a lock or the clock: every function is text in, text out.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace listtext {

std::string Utf8(const std::wstring& w);
std::wstring Wide(const std::string& s);
std::wstring Lower(std::wstring s);
// Control characters become spaces, then the text is cut to `max` characters.
std::wstring Clean(const std::wstring& s, size_t max);
std::wstring TrimW(std::wstring s);

// The saved-file escaping: \t, \n, \r and \\ inside one field.
std::string Esc(const std::wstring& w);
std::wstring Unesc(const std::string& s);

// A JSON string literal, with '<' written as \u003c so the text stays safe to inline.
void Json(std::string& o, const std::wstring& w);

std::string HtmlEsc(const std::wstring& w);
void AppendCodePoint(std::wstring& out, unsigned cp);
std::wstring HtmlUnesc(const std::wstring& s);
// Netscape bookmark HTML: UTF-16 LE or BE with a byte order mark, UTF-8 with one, or UTF-8.
std::wstring DecodeHtmlBytes(const std::string& raw);
// One attribute out of a tag's text; double, single or no quotes.
std::wstring HtmlAttr(const std::wstring& tag, const wchar_t* name);
std::wstring StripTags(const std::wstring& html);

// Case-insensitive search; `needleLower` must already be lower case. Views, so a caller with a large
// list can search it without copying each entry.
bool ContainsI(std::wstring_view hay, std::wstring_view needleLower);
// Lower case, without the scheme, a leading "www." and trailing slashes.
std::wstring Bare(const std::wstring& url);

// The value of `name` in a URL's query string ("a=1&b=2"), percent-decoded; the first one when the
// name is there more than once, and empty when it is not there.
std::wstring QueryParam(const std::wstring& query, const wchar_t* name);
// Whether the query string names it at all: an empty value ("a=") counts.
bool HasQueryParam(const std::wstring& query, const wchar_t* name);
// %XX decoded as UTF-8, and "+" as a space. Only a complete escape is decoded.
std::wstring PercentDecode(const std::wstring& in);

}  // namespace listtext
