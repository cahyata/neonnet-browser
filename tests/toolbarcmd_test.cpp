// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the messages the toolbar page sends (toolbarcmd.h): which command word is which kind, and
// the argument rules that main.cpp used to apply inline. The clamps are checked at their edges.
// Run with: build.ps1 -Test
#include "toolbarcmd.h"
#include "test.h"
#include <string>

namespace {

using toolbarcmd::Kind;
using toolbarcmd::Parse;
using toolbarcmd::Request;

// A message that reaches each kind, valid as sent. Together they reach every Kind except Unknown.
struct Word {
    const wchar_t* msg;
    Kind kind;
};

const Word WORDS[] = {
    { L"ready", Kind::Ready },                       { L"navigate\nhttps://example.com/", Kind::Navigate },
    { L"back", Kind::Back },                         { L"fwd", Kind::Forward },
    { L"reload", Kind::Reload },                     { L"stop", Kind::Stop },
    { L"newtab", Kind::NewTab },                     { L"mute\n3", Kind::Mute },
    { L"proxy.toggle\n1", Kind::ProxyToggle },       { L"proxy.select\n2", Kind::ProxySelect },
    { L"proxy.webrtc\n1", Kind::ProxyWebRtc },       { L"engine.select\ngoogle", Kind::EngineSelect },
    { L"palette", Kind::Palette },                   { L"split", Kind::Split },
    { L"splitswap", Kind::SplitSwap },               { L"splitrotate", Kind::SplitRotate },
    { L"splitwith\n3", Kind::SplitWith },
    { L"splitdrag\n2\n7\n13\n9", Kind::SplitDrag },  { L"splitdrop\n3", Kind::SplitDrop },
    { L"reader", Kind::Reader },                     { L"wa", Kind::Wa },
    { L"darkexempt", Kind::DarkExempt },             { L"shield.refresh", Kind::ShieldRefresh },
    { L"shield.ads", Kind::ShieldAds },              { L"shield.trackers", Kind::ShieldTrackers },
    { L"shield.siteads", Kind::ShieldSiteAds },      { L"shield.sitetrackers", Kind::ShieldSiteTrackers },
    { L"exec\nreload", Kind::Exec },                 { L"extpopup\nname\n5", Kind::ExtPopup },
    { L"perf", Kind::Perf },                         { L"perf.limit\n3", Kind::PerfCommand },
    { L"home", Kind::Home },                         { L"dropdown\n100", Kind::Dropdown },
    { L"siteperm\nkey\n1", Kind::SitePerm },         { L"opentab\nneonnet://settings", Kind::OpenTab },
    { L"close\n2", Kind::Close },                    { L"pin\n2", Kind::Pin },
    { L"move\n1\n2", Kind::Move },                   { L"tabmenu\n1\n2\n3\n1.5", Kind::TabMenu },
    { L"bmmenu\n9\n1\nt\n0\n0\n1", Kind::BmMenu },  { L"wsmenu\n1\n2\n3\n1", Kind::WsMenu },
    { L"wscreate\na\nb\nc", Kind::WsCreate },        { L"wsupdate\n1\na\nb\nc", Kind::WsUpdate },
    { L"wsswitch\n1", Kind::WsSwitch },              { L"wsdelete\n1", Kind::WsDelete },
    { L"select\n3", Kind::Select },                  { L"scan", Kind::Scan },
    { L"bookmark", Kind::Bookmark },                 { L"tablayout\ntop", Kind::TabLayout },
    { L"sidecollapse\ntoggle", Kind::SideCollapse }, { L"sideregion\n5", Kind::SideRegion },
    { L"sidewidth\n200", Kind::SideWidth },          { L"addrwidth\nfull", Kind::AddrWidth },
    { L"find\nhello", Kind::Find },                  { L"findnext", Kind::FindNext },
    { L"findprev", Kind::FindPrev },                 { L"findcase", Kind::FindCase },
    { L"findclose", Kind::FindClose },               { L"focusPage", Kind::FocusPage },
    { L"min", Kind::Min },                           { L"max", Kind::Max },
    { L"quit", Kind::Quit },                         { L"drag", Kind::Drag },
    { L"menu\n10\n20\n1.5", Kind::Menu },            { L"scrim\n1", Kind::Scrim },
};

// Every kind is reached by a command word, and each word gives its kind and is valid as sent.
static void EveryKindIsReachable() {
    bool seen[(int)Kind::Scrim + 1] = {};
    for (const Word& w : WORDS) {
        const Request r = Parse(w.msg);
        CHECK(r.kind == w.kind);
        CHECK(r.valid);
        seen[(int)r.kind] = true;
    }
    for (int k = (int)Kind::Ready; k <= (int)Kind::Scrim; ++k) CHECK(seen[k]);
}

static void UnknownWord() {
    CHECK(Parse(L"nosuch").kind == Kind::Unknown);
    CHECK(!Parse(L"nosuch\n1").valid);
    CHECK(Parse(L"").kind == Kind::Unknown);
    CHECK(!Parse(L"").valid);
    // the word is exact: case and a trailing character change it
    CHECK(Parse(L"Ready").kind == Kind::Unknown);
    CHECK(Parse(L"focuspage").kind == Kind::Unknown);
    CHECK(Parse(L"fwd\n").valid);
}

static void PerfWords() {
    Request p = Parse(L"perf");
    CHECK(p.kind == Kind::Perf && p.valid);
    Request c = Parse(L"perf.xyz\nq");
    CHECK(c.kind == Kind::PerfCommand && c.valid);
    CHECK(c.name == L"perf.xyz");
    CHECK(c.text == L"q");
    CHECK(Parse(L"perf.").kind == Kind::PerfCommand);
    CHECK(Parse(L"perfx").kind == Kind::Unknown);
}

static void NavigateAndNewTab() {
    CHECK(!Parse(L"navigate").valid);
    CHECK(!Parse(L"navigate\n").valid);
    Request r = Parse(L"navigate\nx");
    CHECK(r.valid && r.text == L"x");
    CHECK(Parse(L"newtab").valid && Parse(L"newtab").text.empty());
    CHECK(Parse(L"newtab\nhttps://a/").text == L"https://a/");
}

static void FindTextLimit() {
    Request r = Parse(L"find\n" + std::wstring(1500, L'a'));
    CHECK(r.valid && r.text.size() == 1000);
    CHECK(Parse(L"find").valid && Parse(L"find").text.empty());
}

static void NumbersAreWtoi() {
    CHECK(Parse(L"mute\n3").n[0] == 3);
    CHECK(Parse(L"mute").n[0] == 0);
    CHECK(Parse(L"close\nabc").n[0] == 0);
    CHECK(Parse(L"wsswitch\n7").n[0] == 7);
    CHECK(Parse(L"proxy.select\n2").n[0] == 2);
}

static void ProxyToggleCases() {
    CHECK(Parse(L"proxy.toggle").n[0] == -1);
    CHECK(Parse(L"proxy.toggle\n1").n[0] == 1);
    CHECK(Parse(L"proxy.toggle\n0").n[0] == 0);
    CHECK(Parse(L"proxy.toggle\nx").n[0] == 0);
    CHECK(Parse(L"proxy.webrtc\n1").flag);
    CHECK(!Parse(L"proxy.webrtc\n0").flag);
}

static void SelectFlag() {
    Request plain = Parse(L"select\n3");
    CHECK(plain.n[0] == 3 && plain.flag);
    Request nofocus = Parse(L"select\n3\nnofocus");
    CHECK(nofocus.n[0] == 3 && !nofocus.flag);
}

static void ExtPopupNeedsSecondLine() {
    CHECK(!Parse(L"extpopup\nname").valid);
    Request r = Parse(L"extpopup\nname\n5");
    CHECK(r.valid && r.text == L"name" && r.n[0] == 5);
    Request none = Parse(L"extpopup\nname\n");
    CHECK(none.valid && none.n[0] == 0);
}

static void DropdownClamps() {
    Request edge = Parse(L"dropdown\n2400");
    CHECK(edge.valid && edge.n[0] == 2400);
    CHECK(Parse(L"dropdown\n2401").n[0] == 2400);
    // bottom 0, or below 0, closes the popup: every other number is zeroed too
    for (const wchar_t* m : { L"dropdown\n-5\n10\n10\n10\n10", L"dropdown\n0\n10\n10\n10\n10", L"dropdown\n0" }) {
        Request z = Parse(m);
        CHECK(z.valid && z.n[0] == 0 && z.n[1] == 0 && z.n[2] == 0 && z.n[3] == 0 && z.n[4] == 0);
    }
    // the lines in order, then cut: 40 is the top, 41 and above are clamped to it
    Request full = Parse(L"dropdown\n100\n7\n8\n9\n10");
    CHECK(full.n[0] == 100 && full.n[1] == 7 && full.n[2] == 8 && full.n[3] == 9 && full.n[4] == 10);
    CHECK(Parse(L"dropdown\n100\n1\n2\n3\n40").n[4] == 40);
    CHECK(Parse(L"dropdown\n100\n1\n2\n3\n41").n[4] == 40);
    CHECK(Parse(L"dropdown\n100\n1\n2\n3\n-1").n[4] == 0);
    // negative x and y are taken as 0, and missing lines are 0
    Request neg = Parse(L"dropdown\n100\n-1\n-2\n-3\n5");
    CHECK(neg.n[0] == 100 && neg.n[1] == 0 && neg.n[2] == 0 && neg.n[3] == 0 && neg.n[4] == 5);
    Request only = Parse(L"dropdown\n100");
    CHECK(only.n[0] == 100 && only.n[1] == 0 && only.n[2] == 0 && only.n[3] == 0 && only.n[4] == 0);
}

static void SitePermSplit() {
    Request r = Parse(L"siteperm\nkey\n2");
    CHECK(r.valid && r.text == L"key" && r.text2 == L"2");
    Request none = Parse(L"siteperm\nkey");
    CHECK(none.valid && none.text == L"key" && none.text2.empty());
}

static void MoveNeedsTwoLines() {
    CHECK(!Parse(L"move").valid);
    CHECK(!Parse(L"move\n1").valid);
    Request r = Parse(L"move\n1\n2");
    CHECK(r.valid && r.n[0] == 1 && r.n[1] == 2);
}

static void TabMenuNeedsFourLines() {
    CHECK(!Parse(L"tabmenu\n1\n2\n3").valid);
    Request r = Parse(L"tabmenu\n1\n2\n3\n0.4");
    CHECK(r.valid && r.n[0] == 1 && r.n[1] == 2 && r.n[2] == 3);
    CHECK(r.ratio > 0.39 && r.ratio < 0.41);
    CHECK(!Parse(L"wsmenu\n1\n2\n3").valid);
    Request w = Parse(L"wsmenu\n4\n5\n6\n2");
    CHECK(w.valid && w.n[0] == 4 && w.n[2] == 6 && w.ratio == 2);
}

static void BmMenuNeedsSixLines() {
    CHECK(!Parse(L"bmmenu\n1\n0\nt\n0\n0").valid);
    Request r = Parse(L"bmmenu\n9\n1\nt\n0\n0\n1.5");
    CHECK(r.valid && r.id64 == 9 && r.flag && r.text == L"t");
    CHECK(r.n[0] == 0 && r.n[1] == 0 && r.ratio == 1.5);
    Request big = Parse(L"bmmenu\n12345678901\n0\nt\n0\n0\n1");
    CHECK(big.valid && big.id64 == 12345678901LL && !big.flag);
}

static void WsCreateNeedsThreeLines() {
    CHECK(!Parse(L"wscreate\na\nb").valid);
    Request r = Parse(L"wscreate\na\nb\nc");
    CHECK(r.valid && r.text == L"a" && r.text2 == L"b" && r.text3 == L"c");
}

static void WsUpdateNeedsFourLines() {
    CHECK(!Parse(L"wsupdate\n1\na\nb").valid);
    Request r = Parse(L"wsupdate\n4\na\nb\nc");
    CHECK(r.valid && r.n[0] == 4 && r.text == L"a" && r.text2 == L"b" && r.text3 == L"c");
}

static void TabLayoutValues() {
    CHECK(!Parse(L"tablayout").valid);
    CHECK(!Parse(L"tablayout\nbottom").valid);
    CHECK(Parse(L"tablayout\ntop").valid && Parse(L"tablayout\ntop").text == L"top");
    CHECK(Parse(L"tablayout\nside").valid);
}

static void AddrWidthValues() {
    CHECK(!Parse(L"addrwidth\nlong").valid);
    CHECK(Parse(L"addrwidth\nfull").valid);
    CHECK(Parse(L"addrwidth\nshort").valid && Parse(L"addrwidth\nshort").text == L"short");
}

static void SideCollapseValues() {
    CHECK(!Parse(L"sidecollapse\non").valid);
    CHECK(!Parse(L"sidecollapse").valid);
    CHECK(Parse(L"sidecollapse\ntoggle").valid);
}

static void SideRegionClamp() {
    CHECK(Parse(L"sideregion\n400").n[0] == 400);
    CHECK(Parse(L"sideregion\n401").n[0] == 400);
    CHECK(Parse(L"sideregion\n-1").n[0] == 0);
    CHECK(Parse(L"sideregion\n0").n[0] == 0);
}

static void SideWidthRange() {
    CHECK(!Parse(L"sidewidth\n159").valid);
    CHECK(Parse(L"sidewidth\n160").valid && Parse(L"sidewidth\n160").n[0] == 160);
    CHECK(Parse(L"sidewidth\n400").valid);
    CHECK(!Parse(L"sidewidth\n401").valid);
}

static void MenuRatioFallback() {
    Request ok = Parse(L"menu\n10\n20\n1.5");
    CHECK(ok.valid && ok.n[0] == 10 && ok.n[1] == 20);
    CHECK(ok.ratio == 1.5);
    CHECK(Parse(L"menu\n10\n20\n0.5").ratio == 0.5);
    CHECK(Parse(L"menu\n10\n20\n0.4").ratio == 0);
    CHECK(Parse(L"menu\n10\n20\n8").ratio == 8);
    CHECK(Parse(L"menu\n10\n20\n8.1").ratio == 0);
    CHECK(Parse(L"menu\n10\n20\nx").ratio == 0);
    Request missing = Parse(L"menu\n10");
    CHECK(missing.valid && missing.n[0] == 10 && missing.n[1] == 0 && missing.ratio == 0);
    CHECK(Parse(L"menu").valid);
}

static void SplitDragModes() {
    // the old forms (in the strip / over) still read as mode 1 and 0
    CHECK(Parse(L"splitdrag\n1").valid && Parse(L"splitdrag\n1").n[0] == 1);
    CHECK(Parse(L"splitdrag\n0").valid && Parse(L"splitdrag\n0").n[0] == 0);
    // floating: the tab and the grab offset from its top left
    Request f = Parse(L"splitdrag\n2\n7\n13\n9");
    CHECK(f.valid && f.n[0] == 2 && f.n[1] == 7 && f.n[2] == 13 && f.n[3] == 9);
    // a missing argument reads as 0, and the mode stays within 0..2
    Request none = Parse(L"splitdrag");
    CHECK(none.valid && none.n[0] == 0 && none.n[1] == 0 && none.n[2] == 0 && none.n[3] == 0);
    CHECK(Parse(L"splitdrag\n5").n[0] == 2);
    CHECK(Parse(L"splitdrag\n-1").n[0] == 0);
    CHECK(Parse(L"splitdrag\n2\n7").n[0] == 2 && Parse(L"splitdrag\n2\n7").n[2] == 0);
}

}  // namespace

void ToolbarCmdTests() {
    EveryKindIsReachable();
    UnknownWord();
    PerfWords();
    NavigateAndNewTab();
    FindTextLimit();
    NumbersAreWtoi();
    ProxyToggleCases();
    SplitDragModes();
    SelectFlag();
    ExtPopupNeedsSecondLine();
    DropdownClamps();
    SitePermSplit();
    MoveNeedsTwoLines();
    TabMenuNeedsFourLines();
    BmMenuNeedsSixLines();
    WsCreateNeedsThreeLines();
    WsUpdateNeedsFourLines();
    TabLayoutValues();
    AddrWidthValues();
    SideCollapseValues();
    SideRegionClamp();
    SideWidthRange();
    MenuRatioFallback();
}
