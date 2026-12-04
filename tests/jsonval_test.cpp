// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the JSON reader (src/jsonval.h) through its interface: what it reads, what it refuses,
// and what a key holds. Run with: build.ps1 -Test
#include "jsonval.h"
#include "test.h"
#include <string>

namespace {

using jsonval::Type;
using jsonval::Value;

bool Reads(const std::string& text, Value& v) { return jsonval::Parse(text, v); }

void Scalars() {
    Value v;
    CHECK(Reads("null", v) && v.type == Type::Null);
    CHECK(Reads("true", v) && v.type == Type::Bool && v.b);
    CHECK(Reads("false", v) && v.type == Type::Bool && !v.b);
    CHECK(Reads("  \"x\"  ", v) && v.type == Type::String && v.s == "x");
    CHECK(Reads("\"\"", v) && v.type == Type::String && v.s.empty());
    CHECK(Reads(" \t\r\n42 ", v) && v.type == Type::Int && v.i == 42);
    CHECK(Reads("-7", v) && v.type == Type::Int && v.i == -7);
}

void Nesting() {
    Value v;
    CHECK(Reads("{\"a\":[1,{\"b\":\"c\"}],\"d\":{}}", v) && v.type == Type::Dict);
    const Value* a = v.Find("a");
    CHECK(a && a->type == Type::List && a->list.size() == 2);
    CHECK(a && a->list[0].type == Type::Int && a->list[0].i == 1);
    CHECK(a && a->list[1].type == Type::Dict && a->list[1].Str("b") == "c");
    CHECK(v.Find("d") && v.Find("d")->type == Type::Dict && v.Find("d")->dict.empty());
}

void Escapes() {
    Value v;
    CHECK(Reads("\"a\\\"b\\\\c\\/d\\be\\ff\\ng\\rh\\ti\"", v));
    CHECK(v.s == "a\"b\\c/d\be\ff\ng\rh\ti");
    CHECK(Reads("\"\\u00e9\"", v) && v.s == "\xc3\xa9");
    CHECK(Reads("\"\\ud83d\\ude00\"", v) && v.s == "\xf0\x9f\x98\x80");
    CHECK(Reads("\"\\u0000\"", v) && v.s.size() == 1 && v.s[0] == '\0');
    // a lone surrogate, or a high one with something else after it, is not one character
    CHECK(!Reads("\"\\ud83d\"", v));
    CHECK(!Reads("\"\\ude00\"", v));
    CHECK(!Reads("\"\\ud83d\\u0041\"", v));
    CHECK(!Reads("\"\\ud83d\\n\"", v));
    CHECK(!Reads("\"\\x41\"", v));
}

void WhatItRefuses() {
    Value v;
    const char* const bad[] = {
        "", " ", "{", "[", "]", "}", "nul", "tru", "\"", "\"a",
        "{\"a\":1,}", "[1,]", "[,1]", "{\"a\"}", "{\"a\" 1}", "{\"a\"}",
        "{\"a\":1} // why", "// why\n{}", "/* why */ {}", "'a'", "{'a':1}",
        "01", "-01", "1.", ".5", "+1", "1e", "1e+", "00", "NaN", "Infinity", "-Infinity",
        "\"a\x01z\"",              // a raw control character in a string
        "{} x", "1 2", "[1] []",   // trailing text after the value
    };
    for (const char* text : bad) CHECK(!Reads(text, v));
}

void InvalidUtf8() {
    Value v;
    const std::string bad[] = {
        std::string("\"\xC3\"", 3),             // a lead byte with nothing after it
        std::string("\"\x80\"", 3),             // a continuation byte on its own
        std::string("\"\xC0\xAF\"", 4),         // an overlong form
        std::string("\"\xED\xA0\x80\"", 5),     // a surrogate half, which UTF-8 has none of
        std::string("\"\xF4\x90\x80\x80\"", 6), // above U+10FFFF
    };
    for (const std::string& text : bad) CHECK(!Reads(text, v));
}

void Depth() {
    Value v;
    CHECK(Reads(std::string(200, '[') + std::string(200, ']'), v));
    CHECK(Reads(std::string(200, '[') + "1" + std::string(200, ']'), v));
    CHECK(!Reads(std::string(201, '[') + std::string(201, ']'), v));
    CHECK(!Reads(std::string(201, '[') + "1" + std::string(201, ']'), v));
}

void DuplicateKeys() {
    Value v;
    // the last one wins, in the place the first one had
    CHECK(Reads("{\"a\":1,\"b\":2,\"a\":3}", v) && v.dict.size() == 2);
    CHECK(v.dict[0].first == "a" && v.dict[0].second.i == 3);
    CHECK(v.dict[1].first == "b" && v.dict[1].second.i == 2);
    CHECK(v.Int("a") == 3);
}

void Numbers() {
    Value v;
    CHECK(Reads("8080", v) && v.type == Type::Int && v.i == 8080);
    // a fraction, an exponent or too big for an int is a double, as base::Value had it
    CHECK(Reads("8080.0", v) && v.type == Type::Double && v.d == 8080.0);
    CHECK(Reads("1e3", v) && v.type == Type::Double && v.d == 1000.0);
    CHECK(Reads("1E+3", v) && v.type == Type::Double && v.d == 1000.0);
    CHECK(Reads("2147483647", v) && v.type == Type::Int && v.i == 2147483647);
    CHECK(Reads("2147483648", v) && v.type == Type::Double && v.d == 2147483648.0);
    CHECK(Reads("-2147483648", v) && v.type == Type::Int && v.i == -2147483648);
    CHECK(Reads("-2147483649", v) && v.type == Type::Double);
    CHECK(Reads("0.5", v) && v.type == Type::Double && v.d == 0.5);
    CHECK(Reads("-0", v) && v.type == Type::Int && v.i == 0);
    CHECK(!Reads("1e999", v));
}

void Accessors() {
    Value v;
    CHECK(Reads("{\"s\":\"x\",\"i\":5,\"d\":1.5,\"b\":true,\"l\":[1],\"o\":{\"k\":1},\"n\":null}", v));
    CHECK(v.Has("s") && v.Has("n") && !v.Has("zz"));
    CHECK(v.TypeOf("s") == Type::String && v.TypeOf("i") == Type::Int && v.TypeOf("d") == Type::Double);
    CHECK(v.TypeOf("l") == Type::List && v.TypeOf("o") == Type::Dict && v.TypeOf("b") == Type::Bool);
    CHECK(v.TypeOf("n") == Type::Null && v.TypeOf("zz") == Type::Null);
    CHECK(v.Find("zz") == nullptr && v.Find("l") && v.Find("l")->list.size() == 1);
    // a key of another type gives the empty answer, never a converted one
    CHECK(v.Str("s") == "x" && v.Str("i").empty() && v.Str("zz").empty());
    CHECK(v.WStr("s") == L"x" && v.WStr("i").empty() && v.WStr("zz").empty());
    CHECK(v.Int("i") == 5 && v.Int("d") == 0 && v.Int("s") == 0 && v.Int("zz") == 0);
    CHECK(v.Bool("b") && !v.Bool("i") && !v.Bool("zz"));
    // WStr() is the text, not its escapes
    Value u;
    CHECK(Reads("{\"s\":\"\\u00e9\"}", u) && u.WStr("s") == L"\u00e9");
    // a value that is not an object holds no keys
    Value list;
    CHECK(Reads("[1]", list) && !list.Has("0") && list.Int("0") == 0 && list.Str("0").empty());
}

void ByteOrderMark() {
    Value v;
    CHECK(Reads("\xEF\xBB\xBF{}", v) && v.type == Type::Dict);
    CHECK(Reads("\xEF\xBB\xBF [1]", v) && v.type == Type::List);
    CHECK(!Reads(" {}\xEF\xBB\xBF", v));   // only at the start
}

}  // namespace

void JsonvalTests() {
    Scalars();
    Nesting();
    Escapes();
    WhatItRefuses();
    InvalidUtf8();
    Depth();
    DuplicateKeys();
    Numbers();
    Accessors();
    ByteOrderMark();
}
