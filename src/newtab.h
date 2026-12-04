// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// What the new tab page keeps in newtab.dat: the quick note and the speed dial links.
//
// Everything is safe on any thread, except Load(), which comes before anything else.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace newtab {

struct Dial { std::wstring title, url; };

// A JSON object with a note, links or both, as newtab.dat holds it and as the new tab page sends it.
struct Document {
    bool hasNote = false;      // there is a "note"
    bool hasDials = false;     // there is a "dials" list
    std::wstring note;         // empty when "note" is not text
    std::vector<Dial> dials;   // the entries of the list that are objects
    bool complete = true;      // false: the object says more than the above
};
// Reads one; false when the text is not a JSON object. The caller brings it, so that Load() can be
// tested with a document handed over ready made; the app passes Decode() below.
using Reader = std::function<bool(const std::string& json, Document&)>;

// Reads <folder>\newtab.dat. An incognito window changes the note and links without saving them.
void Load(const std::wstring& folder, const Reader& decode, bool incognito);

// The decoder for newtab.dat and for what the page sends: a JSON object with "note", "dials" or
// both. False when the text is not an object.
bool Decode(const std::string& json, Document& doc);
// The page's payload for one of them: {"note":"..."} or {"dials":[...]}. False when the text is
// not a JSON object with that key, or when a link cannot be kept.
bool SaveNoteFromJson(const std::string& body);
bool SaveDialsFromJson(const std::string& body, std::string& error);

// For the new tab page: {"incognito":false,"note":"...","dials":[{"title":"...","url":"..."}]}
std::string Json();

void SetNote(std::wstring note);   // kept up to 65536 characters
// The links the page wants, at most 18. False, with the reason in `error`, when one of them is
// no web or file address: nothing changes then.
bool SetDials(const std::vector<Dial>& dials, std::string& error);
void ResetDials();   // the links a new profile has

}  // namespace newtab
