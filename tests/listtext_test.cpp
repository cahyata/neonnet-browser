// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the shared text helpers (listtext.h). Run with: build.ps1 -Test
#include "listtext.h"
#include "test.h"
#include <string>

namespace {

using namespace listtext;

void EscapingRoundTrips() {
    const std::wstring text = L"a\tb\nc\rd\\e \"quoted\" <tag> caf\x00e9 \xD83D\xDE00";
    CHECK(Unesc(Esc(text)) == text);
    CHECK(Esc(L"a\tb") == "a\\tb");
    CHECK(Unesc("a\\tb\\nc\\rd\\\\e") == L"a\tb\nc\rd\\e");
    // An escape it does not know drops the backslash: current behaviour.
    CHECK(Unesc("x\\qy") == L"xqy");
    // A trailing backslash is kept as it is.
    CHECK(Unesc("a\\") == L"a\\");
}

void JsonQuotesAndKeepsItSafeToInline() {
    std::string o;
    Json(o, L"<x>\"\\\n");
    CHECK(o == "\"\\u003cx>\\\"\\\\\\u000a\"");
    o.clear();
    Json(o, L"plain");
    CHECK(o == "\"plain\"");
    o.clear();
    Json(o, L"\x01");
    CHECK(o == "\"\\u0001\"");
}

void HtmlEntitiesDecode() {
    CHECK(HtmlUnesc(L"a &amp; b") == L"a & b");
    CHECK(HtmlUnesc(L"&lt;b&gt;") == L"<b>");
    CHECK(HtmlUnesc(L"&quot;x&quot;") == L"\"x\"");
    CHECK(HtmlUnesc(L"&#39;") == L"'");
    CHECK(HtmlUnesc(L"&apos;") == L"'");
    CHECK(HtmlUnesc(L"&nbsp;") == L" ");
    CHECK(HtmlUnesc(L"&#65;&#x42;") == L"AB");
    // An unknown entity stays as it was.
    CHECK(HtmlUnesc(L"&bogus;") == L"&bogus;");
}

void SurrogatePairFromANumericEntity() {
    const std::wstring s = HtmlUnesc(L"&#x1F600;");
    CHECK(s.size() == 2);
    CHECK(s.size() == 2 && s[0] == (wchar_t)0xD83D && s[1] == (wchar_t)0xDE00);
    // 0 and beyond Unicode are dropped.
    CHECK(HtmlUnesc(L"&#0;").empty());
    CHECK(HtmlUnesc(L"&#x110000;").empty());
    // A UTF-16 code unit above the BMP is only written as its own character.
    std::wstring out;
    AppendCodePoint(out, 0x1F600);
    CHECK(out.size() == 2 && out[0] == (wchar_t)0xD83D);
}

void HtmlBytesDecode() {
    // UTF-16 little endian with a byte order mark.
    const std::string le = { '\xFF', '\xFE', 'A', '\0', 'B', '\0' };
    CHECK(DecodeHtmlBytes(le) == L"AB");
    // UTF-16 big endian with a byte order mark.
    const std::string be = { '\xFE', '\xFF', '\0', 'A', '\0', 'B' };
    CHECK(DecodeHtmlBytes(be) == L"AB");
    // UTF-8 with and without a byte order mark.
    const std::string bom = { '\xEF', '\xBB', '\xBF', 'h', 'i' };
    CHECK(DecodeHtmlBytes(bom) == L"hi");
    const std::string utf8 = { 'c', 'a', 'f', '\xC3', '\xA9' };
    CHECK(DecodeHtmlBytes(utf8) == L"caf\x00e9");
    CHECK(DecodeHtmlBytes("").empty());
}

void HtmlAttributesInEveryQuote() {
    CHECK(HtmlAttr(L"a HREF=\"https://x/?a=1&amp;b=2\" ADD_DATE=\"5\"", L"href") == L"https://x/?a=1&b=2");
    CHECK(HtmlAttr(L"a href='https://single.test/'", L"HREF") == L"https://single.test/");
    CHECK(HtmlAttr(L"a href=https://bare.test/ ADD_DATE=7", L"href") == L"https://bare.test/");
    CHECK(HtmlAttr(L"a ADD_DATE=7", L"add_date") == L"7");
    // A name that is only the end of a longer attribute is not the attribute.
    CHECK(HtmlAttr(L"a xhref=\"no\" href=\"yes\"", L"href") == L"yes");
    CHECK(HtmlAttr(L"a other=\"1\"", L"href").empty());
    CHECK(HtmlAttr(L"a href=\"unclosed", L"href").empty());
}

void HtmlTextAndTags() {
    CHECK(HtmlEsc(L"a&b<c>\"d\"") == "a&amp;b&lt;c&gt;&quot;d&quot;");
    CHECK(StripTags(L"<b>Hello</b> &amp; <i>you</i>") == L"Hello & you");
    CHECK(StripTags(L"  <p> x </p>  ") == L"x");
    CHECK(HtmlUnesc(Wide(HtmlEsc(L"a&b<c>"))) == L"a&b<c>");
}

void LowerCleanTrimAndSearch() {
    CHECK(Lower(L"AbC") == L"abc");
    CHECK(Clean(L"a\nb\tc", 100) == L"a b c");
    CHECK(Clean(L"abcdef", 4) == L"abcd");
    CHECK(TrimW(L"  a\tb  ") == L"a\tb");
    CHECK(TrimW(L" \t ") == L"");
    CHECK(ContainsI(L"Hello World", L"world"));
    CHECK(ContainsI(L"Hello World", L""));
    CHECK(!ContainsI(L"Hello", L"hello!"));
}

void BareNormalisesAnAddress() {
    CHECK(Bare(L"https://www.GitHub.com/user/") == L"github.com/user");
    CHECK(Bare(L"HTTP://EXAMPLE.COM///") == L"example.com");
    CHECK(Bare(L"https://example.com") == L"example.com");
    CHECK(Bare(L"file:///C:/x.html") == L"/c:/x.html");
    CHECK(Bare(L"plain") == L"plain");
}

void QueryStrings() {
    CHECK(QueryParam(L"q=hello+world&id=7", L"q") == L"hello world");
    CHECK(QueryParam(L"q=hello+world&id=7", L"id") == L"7");
    CHECK(QueryParam(L"a=1&b=%41%2f", L"b") == L"A/");
    CHECK(QueryParam(L"x=1&x=2", L"x") == L"1");   // the first one
    CHECK(QueryParam(L"a=1", L"b").empty());
    CHECK(QueryParam(L"", L"a").empty());
    CHECK(HasQueryParam(L"x=", L"x") && HasQueryParam(L"a=1&x=", L"x"));   // an empty value counts
    CHECK(!HasQueryParam(L"a=1", L"x") && !HasQueryParam(L"ax=1", L"a"));
    CHECK(PercentDecode(L"a%20b+c") == L"a b c");
    CHECK(PercentDecode(L"%zz") == L"%zz");
    CHECK(PercentDecode(L"%4") == L"%4");   // a complete escape needs both digits
}

}  // namespace

void ListTextTests() {
    EscapingRoundTrips();
    JsonQuotesAndKeepsItSafeToInline();
    HtmlEntitiesDecode();
    SurrogatePairFromANumericEntity();
    HtmlBytesDecode();
    HtmlAttributesInEveryQuote();
    HtmlTextAndTags();
    LowerCleanTrimAndSearch();
    BareNormalisesAnAddress();
    QueryStrings();
}
