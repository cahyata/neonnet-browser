// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the session module through its interface: the bytes of workspaces.txt and session.txt
// as they are written, what is read back from damaged, truncated and over-limit text, and which
// tabs come back at start-up. The expected values are what NeonNet did before this module existed,
// so a change of a value here is a change of what the files mean.
// Run with: build.ps1 -Test
#include "session.h"
#include "test.h"
#include <windows.h>
#include <string>
#include <vector>

namespace {

using session::SavedTab;
using session::WorkspaceList;

const wchar_t NEWTAB[] = L"https://neonnet.ui/newtab.html";

std::string U8(std::wstring_view w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::string Escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c == '\r') o += "\\r";
        else if ((unsigned char)c < 0x20) { char b[8]; sprintf_s(b, "\\x%02x", (unsigned char)c); o += b; }
        else o += c;
    }
    return o;
}

void Same(const std::string& got, const std::string& want, int line) {
    checks++;
    if (got == want) return;
    failed++;
    printf("FAIL session_test.cpp:%d\n  want: %s\n  got:  %s\n", line, Escape(want).c_str(), Escape(got).c_str());
}
#define SAME(got, want) Same((got), (want), __LINE__)

tabs::Workspace Ws(int id, const wchar_t* icon, const wchar_t* color, const wchar_t* name) {
    tabs::Workspace w;
    w.id = id;
    w.icon = icon;
    w.color = color;
    w.name = name;
    return w;
}

SavedTab Tab(const wchar_t* url, const wchar_t* title = L"", bool pinned = false, bool active = false, int ws = 1) {
    SavedTab t;
    t.url = url;
    t.title = title;
    t.pinned = pinned;
    t.active = active;
    t.workspace = ws;
    return t;
}

WorkspaceList Ws(std::vector<tabs::Workspace> list, int active, int next) {
    WorkspaceList w;
    w.list = std::move(list);
    w.active = active;
    w.next = next;
    return w;
}

// The workspaces as the test shows them: "h1 u1 a2 n3 list: [1|◆|#00e5ff|MAIN] ...".
std::string ShowWs(const session::WorkspacesRead& r) {
    std::string s = std::string("h") + (r.header ? "1" : "0") + " u" + (r.understood ? "1" : "0") +
                    " a" + std::to_string(r.ws.active) + " n" + std::to_string(r.ws.next) + " list:";
    for (const auto& w : r.ws.list)
        s += " [" + std::to_string(w.id) + "|" + U8(w.icon) + "|" + U8(w.color) + "|" + U8(w.name) + "]";
    return s;
}

std::string ShowTab(const SavedTab& t, bool withActive) {
    std::string flags;
    if (t.pinned) flags += 'P';
    if (withActive && t.active) flags += 'A';
    if (flags.empty()) flags = "-";
    return "{" + flags + "|" + std::to_string(t.workspace) + "|" + U8(t.title) + "|" + U8(t.url) + "}";
}

// The session as the test shows it: "h1 u1 tabs: {A|1|Example|https://example.com/}".
std::string ShowSess(const session::SessionRead& r) {
    std::string s = std::string("h") + (r.header ? "1" : "0") + " u" + (r.understood ? "1" : "0") + " tabs:";
    for (const auto& t : r.tabs) s += " " + ShowTab(t, true);
    return s;
}

// The start plan: "open=1 active=-1 restore: {-|1|a|https://a/}".
std::string ShowPlan(const session::StartPlan& p) {
    std::string s = std::string("open=") + (p.openNew ? "1" : "0") + " active=" + std::to_string(p.active) + " restore:";
    for (const auto& t : p.restore) s += " " + ShowTab(t, false);
    return s;
}

// ---- workspaces.txt: what is written

