// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests for the extctl module (src/extctl.h): extension id validation, the DevTools script that turns
// an extension on or off, the answer it comes back with, and the switches still waiting. Run with:
// build.ps1 -Test

#include "extctl.h"
#include "test.h"
#include <string>

namespace {

const wchar_t* const GOOD_ID = L"abcdefghijklmnopabcdefghijklmnop";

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
}
