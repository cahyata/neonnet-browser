// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extctl module (src/extctl.h): extension id validation, the DevTools script that turns
// an extension on or off, the answer it comes back with, the switches still waiting, and the whole
// flow of Switcher (queue, readiness, retries, answers, what is published) driven through a fake Host.
// Run with: build.ps1 -Test

#include "extctl.h"
#include "test.h"
#include <string>
#include <utility>
#include <vector>

namespace {

const wchar_t* const GOOD_ID = L"abcdefghijklmnopabcdefghijklmnop";
const wchar_t* const OTHER_ID = L"ponmlkjihgfedcbaponmlkjihgfedcba";

// A page the test controls: whether it can be made, whether it is ready, and what it records.
struct FakeHost : extctl::Host {
    bool canMake = true;
    bool made = false;
    bool ready = false;
    bool sends = true;             // false: Runtime.evaluate is not sent (no message id)
    int nextId = 100;
    std::vector<std::string> scripts;
    int retries = 0;
    unsigned lastRetryMs = 0;
    std::vector<std::pair<std::wstring, bool>> published;

    bool EnsurePage() override {
        if (!made && canMake) made = true;
        return made;
    }
    bool PageReady() override { return made && ready; }
    int Evaluate(const std::string& script) override {
        scripts.push_back(script);
        return sends ? nextId++ : 0;
    }
    void Retry(unsigned ms) override {
        retries++;
        lastRetryMs = ms;
    }
    void Publish(const std::wstring& id, bool enabled) override { published.emplace_back(id, enabled); }
};

const char* const ANSWER_ON = R"JSON({"result":{"type":"string","value":"{\"ok\":true,\"enabled\":true}"}})JSON";
const char* const ANSWER_OFF = R"JSON({"result":{"type":"string","value":"{\"ok\":true,\"enabled\":false}"}})JSON";
const char* const ANSWER_FAILED = R"JSON({"result":{"type":"string","value":"{\"ok\":false,\"error\":\"not found\"}"}})JSON";

void ValidIdRules() {
    CHECK(extctl::ValidId(GOOD_ID));

    CHECK(!extctl::ValidId(L""));
    CHECK(!extctl::ValidId(L"abcdefghijklmnop"));                          // too short
    CHECK(!extctl::ValidId(L"abcdefghijklmnopabcdefghijklmnopq"));         // too long
    CHECK(!extctl::ValidId(L"ABCDEFGHIJKLMNOPabcdefghijklmnop"));          // uppercase
    CHECK(!extctl::ValidId(L"qbcdefghijklmnopabcdefghijklmnop"));          // q is past p
    CHECK(!extctl::ValidId(L"abcdefghijklmnopabcdefghijklmno "));          // a space
}

void ScriptBuildsAnExpression() {
    const std::string on = extctl::SetEnabledScript(GOOD_ID, true);
    const std::string off = extctl::SetEnabledScript(GOOD_ID, false);

    CHECK(on.find("abcdefghijklmnopabcdefghijklmnop") != std::string::npos);
    CHECK(on.find("setEnabled") != std::string::npos);
    CHECK(on.find("chrome.management") != std::string::npos);
    CHECK(on.find("JSON.stringify") != std::string::npos);
    CHECK(on.find("true") != std::string::npos);
    CHECK(off.find("false") != std::string::npos);
    CHECK(on.find("</script") == std::string::npos && on.find('<') == std::string::npos);

    CHECK(extctl::SetEnabledScript(L"not-an-id", true).empty());
    CHECK(extctl::SetEnabledScript(L"", true).empty());
}

void ParseOutcomeSuccess() {
    extctl::Outcome o = extctl::ParseOutcome(
        R"JSON({"result":{"type":"string","value":"{\"ok\":true,\"enabled\":true}"}})JSON");
    CHECK(o.ok && o.enabled && o.error.empty());

    o = extctl::ParseOutcome(
        R"JSON({"result":{"type":"string","value":"{\"ok\":true,\"enabled\":false}"}})JSON");
    CHECK(o.ok && !o.enabled && o.error.empty());
}

void ParseOutcomeRejections() {
    // The script threw before it could answer.
    extctl::Outcome o = extctl::ParseOutcome(
        R"JSON({"result":{"type":"string","value":"x"},"exceptionDetails":{"text":"Uncaught"}})JSON");
    CHECK(!o.ok && !o.enabled && o.error == "script failed");

    // The inner answer says why it failed.
    o = extctl::ParseOutcome(
        R"JSON({"result":{"type":"string","value":"{\"ok\":false,\"error\":\"not found\"}"}})JSON");
    CHECK(!o.ok && !o.enabled && o.error == "not found");

    o = extctl::ParseOutcome(
        R"JSON({"result":{"type":"string","value":"{\"ok\":false,\"error\":\"Cannot read property\"}"}})JSON");
    CHECK(!o.ok && o.error == "Cannot read property");
}

