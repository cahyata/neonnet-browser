// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "jsonval.h"
#include <windows.h>
#include <charconv>
#include <cstdint>
#include <cstring>

namespace jsonval {
namespace {

// The deepest nesting of objects and lists that is read; one more is an error.
const int kMaxDepth = 200;

bool IsWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

int Hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// One code point as UTF-8. A surrogate has been paired already.
void AppendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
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
}

// The parser: a position in the text and the rules of RFC 8259. Nothing outside it is touched
// until a value has been read whole, so a Value that Parse() refuses is left as it was.
struct Reader {
    const std::string& s;
    size_t p = 0;
    explicit Reader(const std::string& text) : s(text) {}

    bool AtEnd() const { return p >= s.size(); }

    void SkipWs() {
        while (!AtEnd() && IsWs(s[p])) p++;
    }

    bool Take(char c) {
        if (AtEnd() || s[p] != c) return false;
        p++;
        return true;
    }

    bool Literal(const char* word) {
        const size_t n = strlen(word);
        if (s.compare(p, n, word) != 0) return false;
        p += n;
        return true;
    }

    bool Hex4(unsigned& cp) {
        if (p + 4 > s.size()) return false;
        cp = 0;
        for (int i = 0; i < 4; i++) {
            const int h = Hex(s[p + i]);
            if (h < 0) return false;
            cp = (cp << 4) | (unsigned)h;
        }
        p += 4;
        return true;
    }

    // One string, from the quote to the quote, as UTF-8 in `out`.
    bool String(std::string& out) {
        if (!Take('"')) return false;
        out.clear();
        while (true) {
            if (AtEnd()) return false;
            const unsigned char c = (unsigned char)s[p];
            if (c == '"') { p++; return true; }
            if (c < 0x20) return false;   // a raw control character

            if (c == '\\') {
                p++;
                if (AtEnd()) return false;
                const char e = s[p++];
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
                    if (!Hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        // A high surrogate must come with its low one, as one code point.
                        if (!Take('\\') || !Take('u')) return false;
                        unsigned low = 0;
                        if (!Hex4(low)) return false;
                        if (low < 0xDC00 || low > 0xDFFF) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return false;   // a low surrogate without a high one
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return false;   // no \x, \', \0 and the like
                }
                continue;
            }

            if (c < 0x80) {   // plain ASCII
                out += (char)c;
                p++;
                continue;
            }

            // A raw UTF-8 sequence: a lead byte and its continuation bytes, with no overlong
            // form, no surrogate half and nothing above U+10FFFF.
            size_t n = 0;
            if (c >= 0xC2 && c <= 0xDF) n = 2;
            else if (c >= 0xE0 && c <= 0xEF) n = 3;
            else if (c >= 0xF0 && c <= 0xF4) n = 4;
            else return false;
            if (p + n > s.size()) return false;
            const unsigned char c1 = (unsigned char)s[p + 1];
            if (c1 < 0x80 || c1 > 0xBF) return false;
            if (n >= 3) {
                const unsigned char c2 = (unsigned char)s[p + 2];
                if (c2 < 0x80 || c2 > 0xBF) return false;
                if (c == 0xE0 && c1 < 0xA0) return false;   // overlong
                if (c == 0xED && c1 > 0x9F) return false;   // a surrogate half
                if (n == 4) {
                    const unsigned char c3 = (unsigned char)s[p + 3];
                    if (c3 < 0x80 || c3 > 0xBF) return false;
                    if (c == 0xF0 && c1 < 0x90) return false;   // overlong
                    if (c == 0xF4 && c1 > 0x8F) return false;   // above U+10FFFF
                }
            }
            out.append(s, p, n);
            p += n;
        }
    }

