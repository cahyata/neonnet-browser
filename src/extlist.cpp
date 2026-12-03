// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "extlist.h"
#include "json.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <map>
#include <set>
#include <string_view>

namespace extlist {
namespace {

constexpr int MAX_JSON_DEPTH = 128;

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

void AppendUtf8CodePoint(std::string& out, unsigned cp) {
    if (cp <= 0x7Fu) {
        out += (char)cp;
    } else if (cp <= 0x7FFu) {
        out += (char)(0xC0u | (cp >> 6));
        out += (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0xFFFFu) {
        out += (char)(0xE0u | (cp >> 12));
        out += (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out += (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0x10FFFFu) {
        out += (char)(0xF0u | (cp >> 18));
        out += (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out += (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out += (char)(0x80u | (cp & 0x3Fu));
    }
}

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool b = false;
    bool isInt = false;
    long long intVal = 0;
    double num = 0.0;
    std::string str;
    std::vector<JsonValue> arr;
    std::map<std::string, JsonValue> obj;

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    const JsonValue* Find(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
};

class JsonReader {
public:
    explicit JsonReader(std::string_view input) : s_(input) {
        // UTF-8 BOM occasionally appears at the start of extension JSON files.
        if (s_.size() >= 3 && (unsigned char)s_[0] == 0xEF &&
            (unsigned char)s_[1] == 0xBB && (unsigned char)s_[2] == 0xBF) {
            i_ = 3;
        }
    }

    bool Parse(JsonValue& out) {
        SkipSpace();
        if (!ParseValue(out, 0)) return false;
        SkipSpace();
        return i_ == s_.size();
    }

private:
    std::string_view s_;
    size_t i_ = 0;

    void SkipSpace() {
        while (i_ < s_.size()) {
            char c = s_[i_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') i_++;
            else break;
        }
    }

    bool Hex4(unsigned& out) {
        if (i_ + 4 > s_.size()) return false;
        unsigned v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s_[i_ + k];
            unsigned d = 0;
            if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
            else return false;
            v = (v << 4) | d;
        }
        i_ += 4;
        out = v;
        return true;
    }

    bool ParseString(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        i_++;
        out.clear();
        while (i_ < s_.size()) {
            unsigned char c = (unsigned char)s_[i_++];
            if (c == '"') return true;
            if (c < 0x20) return false;   // unescaped control character
            if (c != '\\') {
                out += (char)c;
                continue;
            }
            if (i_ >= s_.size()) return false;
            char esc = s_[i_++];
            switch (esc) {
            case '"':  out += '"'; break;
            case '\\': out += '\\'; break;
            case '/':  out += '/'; break;
            case 'b':  out += '\b'; break;
            case 'f':  out += '\f'; break;
            case 'n':  out += '\n'; break;
            case 'r':  out += '\r'; break;
            case 't':  out += '\t'; break;
            case 'u': {
                unsigned cp = 0;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (i_ + 2 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                        size_t saved = i_;
                        i_ += 2;
                        unsigned low = 0;
                        if (Hex4(low) && low >= 0xDC00u && low <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        } else {
                            i_ = saved;
                            cp = 0xFFFDu;
                        }
                    } else {
                        cp = 0xFFFDu;
                    }
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    cp = 0xFFFDu;
                }
                AppendUtf8CodePoint(out, cp);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const size_t start = i_;
        if (s_[i_] == '-') i_++;
        if (i_ >= s_.size()) return false;
        if (s_[i_] == '0') {
            i_++;
        } else if (s_[i_] >= '1' && s_[i_] <= '9') {
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        } else {
            return false;
        }
        bool hasFracOrExp = false;
        if (i_ < s_.size() && s_[i_] == '.') {
            hasFracOrExp = true;
            i_++;
            if (i_ >= s_.size() || s_[i_] < '0' || s_[i_] > '9') return false;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            hasFracOrExp = true;
            i_++;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) i_++;
            if (i_ >= s_.size() || s_[i_] < '0' || s_[i_] > '9') return false;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        }

        const std::string token(s_.substr(start, i_ - start));
        out = JsonValue();
        out.type = JsonValue::Type::Number;
        if (!hasFracOrExp) {
            errno = 0;
            char* endPtr = nullptr;
            long long iv = std::strtoll(token.c_str(), &endPtr, 10);
            if (errno == 0 && endPtr == token.c_str() + token.size()) {
                out.isInt = true;
                out.intVal = iv;
                out.num = (double)iv;
                return true;
            }
        }
        out.isInt = false;
        out.num = std::strtod(token.c_str(), nullptr);
        return true;
    }

    bool ParseArray(JsonValue& out, int depth) {
        if (depth >= MAX_JSON_DEPTH) return false;
        i_++;   // '['
        out = JsonValue();
        out.type = JsonValue::Type::Array;
        SkipSpace();
        if (i_ < s_.size() && s_[i_] == ']') { i_++; return true; }
        for (;;) {
            JsonValue elem;
            if (!ParseValue(elem, depth + 1)) return false;
            out.arr.push_back(std::move(elem));
            SkipSpace();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ']') { i_++; return true; }
            if (s_[i_] != ',') return false;
            i_++;
            SkipSpace();
        }
    }

    bool ParseObject(JsonValue& out, int depth) {
        if (depth >= MAX_JSON_DEPTH) return false;
        i_++;   // '{'
        out = JsonValue();
        out.type = JsonValue::Type::Object;
        SkipSpace();
        if (i_ < s_.size() && s_[i_] == '}') { i_++; return true; }
        for (;;) {
            std::string key;
            if (!ParseString(key)) return false;
            SkipSpace();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            i_++;
            SkipSpace();
            JsonValue val;
            if (!ParseValue(val, depth + 1)) return false;
            out.obj[std::move(key)] = std::move(val);
            SkipSpace();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == '}') { i_++; return true; }
            if (s_[i_] != ',') return false;
            i_++;
            SkipSpace();
        }
    }

    bool ParseValue(JsonValue& out, int depth) {
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '"') {
            out = JsonValue();
            out.type = JsonValue::Type::String;
            return ParseString(out.str);
        }
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber(out);
        if (s_.substr(i_, 4) == "true") {
            i_ += 4;
            out = JsonValue();
            out.type = JsonValue::Type::Bool;
            out.b = true;
            return true;
        }
        if (s_.substr(i_, 5) == "false") {
            i_ += 5;
            out = JsonValue();
            out.type = JsonValue::Type::Bool;
            out.b = false;
            return true;
        }
        if (s_.substr(i_, 4) == "null") {
            i_ += 4;
            out = JsonValue();
            out.type = JsonValue::Type::Null;
            return true;
        }
        return false;
    }
};

bool ParseJson(const std::string& text, JsonValue& out) {
    JsonReader reader(text);
    return reader.Parse(out);
}

bool ValidId(const std::wstring& id) {
    if (id.size() != 32) return false;
    for (wchar_t c : id) {
        if (c < L'a' || c > L'p') return false;
    }
    return true;
}

bool IsListedLocation(const JsonValue& setting) {
    const JsonValue* loc = setting.Find("location");
    if (!loc || !loc->isNumber() || !loc->isInt) return false;
    return loc->intVal == 1 || loc->intVal == 4;
}

bool IsDisabled(const JsonValue& setting) {
    if (const JsonValue* dr = setting.Find("disable_reasons")) {
        if (dr->isArray() && !dr->arr.empty()) return true;
        if (dr->isNumber() && (dr->isInt ? dr->intVal != 0 : dr->num != 0.0)) return true;
        if (dr->isBool() && dr->b) return true;
        if (dr->isString() && !dr->str.empty()) return true;
        if (dr->isObject() && !dr->obj.empty()) return true;
    }
    if (const JsonValue* st = setting.Find("state")) {
        if (st->isNumber() && (st->isInt ? st->intVal == 0 : st->num == 0.0)) return true;
        if (st->isBool() && !st->b) return true;
    }
    return false;
}

// Relative path inside the extension root only: reject absolute paths, "..", control characters,
// drive letters and URL schemes.
std::wstring SanitizePagePath(const std::wstring& raw) {
    for (wchar_t c : raw) {
        if (c < 0x20 || c == 0x7F) return {};
    }
    size_t a = 0, b = raw.size();
    while (a < b && (raw[a] == L' ' || raw[a] == L'\t')) a++;
    while (b > a && (raw[b - 1] == L' ' || raw[b - 1] == L'\t')) b--;
    if (a == b) return {};
    const std::wstring s = raw.substr(a, b - a);
    if (s[0] == L'/' || s[0] == L'\\') return {};
    if (s.find(L"..") != std::wstring::npos) return {};
    const size_t qf = s.find_first_of(L"?#");
    const std::wstring pathPart = qf == std::wstring::npos ? s : s.substr(0, qf);
    if (pathPart.empty()) return {};
    if (pathPart.find(L':') != std::wstring::npos) return {};
    return s;
}

std::map<std::wstring, std::wstring> ParseMessages(const std::string& messagesJson) {
    std::map<std::wstring, std::wstring> msgs;
    if (messagesJson.empty()) return msgs;
    JsonValue root;
    if (!ParseJson(messagesJson, root) || !root.isObject()) return msgs;
    for (const auto& kv : root.obj) {
        if (!kv.second.isObject()) continue;
        const JsonValue* msg = kv.second.Find("message");
        if (msg && msg->isString()) {
            msgs[Lower(Wide(kv.first))] = Wide(msg->str);
        }
    }
    return msgs;
}

bool ValidMsgKeyChar(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
           (c >= L'0' && c <= L'9') || c == L'_' || c == L'@' || c == L'-';
}

std::wstring ResolveMessages(const std::wstring& raw, const std::map<std::wstring, std::wstring>& msgs) {
    std::wstring out;
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t start = raw.find(L"__MSG_", pos);
        if (start == std::wstring::npos) {
            out.append(raw, pos, raw.size() - pos);
            break;
        }
        const size_t keyStart = start + 6;
        size_t end = keyStart;
        while (end < raw.size() && ValidMsgKeyChar(raw[end])) {
            if (raw[end] == L'_' && end + 1 < raw.size() && raw[end + 1] == L'_') break;
            end++;
        }
        if (end == keyStart || end + 1 >= raw.size() || raw[end] != L'_' || raw[end + 1] != L'_') {
            out.append(raw, pos, keyStart - pos);
            pos = keyStart;
            continue;
        }
        out.append(raw, pos, start - pos);
        const std::wstring key = raw.substr(keyStart, end - keyStart);
        const auto it = msgs.find(Lower(key));
        out += (it != msgs.end()) ? it->second : key;
        pos = end + 2;
    }
    return out;
}

std::wstring StringField(const JsonValue& obj, const char* key) {
    const JsonValue* v = obj.Find(key);
    return (v && v->isString()) ? Wide(v->str) : std::wstring();
}

std::wstring NestedStringField(const JsonValue& obj, const char* outerKey, const char* innerKey) {
    const JsonValue* outer = obj.Find(outerKey);
    if (!outer || !outer->isObject()) return {};
    return StringField(*outer, innerKey);
}

// The names in "permissions" that are APIs: "tabs", "declarativeNetRequest", "storage". Manifest V2 also
// lists match patterns there; those belong to the hosts (see Hosts()).
bool IsHostPattern(const std::string& s) { return s == "<all_urls>" || s.find("://") != std::string::npos; }

bool ValidPermissionName(const std::string& s) {
    if (s.empty() || s.size() > 64 || !std::isalpha((unsigned char)s[0])) return false;
    for (unsigned char c : s) if (!std::isalnum(c) && c != '.' && c != '_') return false;
    return true;
}

bool CoversEverySite(const std::string& p) {
    return p == "<all_urls>" || p == "*://*/*" || p == "http://*/*" || p == "https://*/*";
}

void ReadAccess(const JsonValue& manifest, Entry& e) {
    constexpr size_t MAX_PERMISSIONS = 40, MAX_HOSTS = 30, MAX_PATTERN = 200;
    std::set<std::string> perms, hosts;
    auto addHost = [&](const std::string& p) {
        if (p.empty() || p.size() > MAX_PATTERN || hosts.size() >= MAX_HOSTS) return;
        if (hosts.insert(p).second) {
            e.hosts.push_back(Wide(p));
            if (CoversEverySite(p)) e.allSites = true;
        }
    };
    if (const JsonValue* list = manifest.Find("permissions"); list && list->isArray())
        for (const JsonValue& v : list->arr) {
            if (!v.isString()) continue;
            if (IsHostPattern(v.str)) addHost(v.str);
            else if (ValidPermissionName(v.str) && perms.size() < MAX_PERMISSIONS && perms.insert(v.str).second)
                e.permissions.push_back(Wide(v.str));
        }
    if (const JsonValue* list = manifest.Find("host_permissions"); list && list->isArray())
        for (const JsonValue& v : list->arr) if (v.isString()) addHost(v.str);
    if (const JsonValue* scripts = manifest.Find("content_scripts"); scripts && scripts->isArray())
        for (const JsonValue& cs : scripts->arr)
            if (const JsonValue* m = cs.Find("matches"); m && m->isArray())
                for (const JsonValue& v : m->arr) if (v.isString()) addHost(v.str);
}

bool EndsWithPng(const std::wstring& s) {
    return s.size() >= 4 && Lower(s.substr(s.size() - 4)) == L".png";
}

std::wstring SanitizePngPath(const std::string& rawUtf8) {
    const std::wstring p = SanitizePagePath(Wide(rawUtf8));
    return EndsWithPng(p) ? p : std::wstring();
}

bool ParseIconSize(const std::string& key, int& size) {
    if (key.empty()) return false;
    long long v = 0;
    for (char c : key) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
        if (v > INT_MAX) return false;
    }
    size = (int)v;
    return true;
}

// Pick the smallest size >= 32, or the largest below 32 when none is >= 32.
std::wstring PickIcon(const JsonValue* val) {
    if (!val) return {};
    if (val->isString()) return SanitizePngPath(val->str);
    if (!val->isObject()) return {};
    int bestGe32Size = INT_MAX;
    int bestLt32Size = -1;
    std::wstring bestGe32;
    std::wstring bestLt32;
    for (const auto& kv : val->obj) {
        int sz = 0;
        if (!ParseIconSize(kv.first, sz) || !kv.second.isString()) continue;
        std::wstring p = SanitizePngPath(kv.second.str);
        if (p.empty()) continue;
        if (sz >= 32) {
            if (sz < bestGe32Size) {
                bestGe32Size = sz;
                bestGe32 = std::move(p);
            }
        } else if (sz > bestLt32Size) {
            bestLt32Size = sz;
            bestLt32 = std::move(p);
        }
    }
    return !bestGe32.empty() ? bestGe32 : bestLt32;
}

}  // namespace

std::vector<Entry> Build(const std::string& preferencesJson, const std::vector<Source>& sources) {
    std::vector<Entry> out;
    JsonValue prefsRoot;
    if (!ParseJson(preferencesJson, prefsRoot) || !prefsRoot.isObject()) return out;
    const JsonValue* extensions = prefsRoot.Find("extensions");
    if (!extensions || !extensions->isObject()) return out;
    const JsonValue* settings = extensions->Find("settings");
    if (!settings || !settings->isObject()) return out;

    std::set<std::wstring> seen;
    for (const Source& src : sources) {
        if (!ValidId(src.id)) continue;
        if (!seen.insert(src.id).second) continue;

        const JsonValue* setting = settings->Find(Utf8(src.id));
        if (!setting || !setting->isObject()) continue;
        if (!IsListedLocation(*setting)) continue;

        JsonValue manifest;
        if (!ParseJson(src.manifestJson, manifest) || !manifest.isObject()) continue;

        const std::map<std::wstring, std::wstring> msgs = ParseMessages(src.messagesJson);

        Entry e;
        e.id = src.id;
        e.name = ResolveMessages(StringField(manifest, "name"), msgs);
        e.version = StringField(manifest, "version");
        e.description = ResolveMessages(StringField(manifest, "description"), msgs);
        e.enabled = !IsDisabled(*setting);
        const JsonValue* webstore = setting->Find("from_webstore");
        e.fromStore = webstore && webstore->isBool() && webstore->b;

        if (const JsonValue* mv = manifest.Find("manifest_version"); mv && mv->isNumber()) e.manifestVersion = (int)mv->num;
        const std::wstring home = StringField(manifest, "homepage_url");
        if (home.rfind(L"https://", 0) == 0 || home.rfind(L"http://", 0) == 0) e.homepage = home;
        ReadAccess(manifest, e);

        std::wstring rawOptions = StringField(manifest, "options_page");
        if (rawOptions.empty()) rawOptions = NestedStringField(manifest, "options_ui", "page");
        e.optionsPage = SanitizePagePath(rawOptions);
        e.hasOptions = !e.optionsPage.empty();

        std::wstring rawPopup = NestedStringField(manifest, "action", "default_popup");
        if (rawPopup.empty()) rawPopup = NestedStringField(manifest, "browser_action", "default_popup");
        e.popupPage = SanitizePagePath(rawPopup);
        e.hasPopup = !e.popupPage.empty();

        if (const JsonValue* action = manifest.Find("action"))
            e.iconPath = PickIcon(action->Find("default_icon"));
        if (e.iconPath.empty())
            if (const JsonValue* ba = manifest.Find("browser_action"))
                e.iconPath = PickIcon(ba->Find("default_icon"));
        if (e.iconPath.empty())
            e.iconPath = PickIcon(manifest.Find("icons"));

        out.push_back(std::move(e));
    }

    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        const std::wstring al = Lower(a.name);
        const std::wstring bl = Lower(b.name);
        if (al != bl) return al < bl;
        return a.id < b.id;
    });
    return out;
}