void WorkspacesWritten() {
    // the default workspace of a new profile
    SAME(session::WorkspacesText(Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN") }, 1, 2)),
         "NEONNET-WORKSPACES 1\n1\t2\n1\t◆\t#00e5ff\tMAIN\n");

    // two workspaces, the second active; the next id is above both
    SAME(session::WorkspacesText(Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"✦", L"#ff2e97", L"Kerja") }, 2, 3)),
         "NEONNET-WORKSPACES 1\n2\t3\n1\t◆\t#00e5ff\tMAIN\n2\t✦\t#ff2e97\tKerja\n");

    // a name with an emoji (two UTF-16 units) is written as UTF-8
    SAME(session::WorkspacesText(Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"◆", L"#00e5ff", L"🎉 Fun") }, 1, 3)),
         "NEONNET-WORKSPACES 1\n1\t3\n1\t◆\t#00e5ff\tMAIN\n2\t◆\t#00e5ff\t🎉 Fun\n");

    // the writer keeps what it is given: no cleaning, no checks (the strip has cleaned them already)
    SAME(session::WorkspacesText(Ws({ Ws(1, L"◆", L"red", L"  Pad  ") }, 1, 2)),
         "NEONNET-WORKSPACES 1\n1\t2\n1\t◆\tred\t  Pad  \n");
}

// ---- workspaces.txt: what is read back

void WorkspacesRead() {
    const std::string two = "NEONNET-WORKSPACES 1\n2\t3\n1\t◆\t#00e5ff\tMAIN\n2\t✦\t#ff2e97\tKerja\n";
    SAME(ShowWs(session::ReadWorkspaces(two)), "h1 u1 a2 n3 list: [1|◆|#00e5ff|MAIN] [2|✦|#ff2e97|Kerja]");

    // a header that is not this version: nothing is taken from the file
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 2\n2\t3\n1\t◆\t#00e5ff\tMAIN\n")), "h0 u0 a1 n2 list:");
    // empty or only a header: nothing to use; a header alone is understood only as far as it goes
    SAME(ShowWs(session::ReadWorkspaces("")), "h0 u0 a1 n2 list:");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1")), "h0 u0 a1 n2 list:");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n")), "h1 u0 a1 n2 list:");
    // a header with CRLF: the first line keeps its carriage return and is not the header
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\r\n2\t3\r\n1\t◆\t#00e5ff\tMAIN\r\n")), "h0 u0 a1 n2 list:");

    // the counts line has no tab or non-digits: not understood, not consumed, and the workspace lines are read
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n5\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n5\tabc\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n0\t-7\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n3\t9x\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\t3\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n\t2\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u0 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    // valid digit runs keep the defaults when below 1 or 2, and ignore a trailing '\r'
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n0\t1\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u1 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n2\t3\r\n1\t◆\t#00e5ff\tMAIN\r\n")),
         "h1 u1 a2 n3 list: [1|◆|#00e5ff|MAIN]");

    // cut off in the middle of the last line: a name cut short is still a name
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n2\t3\n1\t◆\t#00e5ff\tMAIN\n2\t✦\t#ff2e97\tKe")),
         "h1 u1 a2 n3 list: [1|◆|#00e5ff|MAIN] [2|✦|#ff2e97|Ke]");
    // cut off before the third tab: that line is dropped and the file is not understood
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n2\t3\n1\t◆\t#00e5ff\tMAIN\n2\t✦\t#ff2")),
         "h1 u0 a2 n3 list: [1|◆|#00e5ff|MAIN]");

    // a line with two tabs (no name) is dropped; the next line is still read
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n7\t◆\t#00e5ff\n3\t◆\t#00e5ff\tOK\n")),
         "h1 u0 a1 n2 list: [3|◆|#00e5ff|OK]");
    // an id of 0, a negative id and an id that is not a number: all dropped
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n0\t◆\t#00e5ff\tZ\n-1\t◆\t#00e5ff\tY\nx\t◆\t#00e5ff\tX\n")),
         "h1 u0 a1 n2 list:");
    // a name that is empty once cleaned: dropped
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\t\n3\t◆\t#00e5ff\t   \n")),
         "h1 u0 a1 n2 list:");
    // the same id twice: the second is dropped
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\tA\t#ff2e97\tFirst\n2\tB\t#00e5ff\tSecond\n")),
         "h1 u0 a1 n2 list: [2|A|#ff2e97|First]");
    // an empty icon gets the default; an icon longer than 4 characters is cut to 4
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\t\t#ff2e97\tX\n3\tABCDEFG\t#ff2e97\tY\n")),
         "h1 u1 a1 n2 list: [2|◆|#ff2e97|X] [3|ABCD|#ff2e97|Y]");
    // a colour that does not start with '#' gets the default; any text after the '#' is kept as it is
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\tred\tX\n3\t◆\t\tY\n4\t◆\t#zzz\tZ\n")),
         "h1 u1 a1 n2 list: [2|◆|#00e5ff|X] [3|◆|#00e5ff|Y] [4|◆|#zzz|Z]");
    // control characters and tabs in the name become spaces, the ends are trimmed
    SAME(ShowWs(session::ReadWorkspaces(std::string("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\t  A") + '\x01' + " B\tC  \n")),
         "h1 u1 a1 n2 list: [2|◆|#00e5ff|A  B C]");
    // a name longer than 24 characters is cut to 24
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\t" + std::string(30, 'x') + "\n")),
         "h1 u1 a1 n2 list: [2|◆|#00e5ff|" + std::string(24, 'x') + "]");
    // cutting can leave a space at the end of the name (the spaces are trimmed before the cut)
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\tabcdefghijklmnopqrstuvw Z\n")),
         "h1 u1 a1 n2 list: [2|◆|#00e5ff|abcdefghijklmnopqrstuvw ]");
    // bytes that are not UTF-8 become replacement characters
    SAME(ShowWs(session::ReadWorkspaces(std::string("NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\tA") + '\xff')),
         "h1 u1 a1 n2 list: [2|◆|#00e5ff|A�]");
    // a NUL byte is a control character and becomes a space
    std::string nul = "NEONNET-WORKSPACES 1\n1\t2\n2\t◆\t#00e5ff\tA";
    nul += '\0';
    nul += "B\n";
    SAME(ShowWs(session::ReadWorkspaces(nul)), "h1 u1 a1 n2 list: [2|◆|#00e5ff|A B]");

    // empty lines and CR-only lines are skipped and do not spoil the file
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n\n1\t◆\t#00e5ff\tMAIN\n\n")),
         "h1 u1 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n\r\n1\t◆\t#00e5ff\tMAIN\n")),
         "h1 u1 a1 n2 list: [1|◆|#00e5ff|MAIN]");
    // a last line without its newline is read
    SAME(ShowWs(session::ReadWorkspaces("NEONNET-WORKSPACES 1\n1\t2\n1\t◆\t#00e5ff\tMAIN")),
         "h1 u1 a1 n2 list: [1|◆|#00e5ff|MAIN]");
}