void ParseOutcomeJunk() {
    extctl::Outcome o = extctl::ParseOutcome("");
    CHECK(!o.ok && o.error == "no answer");

    o = extctl::ParseOutcome("not json");
    CHECK(!o.ok && o.error == "bad answer");

    o = extctl::ParseOutcome(R"JSON({"result":{"type":"string","value":"{\"ok\":tru)JSON");
    CHECK(!o.ok && o.error == "bad answer");

    o = extctl::ParseOutcome(R"JSON({"result":{"type":"string","value":5}})JSON");
    CHECK(!o.ok && o.error == "bad answer");

    o = extctl::ParseOutcome(R"JSON({"result":{"type":"string","value":"[]"}})JSON");
    CHECK(!o.ok && o.error == "bad answer");

    o = extctl::ParseOutcome(R"JSON({"result":{"type":"string","value":"{\"ok\":true}"}})JSON");
    CHECK(!o.ok && o.error == "bad answer");   // enabled is required

    o = extctl::ParseOutcome(R"JSON({"result":{}})JSON");
    CHECK(!o.ok && o.error == "no answer");
}

void ParseOutcomeCapsLongText() {
    const std::string junk(10000, 'x');
    extctl::Outcome o = extctl::ParseOutcome(junk);
    CHECK(!o.ok && !o.error.empty() && o.error.size() <= 120);

    const std::string answer = "{\"result\":{\"type\":\"string\",\"value\":\"{\\\"ok\\\":false,"
                               "\\\"error\\\":\\\"" + std::string(5000, 'e') + "\\\"}\"}}";
    o = extctl::ParseOutcome(answer);
    CHECK(!o.ok && o.error.size() == 120);
}

void PendingKeepsWhatsWaiting() {
    extctl::Pending p;
    std::wstring id;
    bool want = false;

    CHECK(p.Size() == 0);
    p.Add(7, GOOD_ID, true);
    CHECK(p.Size() == 1);
    CHECK(p.Take(7, id, want));
    CHECK(id == GOOD_ID && want);
    CHECK(p.Size() == 0);

    CHECK(!p.Take(7, id, want));    // already taken
    CHECK(!p.Take(99, id, want));   // never seen

    p.Add(8, GOOD_ID, false);
    CHECK(p.Take(8, id, want) && id == GOOD_ID && !want);
}

void PendingCapDropsTheOldest() {
    extctl::Pending p;
    for (int i = 0; i < 20; i++) p.Add(i, GOOD_ID, i % 2 == 0);
    CHECK(p.Size() == 16);

    std::wstring id;
    bool want = true;
    CHECK(!p.Take(0, id, want));   // the four oldest are gone
    CHECK(!p.Take(3, id, want));
    CHECK(p.Take(4, id, want) && id == GOOD_ID && want);
    CHECK(p.Take(19, id, want) && !want);
    CHECK(p.Size() == 14);
}

void SwitchWhenReadySendsAndWaits() {
    FakeHost h;
    h.made = h.ready = true;
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    CHECK(h.scripts.size() == 1);
    CHECK(h.scripts[0].find("abcdefghijklmnopabcdefghijklmnop") != std::string::npos);
    CHECK(h.scripts[0].find("setEnabled") != std::string::npos);
    CHECK(s.Queued() == 0);
    CHECK(s.Waiting() == 1);
    CHECK(h.retries == 0 && h.published.empty());
}

void AnswerPublishesOnlyASuccess() {
    FakeHost h;
    h.made = h.ready = true;
    extctl::Switcher s;

    s.Request(h, GOOD_ID, true);              // message 100
    s.Answer(h, 100, true, ANSWER_OFF);
    CHECK(h.published.size() == 1 && h.published[0].first == GOOD_ID && !h.published[0].second);
    CHECK(s.Waiting() == 0);

    s.Request(h, GOOD_ID, true);              // message 101: the page says it is not listed
    s.Answer(h, 101, true, ANSWER_FAILED);
    CHECK(h.published.size() == 1);
    CHECK(s.Waiting() == 0);

    s.Request(h, GOOD_ID, true);              // message 102: the DevTools call itself failed
    s.Answer(h, 102, false, "");
    CHECK(h.published.size() == 1);
    CHECK(s.Waiting() == 0);

    s.Answer(h, 102, true, ANSWER_ON);        // already answered: ignored
    s.Answer(h, 999, true, ANSWER_ON);        // never sent: ignored
    CHECK(h.published.size() == 1);

    s.Request(h, OTHER_ID, false);            // message 103
    s.Answer(h, 103, true, ANSWER_ON);
    CHECK(h.published.size() == 2 && h.published[1].first == OTHER_ID && h.published[1].second);
}

