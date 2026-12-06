// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the sessionfiles module (src/sessionfiles.h): where workspaces.txt and session.txt are,
// what a window reads at start-up when a file is missing, cannot be read or is not understood, when
// a save is made, and that an incognito window touches neither file. The files are kept in memory
// (sessionfiles::Storage), so the rules are checked without a disk; the last test uses a real folder
// once. The text formats themselves are in session_test.cpp.
// Run with: build.ps1 -Test
#include "sessionfiles.h"
#include "folder.h"
#include "test.h"
#include <string>
#include <vector>

namespace {

// A file in memory that counts what is done to it.
struct MemoryFile : sessionfiles::Storage {
    bool exists = false;          // false: the file is missing
    bool unreadable = false;      // true: it is there but another program holds it, so it cannot be read or replaced
    std::string text;
    int loads = 0, saves = 0, unrecognised = 0;

    files::Saved::State Load(std::string& data) override {
        loads++;
        data.clear();
        if (unreadable) return files::Saved::State::Unreadable;
        if (!exists) return files::Saved::State::Missing;
        data = text;
        return files::Saved::State::Read;
    }
    void Unrecognised() override { unrecognised++; }
    bool Save(const std::string& data) override {
        saves++;
        if (unreadable || refuse) return false;
        text = data;
        exists = true;
        return true;
    }
    bool refuse = false;          // the next writes fail, as a full disk would make them
};

session::SavedTab Tab(const wchar_t* url, const wchar_t* title, bool pinned = false, bool active = false, int workspace = 1) {
    session::SavedTab t;
    t.url = url;
    t.title = title;
    t.pinned = pinned;
    t.active = active;
    t.workspace = workspace;
    return t;
}

tabs::Workspace Ws(int id, const wchar_t* name) {
    tabs::Workspace w;
    w.id = id;
    w.name = name;
    return w;
}

session::WorkspaceList TwoWorkspaces() {
    session::WorkspaceList ws;
    ws.list = { Ws(1, L"MAIN"), Ws(2, L"TWO") };
    ws.active = 2;
    ws.next = 3;
    return ws;
}

std::vector<session::SavedTab> TwoTabs() {
    return { Tab(L"https://a.example/", L"A", true, false, 1), Tab(L"https://b.example/", L"B", false, true, 2) };
}

void ThePathsAreInTheFolder() {
    CHECK(sessionfiles::WorkspacesPath(L"C:\\data\\NeonNet") == L"C:\\data\\NeonNet\\workspaces.txt");
    CHECK(sessionfiles::SessionPath(L"C:\\data\\NeonNet") == L"C:\\data\\NeonNet\\session.txt");
}

void AMissingFileGivesNothing() {
    MemoryFile ws, sess;
    sessionfiles::Files f(ws, sess, false);
    CHECK(f.LoadWorkspaces().list.empty());
    CHECK(f.LoadSession().empty());
    CHECK(ws.loads == 1 && sess.loads == 1 && sess.unrecognised == 0);
}

void WhatIsSavedIsReadBackByAnotherWindow() {
    MemoryFile ws, sess;
    sessionfiles::Files f(ws, sess, false);
    f.SaveWorkspaces(TwoWorkspaces());
    f.SaveSession(TwoTabs());
    CHECK(ws.exists && sess.exists);

    sessionfiles::Files next(ws, sess, false);
    const session::WorkspaceList back = next.LoadWorkspaces();
    CHECK(back.list.size() == 2 && back.list[1].name == L"TWO" && back.active == 2 && back.next == 3);
    const std::vector<session::SavedTab> tabs = next.LoadSession();
    CHECK(tabs.size() == 2 && tabs[0].url == L"https://a.example/" && tabs[0].pinned);
    CHECK(tabs[1].url == L"https://b.example/" && tabs[1].active && tabs[1].workspace == 2);
    CHECK(sess.unrecognised == 0 && ws.unrecognised == 0);
}

void AFileIsWrittenOnlyWhenItsTextChanges() {
    MemoryFile ws, sess;
    sessionfiles::Files f(ws, sess, false);
    f.SaveSession(TwoTabs());
    CHECK(sess.saves == 1);
    f.SaveSession(TwoTabs());   // the same strip again
    CHECK(sess.saves == 1);
    f.SaveSession({ Tab(L"https://c.example/", L"C") });
    CHECK(sess.saves == 2);

    f.SaveWorkspaces(TwoWorkspaces());
    f.SaveWorkspaces(TwoWorkspaces());
    CHECK(ws.saves == 1);
}

void WhatTheFilesHoldAtStartIsNotWrittenAgainUnchanged() {
    // a file NeonNet wrote last time: reading it must not make the first save at start-up write it again
    MemoryFile ws, sess;
    sessionfiles::Files writer(ws, sess, false);
    writer.SaveWorkspaces(TwoWorkspaces());
    writer.SaveSession(TwoTabs());
    const int wsWrites = ws.saves, sessWrites = sess.saves;

    sessionfiles::Files f(ws, sess, false);
    CHECK(f.LoadWorkspaces().list.size() == 2);
    CHECK(f.LoadSession().size() == 2);
    f.SaveWorkspaces(TwoWorkspaces());
    f.SaveSession(TwoTabs());
    CHECK(ws.saves == wsWrites && sess.saves == sessWrites);

    f.SaveSession({ Tab(L"https://d.example/", L"D") });   // a change is written
    CHECK(sess.saves == sessWrites + 1);
}

void AFileThatCannotBeReadGivesNothingAndIsNotReplaced() {
    MemoryFile ws, sess;
    sessionfiles::Files writer(ws, sess, false);
    writer.SaveSession(TwoTabs());
    const std::string kept = sess.text;

    sess.unreadable = true;
    sessionfiles::Files f(ws, sess, false);
    CHECK(f.LoadSession().empty());
    f.SaveSession({ Tab(L"https://e.example/", L"E") });   // refused: the file stays as it was
    CHECK(sess.saves == 2 && sess.text == kept);
}

void AFailedWriteIsTriedAgainAtTheNextChange() {
    MemoryFile ws, sess;
    sessionfiles::Files f(ws, sess, false);
    sess.refuse = true;
    f.SaveSession(TwoTabs());
    CHECK(sess.saves == 1 && !sess.exists);
    sess.refuse = false;
    f.SaveSession(TwoTabs());   // not remembered as saved, so it is written now
    CHECK(sess.saves == 2 && sess.text == session::SessionText(TwoTabs()));
}

void WhatIsNotUnderstoodIsReportedBeforeItIsReplaced() {
    // the third tab line is cut off: that line is dropped and the file is not understood
    MemoryFile ws, sess;
    sess.exists = true;
    sess.text = "NEONNET-SESSION 1\n-\tA\thttps://a.example/\nP\tcut\n";
    sessionfiles::Files f(ws, sess, false);
    const std::vector<session::SavedTab> tabs = f.LoadSession();
    CHECK(tabs.size() == 1 && tabs[0].url == L"https://a.example/");
    CHECK(sess.unrecognised == 1);
}

void AnIncognitoWindowTouchesNoFile() {
    MemoryFile ws, sess;
    sessionfiles::Files normal(ws, sess, false);
    normal.SaveWorkspaces(TwoWorkspaces());
    normal.SaveSession(TwoTabs());
    const std::string wsKept = ws.text, sessKept = sess.text;
    const int wsLoads = ws.loads, sessLoads = sess.loads, wsSaves = ws.saves, sessSaves = sess.saves;

    sessionfiles::Files f(ws, sess, true);
    CHECK(f.LoadWorkspaces().list.empty());
    CHECK(f.LoadSession().empty());
    f.SaveWorkspaces({ { Ws(1, L"MAIN") }, 1, 2 });
    f.SaveSession({ Tab(L"https://f.example/", L"F") });
    CHECK(ws.loads == wsLoads && sess.loads == sessLoads);
    CHECK(ws.saves == wsSaves && sess.saves == sessSaves);
    CHECK(ws.text == wsKept && sess.text == sessKept);
    CHECK(sess.unrecognised == 0);
}

void TheFolderHoldsBothFiles() {
    const Folder folder;
    sessionfiles::Files f(folder.path, false);
    f.SaveWorkspaces(TwoWorkspaces());
    f.SaveSession(TwoTabs());
    CHECK(Content(folder.File(L"workspaces.txt")) == session::WorkspacesText(TwoWorkspaces()));
    CHECK(Content(folder.File(L"session.txt")) == session::SessionText(TwoTabs()));

    sessionfiles::Files again(folder.path, false);
    CHECK(again.LoadSession().size() == 2 && again.LoadWorkspaces().active == 2);

    sessionfiles::Files incognito(folder.path, true);   // reads nothing, writes nothing
    CHECK(incognito.LoadSession().empty());
    incognito.SaveSession({ Tab(L"https://g.example/", L"G") });
    CHECK(Content(folder.File(L"session.txt")) == session::SessionText(TwoTabs()));
}

}  // namespace

void SessionFilesTests() {
    ThePathsAreInTheFolder();
    AMissingFileGivesNothing();
    WhatIsSavedIsReadBackByAnotherWindow();
    AFileIsWrittenOnlyWhenItsTextChanges();
    WhatTheFilesHoldAtStartIsNotWrittenAgainUnchanged();
    AFileThatCannotBeReadGivesNothingAndIsNotReplaced();
    AFailedWriteIsTriedAgainAtTheNextChange();
    WhatIsNotUnderstoodIsReportedBeforeItIsReplaced();
    AnIncognitoWindowTouchesNoFile();
    TheFolderHoldsBothFiles();
}