// Twelve workspaces is the most there can be; the file over that is not understood.
void WorkspacesLimit() {
    std::string twelve = "NEONNET-WORKSPACES 1\n1\t13\n";
    std::string thirteen = twelve;
    for (int i = 1; i <= 13; i++) {
        const std::string line = std::to_string(i) + "\t◆\t#00e5ff\tW" + std::to_string(i) + "\n";
        if (i <= 12) twelve += line;
        thirteen += line;
    }
    session::WorkspacesRead r = session::ReadWorkspaces(twelve);
    SAME(std::to_string(r.ws.list.size()) + (r.understood ? " understood" : " not"), "12 understood");
    r = session::ReadWorkspaces(thirteen);
    SAME(std::to_string(r.ws.list.size()) + (r.understood ? " understood" : " not"), "12 not");
    SAME(U8(r.ws.list.back().name), "W12");

    // twelve, then an empty line: the line after the twelfth is more than there is room for
    SAME(session::ReadWorkspaces(twelve + "\n").understood ? "understood" : "not", "not");
    // twelve, the last one without its newline: understood
    std::string cut = twelve;
    cut.pop_back();
    SAME(session::ReadWorkspaces(cut).understood ? "understood" : "not", "understood");
}

// ---- field cleaning, shared by the file and by the workspace actions