void Overlay(std::vector<Entry>& entries, std::map<std::wstring, bool>& wanted) {
    // Chromium writes its preferences lazily, so the list read from disk can still show "on" for
    // several seconds after the user turned the extension off (or the other way round). `wanted`
    // holds each switch still waiting for the profile to catch up: an entry that already agrees is
    // dropped from it, because there is nothing left to correct, and the rest show the asked state.
    for (Entry& e : entries) {
        const auto it = wanted.find(e.id);
        if (it == wanted.end()) continue;
        if (e.enabled == it->second) wanted.erase(it);
        else e.enabled = it->second;
    }
    // An id that is no longer listed is an extension removed in the meantime.
    for (auto it = wanted.begin(); it != wanted.end();) {
        bool listed = false;
        for (const Entry& e : entries) {
            if (e.id == it->first) {
                listed = true;
                break;
            }
        }
        if (listed) ++it;
        else it = wanted.erase(it);
    }
}

std::wstring PageUrl(const std::vector<Entry>& entries, const std::wstring& id, const std::wstring& page) {
    if (page == L"manage" && id.empty()) return L"chrome://extensions/";
    for (const Entry& e : entries) {
        if (e.id != id) continue;
        if (page == L"manage") return L"chrome://extensions/?id=" + e.id;
        const std::wstring& rel = page == L"options" ? e.optionsPage : page == L"popup" ? e.popupPage : std::wstring();
        if (rel.empty()) return {};
        return L"chrome-extension://" + e.id + L"/" + rel;
    }
    return {};
}

