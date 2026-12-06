// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Turning an extension on or off: the DevTools script that asks Chromium's hidden chrome://extensions
// page to do it, and the answer that comes back.
//
// The switch runs through Runtime.evaluate inside the hidden page, and the answer arrives as JSON text.
// The script and answer decisions and the sequencing (queue, readiness, retry budget, pending switches,
// what the list is told) live here, behind the small Host interface below, so tests/extctl_test.cpp can
// drive the whole flow with a fake host. No CEF, no Win32, no file or window code.
#pragma once
#include <cstddef>
#include <deque>
#include <string>
#include <utility>
#include <vector>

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

// What the switcher needs from the window. The window implements it with CEF (src/main.cpp); a test
// implements it with plain fakes.
class Host {
public:
    virtual ~Host() = default;
    // Makes the hidden page if it does not exist yet. False when there is no page afterwards.
    virtual bool EnsurePage() = 0;
    // The page's main frame shows chrome://extensions (it may still be about:blank right after it is made).
    virtual bool PageReady() = 0;
    // Runs `script` in the page (Runtime.evaluate, awaited, by value). Returns the message id the answer
    // will carry, or 0 when it was not sent.
    virtual int Evaluate(const std::string& script) = 0;
    // Asks the switcher to Flush() again after `ms` milliseconds.
    virtual void Retry(unsigned ms) = 0;
    // Chromium now stores `enabled` for `id`: the list page shows it from now on.
    virtual void Publish(const std::wstring& id, bool enabled) = 0;
};

// The queue of switches for the hidden page. Requests made before the page is ready wait in the queue;
// Flush() runs them when it is, asking again through Host::Retry() for up to MAX_TRIES times, and drops
// the queue when the page never gets ready or cannot be made. Each sent switch waits for its answer in
// Pending; a successful answer is published, a failed one is not (the list page keeps asking and sees
// no change). Not thread-safe: the window thread only.
class Switcher {
public:
    static constexpr unsigned RETRY_MS = 250;
    static constexpr int MAX_TRIES = 60;   // 60 x 250 ms: 15 seconds for the page to show up

    // Queues the switch of `id` to `on` and runs the queue if the page is ready.
    void Request(Host& host, const std::wstring& id, bool on);
    // Runs the queued switches once the page is ready; asks again through Host::Retry() until then.
    void Flush(Host& host);
    // A DevTools answer for message `messageId` arrived. `text` is the answer's JSON text when `success`.
    // Unknown message ids are ignored.
    void Answer(Host& host, int messageId, bool success, const std::string& text);
    // The page closed: the switches still queued for it are dropped. Answers still waiting stay.
    void Closed();

    size_t Queued() const;
    size_t Waiting() const;

private:
    std::vector<std::pair<std::wstring, bool>> queue_;   // switches waiting for the page to be ready
    int tries_ = 0;
    Pending pending_;
};

}  // namespace extctl