void FieldsAreCleaned() {
    session::Look l = session::CleanLook(L"  Work\t\x01 ", L"◆", L"#ff2e97");
    CHECK(l.name == L"Work" && l.icon == L"◆" && l.color == L"#ff2e97");

    l = session::CleanLook(L"", L"", L"");
    CHECK(l.name.empty() && l.icon.empty() && l.color.empty());

    l = session::CleanLook(std::wstring(30, L'n'), L"ABCDEFG", L"#0123456789abcdefgh");
    CHECK(l.name == std::wstring(24, L'n') && l.icon == L"ABCD" && l.color == L"#0123456789abcde");

    l = session::CleanLook(L"x", L"", L"red");
    CHECK(l.color.empty());
    l = session::CleanLook(L"x", L"", L"  #abc");
    CHECK(l.color == L"#abc");

    // cutting never splits a surrogate pair
    l = session::CleanLook(std::wstring(23, L'n') + L"🎉", L"abc🎉", std::wstring(L"#") + std::wstring(14, L'a') + L"🎉");
    CHECK(l.name == std::wstring(23, L'n') && l.icon == L"abc" && l.color == std::wstring(L"#") + std::wstring(14, L'a'));
}

// ---- session.txt: what is written

void SessionWritten() {
    SAME(session::SessionText({ Tab(L"https://example.com/", L"Example", false, true, 1) }),
         "NEONNET-SESSION 1\nA\tExample\thttps://example.com/\n");

    // flags in the order P, A, W; W is written for every workspace but the first
    SAME(session::SessionText({ Tab(L"https://x.example/", L"T", true, true, 2) }),
         "NEONNET-SESSION 1\nPAW2\tT\thttps://x.example/\n");
    SAME(session::SessionText({ Tab(L"https://x.example/", L"T", true) }), "NEONNET-SESSION 1\nP\tT\thttps://x.example/\n");
    SAME(session::SessionText({ Tab(L"https://x.example/", L"T", false, false, 12) }),
         "NEONNET-SESSION 1\nW12\tT\thttps://x.example/\n");
    SAME(session::SessionText({ Tab(L"https://x.example/", L"T", false, false, 1) }),
         "NEONNET-SESSION 1\n-\tT\thttps://x.example/\n");

    // control characters in the title become spaces
    SAME(session::SessionText({ Tab(L"https://x.example/", L"a\tb\x01" L"c\nd") }),
         "NEONNET-SESSION 1\n-\ta b c d\thttps://x.example/\n");
    // the title is cut to 200 characters
    SAME(session::SessionText({ Tab(L"https://x.example/", std::wstring(250, L'x').c_str()) }),
         "NEONNET-SESSION 1\n-\t" + std::string(200, 'x') + "\thttps://x.example/\n");
    // an empty title stays an empty field
    SAME(session::SessionText({ Tab(L"https://a.example/", L"", true) }), "NEONNET-SESSION 1\nP\t\thttps://a.example/\n");
    // titles and addresses are UTF-8
    SAME(session::SessionText({ Tab(L"https://news.example/", L"Berita 📰 — 東京") }),
         "NEONNET-SESSION 1\n-\tBerita 📰 — 東京\thttps://news.example/\n");

    // an address the file does not keep is left out, and so is a tab without one
    SAME(session::SessionText({
             Tab(L"chrome://settings"), Tab(L"about:blank"), Tab(L"javascript:alert(1)"), Tab(L""),
             Tab(L"https://a\x01" L"b"), Tab(L"HTTP://X.example/"), Tab(L"ftp://x.example/"), Tab(L"data:text/html,hi"),
             Tab(L"https://ok.example/"),
         }),
         "NEONNET-SESSION 1\n-\t\thttps://ok.example/\n");
    // file addresses: local (file:///) and network (file://host/...) are kept; file:/ is not
    SAME(session::SessionText({ Tab(L"file:///C:/Users/x.html", L"F"), Tab(L"file://server/share/a.txt", L"S"),
                                Tab(L"file:/C:/x.html", L"Bad") }),
         "NEONNET-SESSION 1\n-\tF\tfile:///C:/Users/x.html\n-\tS\tfile://server/share/a.txt\n");

    // an address of 8000 characters is kept, one of 8001 is not
    const std::wstring ok = L"https://" + std::wstring(7992, L'a');
    CHECK(ok.size() == 8000);
    SAME(session::SessionText({ Tab(ok.c_str(), L"T") }), "NEONNET-SESSION 1\n-\tT\t" + U8(ok) + "\n");
    const std::wstring tooLong = ok + L"a";
    SAME(session::SessionText({ Tab(tooLong.c_str(), L"T") }), "NEONNET-SESSION 1\n");

    // 200 tabs at most: the unkept ones do not count towards it
    std::vector<SavedTab> many = { Tab(L"chrome://x"), Tab(L"about:blank"), Tab(L"") };
    std::string want = "NEONNET-SESSION 1\n";
    for (int i = 1; i <= 201; i++) {
        const std::wstring url = L"https://e.example/" + std::to_wstring(i);
        many.push_back(Tab(url.c_str(), (L"T" + std::to_wstring(i)).c_str()));
        if (i <= 200) want += "-\tT" + std::to_string(i) + "\thttps://e.example/" + std::to_string(i) + "\n";
    }
    SAME(session::SessionText(many), want);

    // no tabs: the header only
    SAME(session::SessionText({}), "NEONNET-SESSION 1\n");

    // cutting at 200 units never splits a surrogate pair
    SAME(session::SessionText({ Tab(L"https://x.example/", (std::wstring(199, L'x') + L"🎉").c_str()) }),
         "NEONNET-SESSION 1\n-\t" + std::string(199, 'x') + "\thttps://x.example/\n");

    // 200 tabs with 8000-character multi-byte addresses: stays below SESSION_FILE_LIMIT, keeps pinned/active in strip order
    const std::wstring bigUrl = L"https://e.example/" + std::wstring(7982, L'\u4e2d');
    CHECK(bigUrl.size() == 8000);
    std::vector<SavedTab> huge;
    huge.reserve(200);
    for (int i = 0; i < 198; i++) huge.push_back(Tab((bigUrl.substr(0, 7995) + L"/" + std::to_wstring(i)).c_str(), L"O"));
    huge.push_back(Tab(L"https://pinned.example/", L"P", true, false, 1));
    huge.push_back(Tab(L"https://active.example/", L"A", false, true, 1));
    const std::string hugeOut = session::SessionText(huge);
    CHECK(hugeOut.size() < session::SESSION_FILE_LIMIT);
    const session::SessionRead hugeBack = session::ReadSession(hugeOut);
    CHECK(hugeBack.header && hugeBack.understood);
    CHECK(hugeBack.tabs.size() < 200);
    CHECK(hugeBack.tabs.size() >= 2);
    CHECK(hugeBack.tabs[hugeBack.tabs.size() - 2].url == L"https://pinned.example/" &&
          hugeBack.tabs[hugeBack.tabs.size() - 2].pinned);
    CHECK(hugeBack.tabs.back().url == L"https://active.example/" && hugeBack.tabs.back().active);

    // over 200 tabs: pinned and active tabs after the 200th are not dropped in favour of ordinary ones
    std::vector<SavedTab> over200;
    for (int i = 0; i < 200; i++) over200.push_back(Tab((L"https://o.example/" + std::to_wstring(i)).c_str()));
    over200.push_back(Tab(L"https://p.example/", L"P", true));
    over200.push_back(Tab(L"https://a.example/", L"A", false, true));
    const session::SessionRead overBack = session::ReadSession(session::SessionText(over200));
    CHECK(overBack.tabs.size() == 200);
    CHECK(overBack.tabs[198].url == L"https://p.example/" && overBack.tabs[199].url == L"https://a.example/");
}