const wchar_t* StoreUrl() { return L"https://chromewebstore.google.com/"; }

std::wstring PngDataUrl(const std::string& bytes) {
    constexpr size_t MAX_ICON_BYTES = 65536;
    if (bytes.size() < 8 || bytes.size() > MAX_ICON_BYTES) return {};
    static constexpr unsigned char kPngSig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    if (std::memcmp(bytes.data(), kPngSig, 8) != 0) return {};

    static constexpr wchar_t kB64[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring out = L"data:image/png;base64,";
    out.reserve(out.size() + ((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const unsigned b0 = (unsigned char)bytes[i];
        const bool has1 = i + 1 < bytes.size();
        const bool has2 = i + 2 < bytes.size();
        const unsigned b1 = has1 ? (unsigned char)bytes[i + 1] : 0u;
        const unsigned b2 = has2 ? (unsigned char)bytes[i + 2] : 0u;
        const unsigned triple = (b0 << 16) | (b1 << 8) | b2;
        out += kB64[(triple >> 18) & 0x3Fu];
        out += kB64[(triple >> 12) & 0x3Fu];
        out += has1 ? kB64[(triple >> 6) & 0x3Fu] : L'=';
        out += has2 ? kB64[triple & 0x3Fu] : L'=';
    }
    return out;
}

namespace {
std::string StringArray(const std::vector<std::wstring>& items) {
    std::string o = "[";
    for (size_t i = 0; i < items.size(); i++) o += (i ? "," : "") + JsonUtf8(items[i]);
    return o + "]";
}
}  // namespace

std::string ToJson(const std::vector<Entry>& entries) {
    std::string o = "[";
    for (size_t i = 0; i < entries.size(); i++) {
        const Entry& e = entries[i];
        if (i) o += ",";
        o += "{\"id\":" + JsonUtf8(e.id) +
             ",\"name\":" + JsonUtf8(e.name) +
             ",\"version\":" + JsonUtf8(e.version) +
             ",\"description\":" + JsonUtf8(e.description) +
             ",\"enabled\":" + (e.enabled ? "true" : "false") +
             ",\"fromStore\":" + (e.fromStore ? "true" : "false") +
             ",\"hasOptions\":" + (e.hasOptions ? "true" : "false") +
             ",\"hasPopup\":" + (e.hasPopup ? "true" : "false") +
             ",\"optionsPage\":" + JsonUtf8(e.optionsPage) +
             ",\"popupPage\":" + JsonUtf8(e.popupPage) +
             ",\"icon\":" + JsonUtf8(e.icon) +
             ",\"manifestVersion\":" + std::to_string(e.manifestVersion) +
             ",\"homepage\":" + JsonUtf8(e.homepage) +
             ",\"permissions\":" + StringArray(e.permissions) +
             ",\"hosts\":" + StringArray(e.hosts) +
             ",\"allSites\":" + (e.allSites ? "true" : "false") + "}";
    }
    return o + "]";
}

}  // namespace extlist
