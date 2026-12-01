// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the updstate module through its interface: the update state machine and the 24-hour
// check gate, with no network, threads or window.
// Run with: build.ps1 -Test
#include "updstate.h"
#include "test.h"

using updstate::Effects;
using updstate::Machine;
using updstate::MenuItem;
using updstate::Notice;
using updstate::Result;
using updstate::State;

namespace {

const wchar_t* const INSTALLER = L"C:\\Updates\\NeonNet-Setup-2.0.0.exe";
const wchar_t* const PAGE = L"https://github.com/example/neonnet/releases/tag/v2.0.0";

// The copy that runs now is 1.11.2.
Machine Fresh() { return Machine(L"1.11.2"); }

// Nothing to publish, nothing to show and nothing to start.
bool Quiet(const Effects& e) { return !e.publish && e.notice == Notice::Keep && !e.startWorker && e.text.empty(); }

// main.cpp starts the worker thread when StartCheck() says so.
void BeginCheck(Machine& m, bool manual) {
    const Effects e = m.StartCheck(manual, false, false);
    CHECK(e.startWorker);
    CHECK(m.state() == State::Checking);
}

// A machine whose update is ready to install.
Machine ReadyMachine() {
    Machine m = Fresh();
    BeginCheck(m, false);
    CHECK(m.OnReady(L"2.0.0", INSTALLER).publish);
    return m;
}

void StartsAnAutomaticCheckSilently() {
    Machine m = Fresh();
    const Effects e = m.StartCheck(false, false, false);
    CHECK(e.startWorker);
    CHECK(e.publish);
    CHECK(e.notice == Notice::Keep);
    CHECK(m.state() == State::Checking);
    CHECK(m.Snap().state == State::Checking);
    CHECK(m.Snap().result == Result::None);
    CHECK(m.Snap().error.empty());
}

void ManualCheckSaysItIsChecking() {
    Machine m = Fresh();
    const Effects e = m.StartCheck(true, false, false);
    CHECK(e.startWorker);
    CHECK(e.notice == Notice::Checking);
    CHECK(e.text == L"CHECKING FOR UPDATES...");
}

void NothingStartsWhileClosingOrInIncognito() {
    Machine m = Fresh();
    CHECK(!m.CanStartCheck(true, false));
    CHECK(!m.CanStartCheck(false, true));
    CHECK(Quiet(m.StartCheck(true, true, false)));   // closing: not even the manual notice
    CHECK(Quiet(m.StartCheck(true, false, true)));   // incognito window: no updates at all
    CHECK(m.state() == State::Idle);
}

void OneCheckAtATime() {
    Machine m = Fresh();
    BeginCheck(m, false);
    CHECK(!m.CanStartCheck(false, false));
    CHECK(Quiet(m.StartCheck(true, false, false)));   // asked again while checking: nothing changes
    CHECK(m.state() == State::Checking);
    CHECK(m.OnProgress(40, L"2.0.0").publish);
    CHECK(Quiet(m.StartCheck(true, false, false)));   // and while downloading
    CHECK(m.state() == State::Downloading);
}

void AReadyUpdateIsNotCheckedAgain() {
    Machine m = ReadyMachine();
    CHECK(!m.CanStartCheck(false, false));
    CHECK(Quiet(m.StartCheck(false, false, false)));
    const Effects asked = m.StartCheck(true, false, false);   // a manual request is told why nothing starts
    CHECK(!asked.startWorker);
    CHECK(!asked.publish);
    CHECK(asked.notice == Notice::Show);
    CHECK(asked.text == L"UPDATE v2.0.0 IS READY - USE THE MENU TO RESTART");
    CHECK(m.state() == State::Ready);
}

void AnAvailableUpdateCanBeCheckedAgain() {
    Machine m = Fresh();
    BeginCheck(m, false);
    CHECK(m.OnAvailable(L"2.0.0", PAGE).publish);
    CHECK(m.CanStartCheck(false, false));
    BeginCheck(m, false);
    CHECK(m.version() == L"2.0.0");   // kept while the new check runs
    CHECK(m.page() == PAGE);
    CHECK(m.Snap().result == Result::None);
}

void ProgressIsShownAsItGoes() {
    Machine m = Fresh();
    BeginCheck(m, false);
    const Effects first = m.OnProgress(42, L"2.0.0");
    CHECK(first.publish);
    CHECK(first.notice == Notice::Keep);
    CHECK(m.state() == State::Downloading);
    CHECK(m.Snap().percent == 42);
    CHECK(m.Snap().version == L"2.0.0");
    CHECK(m.StatusText() == L"DOWNLOADING UPDATE v2.0.0  42%");
    CHECK(m.OnProgress(100, L"2.0.0").publish);
    CHECK(m.StatusText() == L"DOWNLOADING UPDATE v2.0.0  100%");
}

void ReadyComesFromADownloadOrAtOnce() {
    // The installer was downloaded by an earlier check: no download happens.
    Machine atOnce = Fresh();
    BeginCheck(atOnce, true);
    Effects e = atOnce.OnReady(L"2.0.0", INSTALLER);
    CHECK(e.publish);
    CHECK(e.notice == Notice::Clear);   // the "CHECKING FOR UPDATES..." notice goes
    CHECK(atOnce.state() == State::Ready);

    Machine after = Fresh();
    BeginCheck(after, false);
    CHECK(after.OnProgress(100, L"2.0.0").publish);
    e = after.OnReady(L"2.0.0", INSTALLER);
    CHECK(e.publish);
    CHECK(e.notice == Notice::Clear);
    CHECK(after.path() == INSTALLER);
    CHECK(after.Snap().state == State::Ready);
    CHECK(after.Snap().result == Result::None);
    CHECK(after.StatusText() == L"UPDATE v2.0.0 READY - INSTALLS WHEN NEONNET CLOSES");
    const MenuItem item = after.MenuOffer(false);
    CHECK(item.kind == MenuItem::Kind::Restart);
    CHECK(item.label == L"Restart to update to v2.0.0");
    CHECK(after.MenuOffer(true).kind == MenuItem::Kind::None);   // no update items in incognito
}

void AvailableIsOfferedForDownload() {
    Machine m = Fresh();
    BeginCheck(m, false);
    const Effects e = m.OnAvailable(L"2.0.0", PAGE);
    CHECK(e.publish);
    CHECK(e.notice == Notice::Clear);
    CHECK(m.state() == State::Available);
    CHECK(m.StatusText() == L"NEONNET v2.0.0 IS AVAILABLE - SEE THE MENU");
    const MenuItem item = m.MenuOffer(false);
    CHECK(item.kind == MenuItem::Kind::Download);
    CHECK(item.label == L"Download v2.0.0");
    CHECK(m.page() == PAGE);
    CHECK(m.MenuOffer(true).kind == MenuItem::Kind::None);
}

void UpToDateEndsTheCheck() {
    Machine manual = Fresh();
    BeginCheck(manual, true);
    const Effects e = manual.OnUpToDate();
    CHECK(e.publish);
    CHECK(e.notice == Notice::Show);
    CHECK(e.text == L"NEONNET 1.11.2 IS UP TO DATE");
    CHECK(manual.state() == State::Idle);
    CHECK(manual.Snap().result == Result::UpToDate);
    CHECK(manual.Snap().error.empty());

    Machine automatic = Fresh();
    BeginCheck(automatic, false);
    const Effects quiet = automatic.OnUpToDate();
    CHECK(quiet.publish);
    CHECK(quiet.notice == Notice::Keep);   // an automatic check that finds nothing says nothing
    CHECK(automatic.state() == State::Idle);
    CHECK(automatic.Snap().result == Result::UpToDate);
}

void FailureIsRecordedAndSaidWhenAskedFor() {
    Machine automatic = Fresh();
    BeginCheck(automatic, false);
    const Effects quiet = automatic.OnFailed(L"no connection");
    CHECK(quiet.publish);
    CHECK(quiet.notice == Notice::Keep);
    CHECK(automatic.state() == State::Idle);
    CHECK(automatic.Snap().result == Result::Failed);
    CHECK(automatic.Snap().error == L"no connection");

    Machine manual = Fresh();
    BeginCheck(manual, true);
    const Effects e = manual.OnFailed(L"no connection");
    CHECK(e.publish);
    CHECK(e.notice == Notice::Show);
    CHECK(e.text == L"UPDATE CHECK FAILED: NO CONNECTION");
    CHECK(manual.Snap().error == L"no connection");
}

void AThreadThatCannotStartIsAFailure() {
    Machine manual = Fresh();
    BeginCheck(manual, true);
    const Effects e = manual.StartFailed(L"Could not start update check.");
    CHECK(e.publish);
    CHECK(!e.startWorker);
    CHECK(e.notice == Notice::Show);   // replaces "CHECKING FOR UPDATES..."
    CHECK(e.text == L"UPDATE CHECK FAILED: COULD NOT START UPDATE CHECK.");
    CHECK(manual.state() == State::Idle);
    CHECK(manual.Snap().result == Result::Failed);
    CHECK(manual.Snap().error == L"Could not start update check.");

    Machine automatic = Fresh();
    BeginCheck(automatic, false);
    const Effects quiet = automatic.StartFailed(L"Could not start update check.");
    CHECK(quiet.publish);
    CHECK(quiet.notice == Notice::Keep);
}

void ANewCheckForgetsTheLastResult() {
    Machine m = Fresh();
    BeginCheck(m, false);
    CHECK(m.OnFailed(L"no connection").publish);
    BeginCheck(m, false);
    CHECK(m.Snap().result == Result::None);
    CHECK(m.Snap().error.empty());
}

void StatusTextAndMenuOnlyForAnUpdate() {
    Machine m = Fresh();
    CHECK(m.StatusText().empty());
    CHECK(m.MenuOffer(false).kind == MenuItem::Kind::None);
    BeginCheck(m, true);
    CHECK(m.StatusText().empty());   // a check is shown by the notice, not here
    CHECK(m.MenuOffer(false).kind == MenuItem::Kind::None);
    CHECK(m.OnFailed(L"no connection").publish);
    CHECK(m.StatusText().empty());
}

void SettingsPageNames() {
    CHECK(std::string(updstate::StateName(State::Idle)) == "idle");
    CHECK(std::string(updstate::StateName(State::Checking)) == "checking");
    CHECK(std::string(updstate::StateName(State::Downloading)) == "downloading");
    CHECK(std::string(updstate::StateName(State::Ready)) == "ready");
    CHECK(std::string(updstate::StateName(State::Available)) == "available");
    CHECK(std::wstring(updstate::ResultName(Result::None)).empty());
    CHECK(std::wstring(updstate::ResultName(Result::UpToDate)) == L"uptodate");
    CHECK(std::wstring(updstate::ResultName(Result::Failed)) == L"failed");
}

void TheAutomaticCheckWaitsADay() {
    const unsigned long long hour = 60ull * 60 * 1000;
    const unsigned long long now = 100 * updstate::CHECK_INTERVAL_MS;   // any time will do
    CHECK(updstate::CHECK_INTERVAL_MS == 24 * hour);
    CHECK(!updstate::AutoCheckDue(false, true, now, 0));                    // not the installed copy
    CHECK(!updstate::AutoCheckDue(true, false, now, 0));                    // automatic updates are off
    CHECK(updstate::AutoCheckDue(true, true, now, 0));                      // never checked
    CHECK(!updstate::AutoCheckDue(true, true, now, now - hour));            // checked an hour ago
    CHECK(!updstate::AutoCheckDue(true, true, now, now - updstate::CHECK_INTERVAL_MS + 1));
    CHECK(updstate::AutoCheckDue(true, true, now, now - updstate::CHECK_INTERVAL_MS));
    CHECK(updstate::AutoCheckDue(true, true, now, now - 3 * updstate::CHECK_INTERVAL_MS));
    CHECK(updstate::AutoCheckDue(true, true, now, now + updstate::CHECK_INTERVAL_MS));   // clock set back
}

}  // namespace

void UpdStateTests() {
    StartsAnAutomaticCheckSilently();
    ManualCheckSaysItIsChecking();
    NothingStartsWhileClosingOrInIncognito();
    OneCheckAtATime();
    AReadyUpdateIsNotCheckedAgain();
    AnAvailableUpdateCanBeCheckedAgain();
    ProgressIsShownAsItGoes();
    ReadyComesFromADownloadOrAtOnce();
    AvailableIsOfferedForDownload();
    UpToDateEndsTheCheck();
    FailureIsRecordedAndSaidWhenAskedFor();
    AThreadThatCannotStartIsAFailure();
    ANewCheckForgetsTheLastResult();
    StatusTextAndMenuOnlyForAnUpdate();
    SettingsPageNames();
    TheAutomaticCheckWaitsADay();
}