// ---- session.txt: what is read back

void SessionRead() {
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\nPAW2\tT\thttps://x.example/\n-\tU\thttp://u.example/\n")),
         "h1 u1 tabs: {PA|2|T|https://x.example/} {-|1|U|http://u.example/}");

    // a header that is not this version, or no header at all
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 2\n-\tU\thttps://u.example/\n")), "h0 u0 tabs:");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1")), "h0 u0 tabs:");
    SAME(ShowSess(session::ReadSession("")), "h0 u0 tabs:");
    // a header alone is understood: no tabs were saved
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n")), "h1 u1 tabs:");
    // CRLF: the header keeps its carriage return
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\r\n-\tU\thttps://u.example/\r\n")), "h0 u0 tabs:");
    // CRLF lines after an LF header: the address keeps its carriage return and is not kept
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tU\thttps://u.example/\r\n")), "h1 u0 tabs:");

    // a line with one tab, a line with a tab in the address, and an address of another kind: dropped
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\nP\tNo address\n-\tA\thttps://a.example/\n")),
         "h1 u0 tabs: {-|1|A|https://a.example/}");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tA\thttps://x\textra\n")), "h1 u0 tabs:");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tF\tftp://x\n-\tH\tHTTP://x\n-\tS\thttps:/x\n-\tL\tfile:/x\n")), "h1 u0 tabs:");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tS\tfile://server/share/a.txt\n")),
         "h1 u1 tabs: {-|1|S|file://server/share/a.txt}");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tZ\thttps://z.example/\x01\n")), "h1 u0 tabs:");
    std::string nul = "NEONNET-SESSION 1\n-\tN\thttps://n.example/";
    nul += '\0';
    nul += '\n';
    SAME(ShowSess(session::ReadSession(nul)), "h1 u0 tabs:");

    // empty lines are skipped; a file that ends with an empty line is understood
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n\n-\tA\thttps://a.example/\n\n")),
         "h1 u1 tabs: {-|1|A|https://a.example/}");
    // the last line may lack its newline
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tA\thttps://a.example/")),
         "h1 u1 tabs: {-|1|A|https://a.example/}");

    // the flags: W takes the number after it, a number below 1 keeps the first workspace; any letter counts
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\nW3\tA\thttps://a.example/\nW0\tB\thttps://b.example/\n"
                                       "W\tC\thttps://c.example/\nWW2\tD\thttps://d.example/\nW-2\tE\thttps://e.example/\n"
                                       "W2A\tF\thttps://f.example/\nXYZ\tG\thttps://g.example/\nPAWP\tH\thttps://h.example/\n")),
         "h1 u1 tabs: {-|3|A|https://a.example/} {-|1|B|https://b.example/} {-|1|C|https://c.example/} "
         "{-|1|D|https://d.example/} {-|1|E|https://e.example/} {A|2|F|https://f.example/} "
         "{-|1|G|https://g.example/} {PA|1|H|https://h.example/}");
    // an empty title is kept, and so is a control character in it (the reader does not clean titles)
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\nP\t\thttps://a.example/\n-\tT\x01" "x\thttps://b.example/\n")),
         "h1 u1 tabs: {P|1||https://a.example/} {-|1|T" "\x01" "x|https://b.example/}");
    // an address cut short is still an address
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tA\thttps://exa")), "h1 u1 tabs: {-|1|A|https://exa}");
    // cut off before the second tab: dropped
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tA\thttps://a.example/\n-\tTi")),
         "h1 u0 tabs: {-|1|A|https://a.example/}");
    // a title that is not UTF-8 becomes replacement characters
    SAME(ShowSess(session::ReadSession(std::string("NEONNET-SESSION 1\n-\tA") + '\xff' + "\thttps://a.example/\n")),
         "h1 u1 tabs: {-|1|A�|https://a.example/}");
    // two tabs flagged as selected: both are read (the start plan takes the last one)
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\nA\tA\thttps://a.example/\nA\tB\thttps://b.example/\n")),
         "h1 u1 tabs: {A|1|A|https://a.example/} {A|1|B|https://b.example/}");
    // an address of 8001 characters is not kept; one of 8000 is
    const std::string url8000 = "https://" + std::string(7992, 'a');
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tT\t" + url8000 + "\n")),
         "h1 u1 tabs: {-|1|T|" + url8000 + "}");
    SAME(ShowSess(session::ReadSession("NEONNET-SESSION 1\n-\tT\t" + url8000 + "a\n")), "h1 u0 tabs:");
}

