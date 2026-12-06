// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the reactions module (reactions.h) through its interface: the plan one changed setting
// calls for, its notice and alert texts, and the guard that every page effect a setting sends to a
// tab is carried by the tab pass. No windows, browsers or processes are involved.
// Run with: build.ps1 -Test
#include "reactions.h"
#include "pageeffects.h"
#include "test.h"
#include <string>

namespace {

using reactions::Change;
using reactions::Plan;
using settings::Id;

Change Changed(Id id, bool on = false, int number = 0, const wchar_t* text = L"") {
    Change c;
    c.id = id;
    c.on = on;
    c.number = number;
    c.text = text;
    return c;
}

bool Same(const Plan& a, const Plan& b) {
    return a.createDownloadDir == b.createDownloadDir && a.loadBlocklist == b.loadBlocklist &&
           a.themeRefresh == b.themeRefresh && a.themeBroadcast == b.themeBroadcast &&
           a.cookiePrefs == b.cookiePrefs && a.dohPrefs == b.dohPrefs &&
           a.a11yBrowsers == b.a11yBrowsers && a.backgroundLimit == b.backgroundLimit &&
           a.tabs == b.tabs && a.networkLimit == b.networkLimit && a.netSpeed == b.netSpeed &&
           a.selectDock == b.selectDock && a.dockWidth == b.dockWidth &&
           a.bookmarksBarDirty == b.bookmarksBarDirty && a.resetSideRegion == b.resetSideRegion && a.layout == b.layout && a.state == b.state &&
           a.repaintStatus == b.repaintStatus && a.perfTimer == b.perfTimer &&
           a.perfPanel == b.perfPanel && a.notice == b.notice && a.alert == b.alert;
}

bool Empty(const Plan& p) { return Same(p, Plan{}); }

void ScanlinesRepaintTheWindowAndTheStatus() {
    Plan want;
    want.themeBroadcast = true;
    want.tabs = true;
    want.state = true;
    want.repaintStatus = true;
    CHECK(Same(reactions::For(Changed(Id::Scanlines)), want));
    CHECK(Same(reactions::For(Changed(Id::Scanlines, true)), want));   // the plan does not depend on the value
}

void PlainSwitchesOnlySayWhatChanged() {
    struct Row { Id id; const wchar_t* on; const wchar_t* off; };
    const Row rows[] = {
        { Id::AutoUpdate, L"AUTOMATIC UPDATES ON", L"AUTOMATIC UPDATES OFF" },
        { Id::StripTracking, L"URL TRACKING STRIPPER ON", L"URL TRACKING STRIPPER OFF" },
        { Id::StrictReferrer, L"STRICT CROSS-SITE REFERRER ON", L"STRICT CROSS-SITE REFERRER OFF" },
        { Id::DiagLog, L"DIAGNOSTIC LOG ON - APPLIES AFTER RESTART", L"DIAGNOSTIC LOG OFF - APPLIES AFTER RESTART" },
    };
    for (const Row& r : rows) {
        Plan on, off;
        on.notice = r.on;
        off.notice = r.off;
        CHECK(Same(reactions::For(Changed(r.id, true)), on));
        CHECK(Same(reactions::For(Changed(r.id, false)), off));
    }
}

void DownloadFoldersAreCreatedOnlyWhenOn() {
    Plan want;
    want.createDownloadDir = true;
    CHECK(Same(reactions::For(Changed(Id::DlSubfolder, true)), want));
    CHECK(Same(reactions::For(Changed(Id::DlCategories, true)), want));
    CHECK(Empty(reactions::For(Changed(Id::DlSubfolder))));
    CHECK(Empty(reactions::For(Changed(Id::DlCategories))));
}

void SomeChangesOnlyTellThePagesAgain() {
    Plan want;
    want.state = true;
    CHECK(Same(reactions::For(Changed(Id::Favicons)), want));
    CHECK(Same(reactions::For(Changed(Id::WelcomeDismissed, true)), want));
}

void TheBookmarksBarIsMeasuredAgain() {
    Plan want;
    want.bookmarksBarDirty = true;
    want.layout = true;
    want.state = true;
    CHECK(Same(reactions::For(Changed(Id::BookmarksBar, true)), want));
    CHECK(Same(reactions::For(Changed(Id::BookmarksBar)), want));
}

void BlockersLoadTheListAndWarnOnlyWithAWindow() {
    // off: nothing to parse, but the pages are told and, with a window, the alert still says it is off
    Plan off;
    off.state = true;
    CHECK(Same(reactions::For(Changed(Id::BlockAds)), off));
    Change withWindow = Changed(Id::BlockAds);
    withWindow.chromeUp = true;
    Plan offAlert = off;
    offAlert.alert = L"AD BLOCKER IS OFF";
    CHECK(Same(reactions::For(withWindow), offAlert));

    // on, before the window exists: parse the list, no alert
    Plan load;
    load.loadBlocklist = true;
    load.state = true;
    CHECK(Same(reactions::For(Changed(Id::BlockAds, true)), load));

    // on, with a window: the alert names the blocker
    Change ads = Changed(Id::BlockAds, true);
    ads.chromeUp = true;
    Plan adsAlert = load;
    adsAlert.alert = L"AD BLOCKER ON - RELOAD A PAGE TO SEE THE EFFECT";
    CHECK(Same(reactions::For(ads), adsAlert));

    Change trackers = Changed(Id::BlockTrackers, true);
    trackers.chromeUp = true;
    Plan trackersAlert = load;
    trackersAlert.alert = L"TRACKER BLOCKER ON - RELOAD A PAGE TO SEE THE EFFECT";
    CHECK(Same(reactions::For(trackers), trackersAlert));

    Change trackersOff = Changed(Id::BlockTrackers);
    trackersOff.chromeUp = true;
    Plan trackersOffAlert = off;
    trackersOffAlert.alert = L"TRACKER BLOCKER IS OFF";
    CHECK(Same(reactions::For(trackersOff), trackersOffAlert));
}

void CookiesAndAccessibilityGoThroughTheirAppliers() {
    Plan cookies;
    cookies.cookiePrefs = true;
    cookies.notice = L"BLOCK 3RD-PARTY COOKIES ON";
    CHECK(Same(reactions::For(Changed(Id::Block3pCookies, true)), cookies));
    cookies.notice = L"BLOCK 3RD-PARTY COOKIES OFF";
    CHECK(Same(reactions::For(Changed(Id::Block3pCookies)), cookies));

    // every browser, and the tab pass too: pageeffects sends accessibility to tabs as well
    Plan a11y;
    a11y.a11yBrowsers = true;
    a11y.tabs = true;
    a11y.notice = L"SCREEN READER ACCESSIBILITY ON";
    CHECK(Same(reactions::For(Changed(Id::A11yTree, true)), a11y));
    a11y.notice = L"SCREEN READER ACCESSIBILITY OFF";
    CHECK(Same(reactions::For(Changed(Id::A11yTree)), a11y));
}

void ThemeAndPageEffectsReachTheTabs() {
    Plan motion;
    motion.themeBroadcast = true;
    motion.tabs = true;
    motion.notice = L"REDUCED MOTION ON";
    CHECK(Same(reactions::For(Changed(Id::ReducedMotion, true)), motion));
    motion.notice = L"REDUCED MOTION OFF";
    CHECK(Same(reactions::For(Changed(Id::ReducedMotion)), motion));

    Plan contrast;
    contrast.themeBroadcast = true;
    contrast.tabs = true;
    contrast.notice = L"HIGH CONTRAST THEME ON";
    CHECK(Same(reactions::For(Changed(Id::HighContrast, true)), contrast));
    contrast.notice = L"HIGH CONTRAST THEME OFF";
    CHECK(Same(reactions::For(Changed(Id::HighContrast)), contrast));

    Plan smooth;
    smooth.tabs = true;
    CHECK(Same(reactions::For(Changed(Id::SmoothScroll)), smooth));
    CHECK(Same(reactions::For(Changed(Id::SmoothStep, false, 200)), smooth));
    CHECK(Same(reactions::For(Changed(Id::SmoothTime, false, 700)), smooth));

    Plan dark;
    dark.tabs = true;
    dark.state = true;
    dark.notice = L"FORCE DARK MODE ON";
    CHECK(Same(reactions::For(Changed(Id::ForceDark, true)), dark));
    dark.notice = L"FORCE DARK MODE OFF";
    CHECK(Same(reactions::For(Changed(Id::ForceDark)), dark));
}

void SingleNumbersGoToTheirSetter() {
    Plan speed;
    speed.netSpeed = 1;
    CHECK(Same(reactions::For(Changed(Id::NetSpeed, true)), speed));
    speed.netSpeed = 0;
    CHECK(Same(reactions::For(Changed(Id::NetSpeed)), speed));

    Plan dock;
    dock.selectDock = 2;
    CHECK(Same(reactions::For(Changed(Id::DockDefault, false, 2)), dock));

    Plan width;
    width.dockWidth = 640;
    CHECK(Same(reactions::For(Changed(Id::DockWidth, false, 640)), width));
}

void ThemeAndLanguageChangesRebroadcastTheAccent() {
    Plan light;
    light.themeBroadcast = true;
    light.notice = L"LIGHT MODE ON";
    CHECK(Same(reactions::For(Changed(Id::LightMode, true)), light));
    light.notice = L"DARK MODE ON";
    CHECK(Same(reactions::For(Changed(Id::LightMode)), light));

    Plan indonesian;
    indonesian.themeBroadcast = true;
    indonesian.notice = L"BAHASA: INDONESIA";
    CHECK(Same(reactions::For(Changed(Id::Lang, false, 0, L"id")), indonesian));
    indonesian.notice = L"LANGUAGE: ENGLISH";
    CHECK(Same(reactions::For(Changed(Id::Lang, false, 0, L"en")), indonesian));

    Plan accents;
    accents.themeRefresh = true;
    accents.themeBroadcast = true;
    CHECK(Same(reactions::For(Changed(Id::AccentPreset, false, 0, L"plasma")), accents));
    CHECK(Same(reactions::For(Changed(Id::AccentPink, false, 0, L"#123abc")), accents));
    CHECK(Same(reactions::For(Changed(Id::AccentCyan, false, 0, L"#abcdef")), accents));
}

void ThePerformanceSwitchesRestartTheTimerAndPushThePanel() {
    // the background limiter alone moves no page effect, so it has no tab pass
    Plan limit;
    limit.backgroundLimit = true;
    limit.perfTimer = true;
    limit.perfPanel = true;
    CHECK(Same(reactions::For(Changed(Id::BgLimit, true)), limit));

    // the battery saver and its auto mode send smooth scrolling to the tabs too
    Plan saver = limit;
    saver.tabs = true;
    saver.notice = L"BATTERY SAVER ON";
    Change on = Changed(Id::BatterySaver, true);
    on.batterySaverActive = true;
    CHECK(Same(reactions::For(on), saver));
    saver.notice = L"BATTERY SAVER OFF";
    Change off = Changed(Id::BatterySaver, false);
    off.batterySaverActive = false;
    CHECK(Same(reactions::For(off), saver));
    Plan autoMode = limit;
    autoMode.tabs = true;
    CHECK(Same(reactions::For(Changed(Id::BatteryAuto, true)), autoMode));   // no notice

    Plan ram;
    ram.perfTimer = true;
    ram.perfPanel = true;
    CHECK(Same(reactions::For(Changed(Id::RamLimitMB, false, 1024)), ram));

    Plan network;
    network.networkLimit = true;
    network.perfPanel = true;
    CHECK(Same(reactions::For(Changed(Id::NetLimitKB, false, 256)), network));
    CHECK(Same(reactions::For(Changed(Id::NetLimitAll, true)), network));
}

void TheMinimumFontSizeNamesTheSize() {
    Plan sized;
    sized.notice = L"MINIMUM FONT SIZE: 16 PX (NEW TABS)";
    CHECK(Same(reactions::For(Changed(Id::MinFontSize, false, 16)), sized));

    Plan none;
    none.notice = L"MINIMUM FONT SIZE: DEFAULT";
    CHECK(Same(reactions::For(Changed(Id::MinFontSize, false, 0)), none));
}

void DnsOverHttpsGoesThroughItsApplier() {
    Plan want;
    want.dohPrefs = true;
    CHECK(Same(reactions::For(Changed(Id::DohMode, false, 0, L"secure")), want));
    CHECK(Same(reactions::For(Changed(Id::DohProvider, false, 0, L"quad9")), want));
    CHECK(Same(reactions::For(Changed(Id::DohCustom, false, 0, L"https://dns.example/q")), want));
}

// The settings that move the chrome row, the side strip and the page relayout and redraw, whoever
// changed them; the hover strip also forgets its region when it is turned off.
void LayoutSettingsRelayout() {
    Plan want;
    want.layout = true;
    want.state = true;
    for (Id id : { Id::TabLayout, Id::SideTabsCollapsed, Id::SideTabsWidth, Id::AddressBarWidth }) {
        CHECK(Same(reactions::For(Changed(id, true, 240, L"side")), want));
        CHECK(Same(reactions::For(Changed(id, false, 160, L"top")), want));
    }
    CHECK(Same(reactions::For(Changed(Id::SideTabsHover, true)), want));
    want.resetSideRegion = true;
    CHECK(Same(reactions::For(Changed(Id::SideTabsHover, false)), want));
}

void EverySettingHasAPlan() {
    for (int i = 0; i < static_cast<int>(Id::Count); i++) {
        Change c;
        c.id = static_cast<Id>(i);
        (void)reactions::For(c);   // a plan for every value of every setting, with no facts
        c.on = true;
        c.number = 7;
        c.text = L"id";
        c.batterySaverActive = true;
        c.chromeUp = true;
        (void)reactions::For(c);
    }
    // a setting read only when it is needed has nothing to do
    const Id noops[] = { Id::AskDownload, Id::FastDownload, Id::RestoreSession, Id::HttpsOnly,
                         Id::SavePasswords, Id::FastConnections, Id::ReaderSize, Id::DevDock,
                         Id::ReaderTheme, Id::ReaderFont, Id::HomePage };
    for (Id id : noops) {
        CHECK(Empty(reactions::For(Changed(id))));
        CHECK(Empty(reactions::For(Changed(id, true))));
    }
}

// A tab with its browser open, showing an ordinary web page: the page the tab pass is for.
pageeffects::Page WebPage() {
    pageeffects::Page p;
    p.tab = true;
    p.hasBrowser = true;
    p.url = L"https://news.test/story";
    return p;
}

bool AnyEffect(const pageeffects::Effects& e) {
    return e.accessibility.has_value() || e.reducedMotion.has_value() || e.scanlines.has_value() ||
           e.forceDark.has_value() || e.smooth.has_value();
}

// The guard against a reaction forgotten in one case: if pageeffects sends an effect to a tab for a
// setting, the plan must run the tab pass, whichever value the setting has.
void EveryPageEffectThatReachesATabHasATabPass() {
    pageeffects::Snapshot now;
    now.accessibility = true;
    now.reducedMotion = true;
    now.highContrast = true;
    now.scanlines = true;
    now.forceDark = true;
    now.smooth = true;
    const pageeffects::Page page = WebPage();
    const bool values[] = { false, true };
    for (int i = 0; i < static_cast<int>(Id::Count); i++) {
        const Id id = static_cast<Id>(i);
        if (!AnyEffect(pageeffects::OnSettingChanged(id, page, now))) continue;
        for (bool on : values) CHECK(reactions::For(Changed(id, on)).tabs);
    }
}

void ThemeBroadcastsForMotionContrastAndScanlinesReachTheTabs() {
    const Id ids[] = { Id::ReducedMotion, Id::HighContrast, Id::Scanlines };
    const bool values[] = { false, true };
    for (Id id : ids) {
        for (bool on : values) {
            const Plan p = reactions::For(Changed(id, on));
            if (p.themeBroadcast) CHECK(p.tabs);
        }
    }
}

}  // namespace

void ReactionsTests() {
    ScanlinesRepaintTheWindowAndTheStatus();
    PlainSwitchesOnlySayWhatChanged();
    DownloadFoldersAreCreatedOnlyWhenOn();
    SomeChangesOnlyTellThePagesAgain();
    TheBookmarksBarIsMeasuredAgain();
    BlockersLoadTheListAndWarnOnlyWithAWindow();
    CookiesAndAccessibilityGoThroughTheirAppliers();
    ThemeAndPageEffectsReachTheTabs();
    SingleNumbersGoToTheirSetter();
    ThemeAndLanguageChangesRebroadcastTheAccent();
    ThePerformanceSwitchesRestartTheTimerAndPushThePanel();
    TheMinimumFontSizeNamesTheSize();
    DnsOverHttpsGoesThroughItsApplier();
    LayoutSettingsRelayout();
    EverySettingHasAPlan();
    EveryPageEffectThatReachesATabHasATabPass();
    ThemeBroadcastsForMotionContrastAndScanlinesReachTheTabs();
}