    // A number, in the one shape RFC 8259 allows.
    bool Number(Value& v) {
        const size_t start = p;
        if (!AtEnd() && s[p] == '-') p++;
        if (AtEnd() || s[p] < '0' || s[p] > '9') return false;
        if (s[p] == '0') {
            p++;   // no digit may follow: "01" is not a number
        } else {
            while (!AtEnd() && s[p] >= '0' && s[p] <= '9') p++;
        }
        bool fraction = false;
        if (!AtEnd() && s[p] == '.') {
            fraction = true;
            p++;
            if (AtEnd() || s[p] < '0' || s[p] > '9') return false;
            while (!AtEnd() && s[p] >= '0' && s[p] <= '9') p++;
        }
        if (!AtEnd() && (s[p] == 'e' || s[p] == 'E')) {
            fraction = true;
            p++;
            if (!AtEnd() && (s[p] == '+' || s[p] == '-')) p++;
            if (AtEnd() || s[p] < '0' || s[p] > '9') return false;
            while (!AtEnd() && s[p] >= '0' && s[p] <= '9') p++;
        }
        const char* const first = s.data() + start;
        const char* const last = s.data() + p;
        if (!fraction) {
            int32_t n = 0;
            const auto r = std::from_chars(first, last, n);
            if (r.ec == std::errc() && r.ptr == last) { v.type = Type::Int; v.i = n; return true; }
            // too big for an int: a double, as base::Value had it
        }
        double d = 0;
        const auto r = std::from_chars(first, last, d);
        if (r.ec != std::errc() || r.ptr != last) return false;   // e.g. 1e999
        v.type = Type::Double;
        v.d = d;
        return true;
    }

    bool ValueAt(Value& v, int depth) {
        SkipWs();
        if (AtEnd()) return false;
        switch (s[p]) {
        case '{': return Object(v, depth);
        case '[': return List(v, depth);
        case '"': v.type = Type::String; return String(v.s);
        case 't': v.type = Type::Bool; v.b = true; return Literal("true");
        case 'f': v.type = Type::Bool; v.b = false; return Literal("false");
        case 'n': v.type = Type::Null; return Literal("null");
        default: return Number(v);
        }
    }

    bool Object(Value& v, int depth) {
        if (depth >= kMaxDepth) return false;
        p++;   // '{'
        v.type = Type::Dict;
        SkipWs();
        if (Take('}')) return true;
        while (true) {
            SkipWs();
            std::string key;
            if (!String(key)) return false;
            SkipWs();
            if (!Take(':')) return false;
            Value item;
            if (!ValueAt(item, depth + 1)) return false;
            bool replaced = false;
            for (auto& kv : v.dict) {
                if (kv.first == key) { kv.second = std::move(item); replaced = true; break; }
            }
            if (!replaced) v.dict.emplace_back(std::move(key), std::move(item));
            SkipWs();
            if (Take('}')) return true;
            if (!Take(',')) return false;
            // the next round wants a key, so "[1,]" and {"a":1,} stop here
        }
    }

    bool List(Value& v, int depth) {
        if (depth >= kMaxDepth) return false;
        p++;   // '['
        v.type = Type::List;
        SkipWs();
        if (Take(']')) return true;
        while (true) {
            Value item;
            if (!ValueAt(item, depth + 1)) return false;
            v.list.push_back(std::move(item));
            SkipWs();
            if (Take(']')) return true;
            if (!Take(',')) return false;
        }
    }
};

}  // namespace

bool Parse(const std::string& utf8, Value& out) {
    Reader r(utf8);
    if (utf8.size() >= 3 && (unsigned char)utf8[0] == 0xEF && (unsigned char)utf8[1] == 0xBB &&
        (unsigned char)utf8[2] == 0xBF)
        r.p = 3;   // a UTF-8 BOM is allowed before the value
    Value root;
    if (!r.ValueAt(root, 0)) return false;
    r.SkipWs();
    if (!r.AtEnd()) return false;   // trailing text
    out = std::move(root);
    return true;
}

const Value* Value::Find(const std::string& key) const {
    if (type != Type::Dict) return nullptr;
    for (const auto& kv : dict)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

bool Value::Has(const std::string& key) const { return Find(key) != nullptr; }

Type Value::TypeOf(const std::string& key) const {
    const Value* v = Find(key);
    return v ? v->type : Type::Null;
}

std::string Value::Str(const std::string& key) const {
    const Value* v = Find(key);
    return v && v->type == Type::String ? v->s : std::string();
}

std::wstring Value::WStr(const std::string& key) const {
    const Value* v = Find(key);
    if (!v || v->type != Type::String || v->s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, v->s.data(), (int)v->s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, v->s.data(), (int)v->s.size(), w.data(), n);
    return w;
}

int Value::Int(const std::string& key) const {
    const Value* v = Find(key);
    return v && v->type == Type::Int ? v->i : 0;
}

bool Value::Bool(const std::string& key) const {
    const Value* v = Find(key);
    return v && v->type == Type::Bool && v->b;
}

}  // namespace jsonval