// 200 tabs at most. More lines than that leave the file not understood.
void SessionReadLimit() {
    std::string two = "NEONNET-SESSION 1\n";
    std::string over = two;
    for (int i = 1; i <= 201; i++) {
        const std::string line = "-\tT\thttps://e.example/" + std::to_string(i) + "\n";
        if (i <= 200) two += line;
        over += line;
    }
    session::SessionRead r = session::ReadSession(two);
    SAME(std::to_string(r.tabs.size()) + (r.understood ? " understood" : " not"), "200 understood");
    r = session::ReadSession(over);
    SAME(std::to_string(r.tabs.size()) + (r.understood ? " understood" : " not"), "200 not");
    SAME(U8(r.tabs.back().url), "https://e.example/200");
    // 200 and an empty line after them: the empty line is more than there is room for
    SAME(std::to_string(session::ReadSession(two + "\n").tabs.size()) +
             (session::ReadSession(two + "\n").understood ? " understood" : " not"),
         "200 not");
}

// The round trip: what NeonNet writes, NeonNet reads back.
void RoundTrips() {
    const std::vector<SavedTab> tabs = {
        Tab(L"https://example.com/", L"Example", true, false, 1),
        Tab(L"file:///C:/x.html", L"Local page", false, true, 3),
        Tab(L"https://news.example/", L"Berita 📰", false, false, 2),
    };
    const session::SessionRead back = session::ReadSession(session::SessionText(tabs));
    SAME(ShowSess(back), "h1 u1 tabs: {P|1|Example|https://example.com/} {A|3|Local page|file:///C:/x.html} "
                         "{-|2|Berita 📰|https://news.example/}");

    const WorkspaceList ws = Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"✦", L"#ff2e97", L"Kerja") }, 2, 3);
    SAME(ShowWs(session::ReadWorkspaces(session::WorkspacesText(ws))), "h1 u1 a2 n3 list: [1|◆|#00e5ff|MAIN] [2|✦|#ff2e97|Kerja]");
}

