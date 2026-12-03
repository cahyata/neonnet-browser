// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "profileprefs.h"
#include "files.h"
#include <windows.h>
#include <cstddef>

namespace profileprefs {

namespace {

constexpr size_t NONE = std::string::npos;
constexpr size_t LIMIT = 64u * 1024 * 1024;   // a Preferences file this large is not Chromium's

size_t SkipSpace(const std::string& s, size_t i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
    return i;
}

// s[i] is the opening quote: the index after the closing one, or NONE.
size_t SkipString(const std::string& s, size_t i) {
    for (i++; i < s.size(); i++) {
        if (s[i] == '\\') i++;
        else if (s[i] == '"') return i + 1;
    }
    return NONE;
}

// The index after the JSON value that starts at s[i], or NONE. A number, true, false or null is
// whatever runs up to the next separator: the text is not checked beyond that.
size_t SkipValue(const std::string& s, size_t i) {
    if (i >= s.size()) return NONE;
    if (s[i] == '"') return SkipString(s, i);
    if (s[i] == '{' || s[i] == '[') {
        int depth = 0;
        for (; i < s.size(); i++) {
            const char c = s[i];
            if (c == '"') { i = SkipString(s, i); if (i == NONE) return NONE; i--; }
            else if (c == '{' || c == '[') depth++;
            else if (c == '}' || c == ']') { if (--depth == 0) return i + 1; }
        }
        return NONE;
    }
    const size_t start = i;
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') i++;
    return i == start ? NONE : i;
}

struct Member {
    bool found = false;
    bool empty = true;          // the object has no member at all
    size_t open = 0;            // the "{" of the object
    size_t valueBegin = 0, valueEnd = 0;   // the value of `key`, when found
};

// Looks `key` up in the object that starts at s[open] == '{'. False: the object is not well formed.
bool Find(const std::string& s, size_t open, const char* key, Member& m) {
    m = Member();
    m.open = open;
    const std::string quoted = std::string("\"") + key + "\"";
    size_t i = SkipSpace(s, open + 1);
    if (i < s.size() && s[i] == '}') return true;
    m.empty = false;
    for (;;) {
        if (i >= s.size() || s[i] != '"') return false;
        const size_t keyEnd = SkipString(s, i);
        if (keyEnd == NONE) return false;
        const bool match = s.compare(i, keyEnd - i, quoted) == 0;
        i = SkipSpace(s, keyEnd);
        if (i >= s.size() || s[i] != ':') return false;
        i = SkipSpace(s, i + 1);
        const size_t end = SkipValue(s, i);
        if (end == NONE) return false;
        if (match && !m.found) { m.found = true; m.valueBegin = i; m.valueEnd = end; }
        i = SkipSpace(s, end);
        if (i >= s.size()) return false;
        if (s[i] == '}') return true;
        if (s[i] != ',') return false;
        i = SkipSpace(s, i + 1);
    }
}

bool IsWhitespaceOnly(const std::string& s) { return SkipSpace(s, 0) == s.size(); }

}  // namespace

Outcome BlockExternalExtensions(std::string& text) {
    static const char KEY[] = "block_external_extensions";
    if (IsWhitespaceOnly(text)) {
        text = "{\"extensions\":{\"block_external_extensions\":true}}";
        return Outcome::Changed;
    }
    const size_t top = SkipSpace(text, 0);
    if (text[top] != '{') return Outcome::Unreadable;
    // One whole object and nothing after it, before anything is changed.
    const size_t topEnd = SkipValue(text, top);
    if (topEnd == NONE || !IsWhitespaceOnly(text.substr(topEnd))) return Outcome::Unreadable;

    Member ext;
    if (!Find(text, top, "extensions", ext)) return Outcome::Unreadable;
    if (!ext.found) {
        text.insert(top + 1, std::string("\"extensions\":{\"") + KEY + "\":true}" + (ext.empty ? "" : ","));
        return Outcome::Changed;
    }
    if (text[ext.valueBegin] != '{') return Outcome::Unreadable;
    Member block;
    if (!Find(text, ext.valueBegin, KEY, block)) return Outcome::Unreadable;
    if (!block.found) {
        text.insert(ext.valueBegin + 1, std::string("\"") + KEY + "\":true" + (block.empty ? "" : ","));
        return Outcome::Changed;
    }
    if (text.compare(block.valueBegin, block.valueEnd - block.valueBegin, "true") == 0) return Outcome::Already;
    text.replace(block.valueBegin, block.valueEnd - block.valueBegin, "true");
    return Outcome::Changed;
}

Result BlockExternalExtensionsIn(const std::wstring& profileFolder) {
    // The folders above it, the way the profile is made on a first start.
    for (size_t i = 3; i <= profileFolder.size(); i++) {
        if (i == profileFolder.size() || profileFolder[i] == L'\\') CreateDirectoryW(profileFolder.substr(0, i).c_str(), nullptr);
    }
    const std::wstring path = profileFolder + L"\\Preferences";
    files::Saved file(path, LIMIT);
    std::string text;
    const files::Saved::State state = file.Load(text);
    if (state == files::Saved::State::Unreadable) return Result::Skipped;
    switch (BlockExternalExtensions(text)) {
    case Outcome::Already: return Result::Already;
    case Outcome::Unreadable: return Result::Skipped;
    case Outcome::Changed: return file.Save(text) ? Result::Written : Result::Skipped;
    }
    return Result::Skipped;
}

}  // namespace profileprefs
