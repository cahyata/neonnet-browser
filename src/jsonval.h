// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// The JSON reader for the payloads NeonNet's own pages send. It is strict RFC 8259, as
// CefParseJSON(JSON_PARSER_RFC) was, and it needs neither CEF nor a window: the module that owns
// the data reads its own payload with it and holds the rules.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace jsonval {

enum class Type { Null, Bool, Int, Double, String, List, Dict };

// One JSON value. A string is UTF-8 as it came in. `dict` keeps the order of the object; a
// repeated key takes the place of the first one and the value of the last.
struct Value {
    Type type = Type::Null;
    bool b = false;
    int i = 0;
    double d = 0;
    std::string s;
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> dict;

    // What a key holds, with the answers CefDictionaryValue gave: none of these looks deeper than
    // the object itself, and a missing key or one of another type gives the empty answer.
    bool Has(const std::string& key) const;
    Type TypeOf(const std::string& key) const;              // Null when the key is missing
    std::string Str(const std::string& key) const;           // "" unless the value is a string
    std::wstring WStr(const std::string& key) const;         // the same, UTF-16
    int Int(const std::string& key) const;                   // 0 unless the value is an integer
    bool Bool(const std::string& key) const;                 // false unless the value is a boolean
    const Value* Find(const std::string& key) const;         // nullptr when the key is missing
};

// Reads `utf8` as exactly one JSON value, with an optional UTF-8 BOM at the start. False for
// anything else, including trailing text after the value: a comment, a trailing comma, a leading
// zero, a lone surrogate, invalid UTF-8, a raw control character in a string, or nesting deeper
// than 200 objects and lists.
//
// A number with no fraction and no exponent is Type::Int while it fits in 32 bits; every other
// number is Type::Double. Never throws.
bool Parse(const std::string& utf8, Value& out);

}  // namespace jsonval