// ---- start-up: which tabs come back, whether a new tab opens, which one is selected

void StartPlans() {
    const WorkspaceList one = Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN") }, 1, 2);
    const WorkspaceList two = Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"✦", L"#ff2e97", L"TWO") }, 1, 3);
    const WorkspaceList twoSecond = Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"✦", L"#ff2e97", L"TWO") }, 2, 3);

    auto plan = [&](const WorkspaceList& ws, const std::vector<SavedTab>& saved, bool all, bool start) {
        return ShowPlan(session::PlanStart(ws, saved, all, start, NEWTAB));
    };

    // everything comes back, the middle tab was selected
    SAME(plan(one, { Tab(L"https://a/", L"a"), Tab(L"https://b/", L"b", false, true), Tab(L"https://c/", L"c", true) }, true, false),
         "open=0 active=1 restore: {-|1|a|https://a/} {-|1|b|https://b/} {P|1|c|https://c/}");
    // only the pinned tabs without the setting; the selected one was not pinned, so none is selected
    SAME(plan(one, { Tab(L"https://p1/", L"P1", true), Tab(L"https://u/", L"U", false, true), Tab(L"https://p2/", L"P2", true) }, false, false),
         "open=1 active=-1 restore: {P|1|P1|https://p1/} {P|1|P2|https://p2/}");
    // the selected tab is pinned: it comes back, but a new tab is opened, so nothing is selected from them
    SAME(plan(one, { Tab(L"https://p1/", L"P1", true, true), Tab(L"https://u/", L"U") }, false, false),
         "open=1 active=-1 restore: {P|1|P1|https://p1/}");
    // with the setting and a start address: every tab comes back and a new one is opened after them
    SAME(plan(one, { Tab(L"https://a/", L"a", false, true) }, true, true), "open=1 active=-1 restore: {-|1|a|https://a/}");
    // a lone new tab page that is not pinned is not worth bringing back
    SAME(plan(one, { Tab(NEWTAB, L"New tab") }, true, false), "open=1 active=-1 restore:");
    SAME(plan(one, { Tab(L"https://neonnet.ui/newtab.html?x=1", L"New tab") }, true, false), "open=1 active=-1 restore:");
    // one pinned new tab page is kept, and it is the one in the active workspace
    SAME(plan(one, { Tab(NEWTAB, L"New tab", true, true) }, true, false), "open=0 active=0 restore: {P|1|New tab|https://neonnet.ui/newtab.html}");
    // two new tab pages are not a lone one
    SAME(plan(one, { Tab(NEWTAB, L"A"), Tab(NEWTAB, L"B") }, true, false),
         "open=0 active=-1 restore: {-|1|A|https://neonnet.ui/newtab.html} {-|1|B|https://neonnet.ui/newtab.html}");
    // a lone new tab page without the setting: nothing pinned, so nothing comes back
    SAME(plan(one, { Tab(NEWTAB, L"New tab") }, false, false), "open=1 active=-1 restore:");
    // nothing saved
    SAME(plan(one, {}, true, false), "open=1 active=-1 restore:");

    // the saved tabs are in another workspace only: the active one has none, so a new tab opens there
    SAME(plan(two, { Tab(L"https://x/", L"X", false, false, 2), Tab(L"https://y/", L"Y", false, false, 2) }, true, false),
         "open=1 active=-1 restore: {-|2|X|https://x/} {-|2|Y|https://y/}");
    // the same, with the other workspace active: its tab is selected, and no new tab opens
    SAME(plan(twoSecond, { Tab(L"https://x/", L"X", false, true, 2), Tab(L"https://y/", L"Y", false, false, 1) }, true, false),
         "open=0 active=0 restore: {-|2|X|https://x/} {-|1|Y|https://y/}");
    // a workspace that no longer exists: its tabs come back in the active one
    SAME(plan(twoSecond, { Tab(L"https://z/", L"Z", false, false, 9) }, true, false),
         "open=0 active=-1 restore: {-|9|Z|https://z/}");
    // a start address opens a new tab even when tabs come back
    SAME(plan(two, { Tab(L"https://x/", L"X", false, true, 2) }, true, true), "open=1 active=-1 restore: {-|2|X|https://x/}");
    // with several selected tabs the last one is the choice
    SAME(plan(one, { Tab(L"https://a/", L"A", false, true), Tab(L"https://b/", L"B", false, true) }, true, false),
         "open=0 active=1 restore: {-|1|A|https://a/} {-|1|B|https://b/}");
    // a missing workspaces file gives the first workspace only, and an unknown selected one is the first
    SAME(plan(WorkspaceList{}, { Tab(L"https://a/", L"A") }, true, false), "open=0 active=-1 restore: {-|1|A|https://a/}");
    SAME(plan(Ws({ Ws(1, L"◆", L"#00e5ff", L"MAIN"), Ws(2, L"✦", L"#ff2e97", L"TWO") }, 5, 3),
              { Tab(L"https://x/", L"X", false, false, 2) }, true, false),
         "open=1 active=-1 restore: {-|2|X|https://x/}");
    // the order in the file is the order they come back in; the strip puts the pinned ones first
    SAME(plan(one, { Tab(L"https://u/", L"U"), Tab(L"https://p/", L"P", true) }, true, false),
         "open=0 active=-1 restore: {-|1|U|https://u/} {P|1|P|https://p/}");
}

}  // namespace

void SessionTests() {
    WorkspacesWritten();
    WorkspacesRead();
    WorkspacesLimit();
    FieldsAreCleaned();
    SessionWritten();
    SessionRead();
    SessionReadLimit();
    RoundTrips();
    StartPlans();
}
