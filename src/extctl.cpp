// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "extctl.h"

#include <map>
#include <string_view>
#include <vector>

namespace extctl {

namespace {

constexpr size_t MAX_JSON_DEPTH = 64;
constexpr size_t MAX_ERROR_CHARS = 120;

// A long inner error is still only a line in the list page.
std::string Short(const std::string& s) {
    if (s.size() <= MAX_ERROR_CHARS) return s;
    size_t n = MAX_ERROR_CHARS;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;   // do not split a UTF-8 character
    return s.substr(0, n);
}

void AppendUtf8(std::string& out, unsigned cp) {
    if (cp <= 0x7Fu) {
        out += (char)cp;
    } else if (cp <= 0x7FFu) {
        out += (char)(0xC0u | (cp >> 6));
        out += (char)(0x80u | (cp & 0x3Fu));
    } else {
        out += (char)(0xE0u | (cp >> 12));
        out += (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out += (char)(0x80u | (cp & 0x3Fu));
    }
}

// Just enough JSON to read a Runtime.evaluate answer and the object inside its string. The text is
// untrusted (it comes back from a page), so every read is bounded and nothing recurses deeply.
struct Value {
    enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    bool b = false;
    std::string str;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    bool IsBool() const { return kind == Kind::Bool; }
    bool IsString() const { return kind == Kind::String; }
    bool IsObject() const { return kind == Kind::Object; }

    const Value* Find(const char* key) const {
        if (kind != Kind::Object) return nullptr;
        const auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
};

class Reader {
public:
    explicit Reader(std::string_view text) : s_(text) {}

    bool Parse(Value& out) {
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
            const char c = s_[i_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') i_++;
            else break;
        }
    }

    bool ParseString(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        i_++;
        while (i_ < s_.size()) {
            const unsigned char c = (unsigned char)s_[i_++];
            if (c == '"') return true;
            if (c < 0x20) return false;   // unescaped control character
            if (c != '\\') {
                out += (char)c;
                continue;
            }
            if (i_ >= s_.size()) return false;
            const char esc = s_[i_++];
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
                if (i_ + 4 > s_.size()) return false;
                unsigned cp = 0;
                for (int k = 0; k < 4; k++) {
                    const char h = s_[i_ + k];
                    unsigned d = 0;
                    if (h >= '0' && h <= '9') d = (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') d = (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') d = (unsigned)(h - 'A' + 10);
                    else return false;
                    cp = (cp << 4) | d;
                }
                i_ += 4;
                if (cp >= 0xD800u && cp <= 0xDFFFu) cp = 0xFFFDu;
                AppendUtf8(out, cp);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool ParseNumber() {
        if (s_[i_] == '-') i_++;
        if (i_ >= s_.size()) return false;
        if (s_[i_] == '0') {
            i_++;
        } else if (s_[i_] >= '1' && s_[i_] <= '9') {
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        } else {
            return false;
        }
        if (i_ < s_.size() && s_[i_] == '.') {
            i_++;
            if (i_ >= s_.size() || s_[i_] < '0' || s_[i_] > '9') return false;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            i_++;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) i_++;
            if (i_ >= s_.size() || s_[i_] < '0' || s_[i_] > '9') return false;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
        }
        return true;
    }

    bool ParseArray(Value& out, size_t depth) {
        if (depth >= MAX_JSON_DEPTH) return false;
        i_++;   // '['
        out = Value();
        out.kind = Value::Kind::Array;
        SkipSpace();
        if (i_ < s_.size() && s_[i_] == ']') { i_++; return true; }
        for (;;) {
            Value elem;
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

    bool ParseObject(Value& out, size_t depth) {
        if (depth >= MAX_JSON_DEPTH) return false;
        i_++;   // '{'
        out = Value();
        out.kind = Value::Kind::Object;
        SkipSpace();
        if (i_ < s_.size() && s_[i_] == '}') { i_++; return true; }
        for (;;) {
            std::string key;
            if (!ParseString(key)) return false;
            SkipSpace();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            i_++;
            SkipSpace();
            Value val;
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

    bool ParseValue(Value& out, size_t depth) {
        if (i_ >= s_.size()) return false;
        const char c = s_[i_];
        if (c == '"') {
            out = Value();
            out.kind = Value::Kind::String;
            return ParseString(out.str);
        }
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '-' || (c >= '0' && c <= '9')) {
            if (!ParseNumber()) return false;
            out = Value();
            out.kind = Value::Kind::Number;
            return true;
        }
        if (s_.substr(i_, 4) == "true") {
            i_ += 4;
            out = Value();
            out.kind = Value::Kind::Bool;
            out.b = true;
            return true;
        }
        if (s_.substr(i_, 5) == "false") {
            i_ += 5;
            out = Value();
            out.kind = Value::Kind::Bool;
            return true;
        }
        if (s_.substr(i_, 4) == "null") {
            i_ += 4;
            out = Value();
            return true;
        }
        return false;
    }
};

}  // namespace

bool ValidId(const std::wstring& id) {
    if (id.size() != 32) return false;
    for (wchar_t c : id) {
        if (c < L'a' || c > L'p') return false;
    }
    return true;
}

// chrome.management.setEnabled resolves once the switch is made; getAll then reports the state
// Chromium actually stored, which is what the list page should show. A switch to the state it already
// has still goes through chrome.management, so the answer is the same either way.
std::string SetEnabledScript(const std::wstring& id, bool on) {
    if (!ValidId(id)) return {};
    const std::string sid(id.begin(), id.end());
    // The page can report "complete" before chrome.management exists in it: wait for it, for 5 seconds.
    return "new Promise(function(r){var id='" + sid + "',on=" + (on ? "true" : "false") + ",t=0;"
           "(function go(){"
           "if(typeof chrome==='undefined'||!chrome.management){"
           "if(t++>50){r(JSON.stringify({ok:false,error:'not ready'}))}else{setTimeout(go,100)}return}"
           "chrome.management.setEnabled(id,on).then(function(){return chrome.management.getAll()})"
           ".then(function(l){var o=l.filter(function(x){return x.id===id})[0];"
           "r(o?JSON.stringify({ok:true,enabled:!!o.enabled}):JSON.stringify({ok:false,error:'not found'}))},"
           "function(e){r(JSON.stringify({ok:false,error:String(e&&e.message||e)}))})})()})";
}

Outcome ParseOutcome(const std::string& devtoolsResult) {
    Outcome out;
    if (devtoolsResult.empty()) {
        out.error = "no answer";
        return out;
    }

    Value root;
    if (!Reader(devtoolsResult).Parse(root) || !root.IsObject()) {
        out.error = "bad answer";
        return out;
    }
    if (root.Find("exceptionDetails")) {
        out.error = "script failed";
        return out;
    }

    const Value* result = root.Find("result");
    if (!result || !result->IsObject()) {
        out.error = "no answer";
        return out;
    }
    const Value* value = result->Find("value");
    if (!value) {
        out.error = "no answer";
        return out;
    }
    if (!value->IsString()) {
        out.error = "bad answer";
        return out;
    }

    // The promise resolved to a JSON text, which is the only thing trusted here.
    Value inner;
    if (!Reader(value->str).Parse(inner) || !inner.IsObject()) {
        out.error = "bad answer";
        return out;
    }
    const Value* ok = inner.Find("ok");
    if (!ok || !ok->IsBool()) {
        out.error = "bad answer";
        return out;
    }
    if (ok->b) {
        const Value* enabled = inner.Find("enabled");
        if (!enabled || !enabled->IsBool()) {
            out.error = "bad answer";
            return out;
        }
        out.ok = true;
        out.enabled = enabled->b;
        return out;
    }

    const Value* error = inner.Find("error");
    if (error && error->IsString() && !error->str.empty()) out.error = Short(error->str);
    else out.error = "script failed";
    return out;
}

void Pending::Add(int messageId, const std::wstring& extId, bool wantEnabled) {
    constexpr size_t MAX_PENDING = 16;
    if (items_.size() >= MAX_PENDING) items_.pop_front();
    items_.push_back(Item{messageId, extId, wantEnabled});
}

bool Pending::Take(int messageId, std::wstring& extId, bool& wantEnabled) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->messageId != messageId) continue;
        extId = it->extId;
        wantEnabled = it->wantEnabled;
        items_.erase(it);
        return true;
    }
    return false;
}

size_t Pending::Size() const { return items_.size(); }

void Switcher::Request(Host& host, const std::wstring& id, bool on) {
    queue_.emplace_back(id, on);
    Flush(host);
}

void Switcher::Flush(Host& host) {
    if (queue_.empty()) return;
    if (!host.EnsurePage()) {
        queue_.clear();
        return;
    }
    if (!host.PageReady()) {
        if (++tries_ > MAX_TRIES) {
            queue_.clear();
            tries_ = 0;
        } else {
            host.Retry(RETRY_MS);
        }
        return;
    }
    tries_ = 0;
    for (const auto& q : queue_) {
        const std::string script = SetEnabledScript(q.first, q.second);
        if (script.empty()) continue;
        const int messageId = host.Evaluate(script);
        if (messageId) pending_.Add(messageId, q.first, q.second);
    }
    queue_.clear();
}

void Switcher::Answer(Host& host, int messageId, bool success, const std::string& text) {
    std::wstring id;
    bool wanted = false;
    if (!pending_.Take(messageId, id, wanted)) return;
    const Outcome o = success ? ParseOutcome(text) : Outcome();
    if (!o.ok) return;   // the page keeps asking the list, sees no change and says so
    host.Publish(id, o.enabled);
}

void Switcher::Closed() { queue_.clear(); }

size_t Switcher::Queued() const { return queue_.size(); }

size_t Switcher::Waiting() const { return pending_.Size(); }

}  // namespace extctl