void SwitchWaitsForThePage() {
    FakeHost h;                               // no page yet: the switch makes it, and it is still about:blank
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    CHECK(h.made);
    CHECK(h.scripts.empty());
    CHECK(s.Queued() == 1);
    CHECK(h.retries == 1 && h.lastRetryMs == extctl::Switcher::RETRY_MS);

    s.Flush(h);                               // still not ready: asks again
    CHECK(h.scripts.empty() && s.Queued() == 1 && h.retries == 2);

    h.ready = true;
    s.Flush(h);
    CHECK(h.scripts.size() == 1 && s.Queued() == 0 && s.Waiting() == 1);
    CHECK(h.retries == 2);

    s.Flush(h);                               // nothing queued: no retry is asked for
    CHECK(h.retries == 2);
}

void SwitchesRunInTheOrderAsked() {
    FakeHost h;                               // queued while the page is not ready
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    s.Request(h, OTHER_ID, false);
    CHECK(s.Queued() == 2);

    h.made = h.ready = true;
    s.Flush(h);
    CHECK(h.scripts.size() == 2);
    CHECK(h.scripts[0].find("abcdefghijklmnopabcdefghijklmnop") != std::string::npos);
    CHECK(h.scripts[1].find("ponmlkjihgfedcbaponmlkjihgfedcba") != std::string::npos);
    CHECK(s.Waiting() == 2);

    s.Answer(h, 101, true, ANSWER_OFF);       // answers may come back in any order
    s.Answer(h, 100, true, ANSWER_ON);
    CHECK(h.published.size() == 2);
    CHECK(h.published[0].first == OTHER_ID && !h.published[0].second);
    CHECK(h.published[1].first == GOOD_ID && h.published[1].second);
}

void GivesUpAfterTheRetryBudget() {
    FakeHost h;
    h.made = true;                            // made, and never shows the extensions page
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);              // check 1
    for (int i = 0; i < extctl::Switcher::MAX_TRIES; i++) s.Flush(h);   // checks 2 to 61
    CHECK(h.retries == extctl::Switcher::MAX_TRIES);   // checks 1 to 60 asked again; check 61 dropped
    CHECK(s.Queued() == 0);
    CHECK(h.scripts.empty() && s.Waiting() == 0);

    h.ready = true;                           // the budget starts again for the next switch
    s.Request(h, OTHER_ID, false);
    CHECK(h.scripts.size() == 1 && s.Waiting() == 1);
}

void NoPageMeansNothingQueued() {
    FakeHost h;
    h.canMake = false;
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    CHECK(s.Queued() == 0 && h.scripts.empty() && h.retries == 0 && s.Waiting() == 0);
}

void ClosingDropsTheQueue() {
    FakeHost h;                               // not ready
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    CHECK(s.Queued() == 1);
    s.Closed();
    CHECK(s.Queued() == 0);

    h.made = h.ready = true;
    s.Flush(h);
    CHECK(h.scripts.empty());
}

void UnsentAndInvalidSwitchesWaitForNothing() {
    FakeHost h;
    h.made = h.ready = true;
    h.sends = false;                          // Runtime.evaluate not sent
    extctl::Switcher s;
    s.Request(h, GOOD_ID, true);
    CHECK(h.scripts.size() == 1 && s.Queued() == 0 && s.Waiting() == 0);

    s.Request(h, L"not-an-id", true);         // no script for a bad id: nothing is sent or waited for
    CHECK(h.scripts.size() == 1 && s.Waiting() == 0 && s.Queued() == 0);
    CHECK(h.published.empty());
}

}  // namespace

void ExtctlTests() {
    ValidIdRules();
    ScriptBuildsAnExpression();
    ParseOutcomeSuccess();
    ParseOutcomeRejections();
    ParseOutcomeJunk();
    ParseOutcomeCapsLongText();
    PendingKeepsWhatsWaiting();
    PendingCapDropsTheOldest();
    SwitchWhenReadySendsAndWaits();
    AnswerPublishesOnlyASuccess();
    SwitchWaitsForThePage();
    SwitchesRunInTheOrderAsked();
    GivesUpAfterTheRetryBudget();
    NoPageMeansNothingQueued();
    ClosingDropsTheQueue();
    UnsentAndInvalidSwitchesWaitForNothing();
}
