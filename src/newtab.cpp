// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

#include "newtab.h"
#include "files.h"
#include "json.h"
#include "jsonval.h"
#include <cwctype>
#include <mutex>

namespace newtab {
namespace {

const size_t MAX_NOTE = 65536, MAX_DIALS = 18, MAX_TITLE = 60;

std::mutex g_mu;
std::wstring g_note;
std::vector<Dial> g_dials;
files::Saved g_file;
bool g_incognito = false;

void DefaultDialsLocked() {
    g_dials = {
        { L"YOUTUBE",   L"https://www.youtube.com" },
        { L"GITHUB",    L"https://github.com" },
        { L"WIKIPEDIA", L"https://en.wikipedia.org" },
        { L"REDDIT",    L"https://www.reddit.com" },
        { L"GMAIL",     L"https://mail.google.com" },
        { L"MAPS",      L"https://www.google.com/maps" },
    };
}

bool UrlOk(const std::wstring& u) {
    if (u.empty() || u.size() > 1024) return false;
    for (wchar_t c : u) if (c < 0x20 || c == 0x7f) return false;
    std::wstring low = u;
    for (auto& c : low) c = (wchar_t)towlower(c);
    return low.rfind(L"https://", 0) == 0 || low.rfind(L"http://", 0) == 0 || low.rfind(L"file:///", 0) == 0;
}

void Trim(std::wstring& s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
}

// A link as it is kept. False when its address cannot be one.
bool Tidy(Dial& d) {
    if (!UrlOk(d.url)) return false;
    if (d.title.empty()) d.title = d.url;
    if (d.title.size() > MAX_TITLE) d.title.resize(MAX_TITLE);
    return true;
}

std::string DialsJsonLocked() {
    std::string o = "[";
    for (size_t i = 0; i < g_dials.size(); i++) {
        if (i) o += ",";
        o += "{\"title\":" + JsonUtf8(g_dials[i].title) + ",\"url\":" + JsonUtf8(g_dials[i].url) + "}";
    }
    return o + "]";
}

void SaveLocked() {
    if (!g_incognito) g_file.Save("{\"note\":" + JsonUtf8(g_note) + ",\"dials\":" + DialsJsonLocked() + "}\n");
}

void ReadLocked(const Reader& decode) {
    std::string data;
    if (g_file.Load(data) != files::Saved::State::Read) return;
    Document doc;
    if (!decode(data, doc)) { g_file.Unrecognised(); return; }
    bool understood = doc.complete;
    if (doc.hasNote) {
        g_note = doc.note;
        if (g_note.size() > MAX_NOTE) { g_note.resize(MAX_NOTE); understood = false; }
    }
    if (doc.hasDials) {
        g_dials.clear();
        for (Dial d : doc.dials) {
            const bool cut = d.title.size() > MAX_TITLE;
            if (g_dials.size() >= MAX_DIALS || !Tidy(d)) { understood = false; continue; }
            if (cut) understood = false;
            g_dials.push_back(std::move(d));
        }
    }
    if (!understood) g_file.Unrecognised();
}

}  // namespace

void Load(const std::wstring& folder, const Reader& decode, bool incognito) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_note.clear();
    DefaultDialsLocked();
    g_incognito = incognito;
    g_file = files::Saved(folder + L"\\newtab.dat", 512 * 1024);
    ReadLocked(decode);
}

// A JSON object with "note", "dials" or both. It is complete only when it holds those two keys and
// nothing else, each of the expected type; a "note" that is not text and a "dials" that is not a
// list are read as absent, and an entry of the list that is not an object is left out.
bool Decode(const std::string& json, Document& doc) {
    jsonval::Value v;
    if (!jsonval::Parse(json, v) || v.type != jsonval::Type::Dict) return false;
    doc.complete = v.dict.size() == (size_t)v.Has("note") + (size_t)v.Has("dials");
    if (v.Has("note")) {
        doc.hasNote = true;
        doc.note = v.WStr("note");
        if (v.TypeOf("note") != jsonval::Type::String) doc.complete = false;
    }
    if (!v.Has("dials")) return true;
    if (v.TypeOf("dials") != jsonval::Type::List) { doc.complete = false; return true; }
    doc.hasDials = true;
    for (const jsonval::Value& item : v.Find("dials")->list) {
        if (item.type != jsonval::Type::Dict) { doc.complete = false; continue; }
        doc.dials.push_back({ item.WStr("title"), item.WStr("url") });
    }
    return true;
}

bool SaveNoteFromJson(const std::string& body) {
    Document doc;
    if (!Decode(body, doc) || !doc.hasNote) return false;
    SetNote(std::move(doc.note));
    return true;
}

bool SaveDialsFromJson(const std::string& body, std::string& error) {
    Document doc;
    if (!Decode(body, doc)) { error = "Invalid JSON payload."; return false; }
    if (!doc.hasDials) { error = "Missing dials list."; return false; }
    return SetDials(doc.dials, error);
}

std::string Json() {
    std::lock_guard<std::mutex> lock(g_mu);
    return std::string("{\"incognito\":") + (g_incognito ? "true" : "false") + ",\"note\":" + JsonUtf8(g_note) +
           ",\"dials\":" + DialsJsonLocked() + "}";
}

void SetNote(std::wstring note) {
    if (note.size() > MAX_NOTE) note.resize(MAX_NOTE);
    std::lock_guard<std::mutex> lock(g_mu);
    g_note = std::move(note);
    SaveLocked();
}

bool SetDials(const std::vector<Dial>& dials, std::string& error) {
    std::vector<Dial> next;
    for (size_t i = 0; i < dials.size() && next.size() < MAX_DIALS; i++) {
        Dial d = dials[i];
        Trim(d.title);
        Trim(d.url);
        if (!Tidy(d)) { error = "URL must start with http://, https://, or file:///."; return false; }
        next.push_back(std::move(d));
    }
    std::lock_guard<std::mutex> lock(g_mu);
    g_dials = std::move(next);
    SaveLocked();
    return true;
}

void ResetDials() {
    std::lock_guard<std::mutex> lock(g_mu);
    DefaultDialsLocked();
    SaveLocked();
}

}  // namespace newtab
