// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Turning an extension on or off: the DevTools script that asks Chromium's hidden chrome://extensions
// page to do it, and the answer that comes back.
//
// The switch runs through Runtime.evaluate inside the hidden page (see src/extctl.cpp), and the answer
// arrives as JSON text. All script-text and answer decisions live here so tests/extctl_test.cpp can
// check them without a browser. No CEF, no Win32, no file or window code.
#pragma once
#include <cstddef>
#include <deque>
#include <string>

namespace extctl {

// True only for exactly 32 characters, each a to p (lowercase). No other id ever reaches a script.
bool ValidId(const std::wstring& id);

// The script that sets extension `id` to `on` and resolves to a JSON string:
//   {"ok":true,"enabled":<bool>}      the extension is now in that state
//   {"ok":false,"error":"not found"}  Chromium no longer lists it
//   {"ok":false,"error":"<message>"}  the call threw
// UTF-8 text, or "" when ValidId(id) is false.
std::string SetEnabledScript(const std::wstring& id, bool on);

// What the DevTools answer said. `error` is empty when ok, otherwise a short explanation.
struct Outcome {
    bool ok = false;
    bool enabled = false;
    std::string error;
};

// Reads the Runtime.evaluate answer ({"result":{"type":"string","value":"..."}} or with
// "exceptionDetails") and the JSON string inside it. Never crashes: empty text, junk, truncated JSON,
// wrong types and very long text all give ok = false with an error of at most 120 characters.
Outcome ParseOutcome(const std::string& devtoolsResult);

// What is still waiting for a DevTools answer, by the message id ExecuteDevToolsMethod returned.
// Not thread-safe: the window thread only.
class Pending {
public:
    // Remembers the switch asked for `extId`. At 16 waiting entries the oldest one is dropped.
    void Add(int messageId, const std::wstring& extId, bool wantEnabled);
    // Removes and returns the entry for `messageId`; false (and nothing changed) when it is not known.
    bool Take(int messageId, std::wstring& extId, bool& wantEnabled);
    size_t Size() const;

private:
    struct Item {
        int messageId = 0;
        std::wstring extId;
        bool wantEnabled = false;
    };
    std::deque<Item> items_;
};

}  // namespace extctl
