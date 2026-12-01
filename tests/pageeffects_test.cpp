// Copyright (c) 2026 cahyata
// SPDX-License-Identifier: MIT

// Tests of the page effects module (pageeffects.h) through its interface: which effects a browser or
// a tab gets when it is created, starts and stops loading, when a setting or a site exception changes,
// and what the scanlines script says. No browsers, windows or processes are involved.
// Run with: build.ps1 -Test
#include "pageeffects.h"
#include "test.h"
#include <optional>
#include <string>

namespace {

using pageeffects::Effects;
using pageeffects::Page;
using pageeffects::Snapshot;

const wchar_t* WEB = L"https://news.test/story";
const wchar_t* NEONNET = L"https://neonnet.ui/settings.html";

// A tab with its browser open, showing `url`.
Page OpenTab(const std::wstring& url = WEB, bool exempt = false) {
    Page p;
    p.tab = true;
    p.hasBrowser = true;
    p.url = url;
    p.darkExempt = exempt;
    return p;
}

// A tab put to sleep: no browser.
Page SleepingTab() {
    Page p;
    p.tab = true;
    p.asleep = true;
    return p;
}

// The toolbar or the performance panel: a browser that is not a tab or a dock app.
Page OtherBrowser(const std::wstring& url = L"https://chrome.neonnet.ui/chrome.html") {
    Page p;
    p.hasBrowser = true;
    p.url = url;
    return p;
}

// A dock app (side panel web app) with its browser open.
Page DockApp(const std::wstring& url = WEB) {
    Page p;
    p.dock = true;
    p.hasBrowser = true;
    p.url = url;
    return p;
}

bool IsSet(const std::optional<bool>& v, bool expected) { return v.has_value() && *v == expected; }

void ScanlinesNeedNoMotionAndNoContrast() {
    Snapshot s;
    s.scanlines = true;
    CHECK(pageeffects::ScanlinesOn(s));
    s.reducedMotion = true;
    CHECK(!pageeffects::ScanlinesOn(s));
    s.reducedMotion = false;
    s.highContrast = true;
    CHECK(!pageeffects::ScanlinesOn(s));
    s.highContrast = false;
    s.scanlines = false;
    CHECK(!pageeffects::ScanlinesOn(s));
}

void ScanScriptOnlyChangesTheFlag() {
    const std::wstring on = pageeffects::ScanScript(true), off = pageeffects::ScanScript(false);
    const std::wstring fromTrue = L"const on=true;", toFalse = L"const on=false;";
    CHECK(on.find(fromTrue) != std::wstring::npos);
    CHECK(off.find(toFalse) != std::wstring::npos);
    std::wstring flipped = on;
    flipped.replace(flipped.find(fromTrue), fromTrue.size(), toFalse);
    CHECK(flipped == off);
    const std::wstring head = L"(()=>{", tail = L"})();";
    CHECK(on.rfind(head, 0) == 0);
    CHECK(on.size() >= tail.size() && on.compare(on.size() - tail.size(), tail.size(), tail) == 0);
}

void CreatedBrowsersGetOnlyTheOnEffects() {
    Snapshot s;
    Effects none = pageeffects::OnBrowserCreated(s);
    CHECK(!none.accessibility && !none.reducedMotion && !none.scanlines && !none.forceDark && !none.smooth);
    s.accessibility = true;
    s.reducedMotion = true;
    s.scanlines = true;   // scanlines are not set when a browser is created
    s.forceDark = true;   // nor is Force Dark: that belongs to a tab
    Effects e = pageeffects::OnBrowserCreated(s);
    CHECK(IsSet(e.accessibility, true));
    CHECK(IsSet(e.reducedMotion, true));
    CHECK(!e.scanlines && !e.forceDark && !e.smooth);
}

void NewTabGetsForceDarkOnlyWhenItIsOn() {
    Snapshot s;
    CHECK(!pageeffects::OnTabCreated(OpenTab(), s).forceDark);
    s.forceDark = true;
    CHECK(IsSet(pageeffects::OnTabCreated(OpenTab(), s).forceDark, true));
    CHECK(IsSet(pageeffects::OnTabCreated(OpenTab(WEB, true), s).forceDark, false));   // excepted: set off
    CHECK(IsSet(pageeffects::OnTabCreated(OpenTab(NEONNET), s).forceDark, false));      // NeonNet's own page
    CHECK(IsSet(pageeffects::OnTabCreated(OpenTab(L"about:blank"), s).forceDark, true));
    CHECK(!pageeffects::OnTabCreated(OtherBrowser(), s).forceDark);                     // not a tab
    CHECK(!pageeffects::OnTabCreated(OpenTab(), s).accessibility);                      // only Force Dark here
}

void LoadStartSetsScanlinesAndForceDarkAlways() {
    Snapshot s;
    Effects e = pageeffects::OnLoadStart(OpenTab(), s);
    CHECK(IsSet(e.scanlines, false));   // set to off, so an overlay from the last page goes
    CHECK(IsSet(e.forceDark, false));   // and an override from the last page is cleared
    s.scanlines = true;
    s.forceDark = true;
    e = pageeffects::OnLoadStart(OpenTab(), s);
    CHECK(IsSet(e.scanlines, true));
    CHECK(IsSet(e.forceDark, true));
    CHECK(IsSet(pageeffects::OnLoadStart(OpenTab(NEONNET), s).forceDark, false));
    CHECK(IsSet(pageeffects::OnLoadStart(OpenTab(WEB, true), s).forceDark, false));
    s.reducedMotion = true;
    CHECK(IsSet(pageeffects::OnLoadStart(OpenTab(), s).scanlines, false));
    CHECK(!pageeffects::OnLoadStart(OtherBrowser(), s).scanlines);
    CHECK(!pageeffects::OnLoadStart(OtherBrowser(), s).forceDark);
    CHECK(!pageeffects::OnLoadStart(SleepingTab(), s).scanlines);
}

void LoadFinishedSetsScanlines() {
    Snapshot s;
    s.scanlines = true;
    CHECK(IsSet(pageeffects::OnLoadFinished(OpenTab(), s).scanlines, true));
    CHECK(!pageeffects::OnLoadFinished(OpenTab(), s).forceDark);
    s.highContrast = true;
    CHECK(IsSet(pageeffects::OnLoadFinished(OpenTab(), s).scanlines, false));
    CHECK(!pageeffects::OnLoadFinished(OtherBrowser(), s).scanlines);
}

void RendererStartSendsTheSmoothSettingsAlways() {
    Snapshot s;
    s.smooth = true;
    s.smoothStep = 200;
    s.smoothTime = 700;
    Effects e = pageeffects::OnRendererStart(s);
    CHECK(e.smooth.has_value() && e.smooth->on && e.smooth->step == 200 && e.smooth->time == 700);
    s.reducedMotion = true;   // reduced motion turns smooth scrolling off
    e = pageeffects::OnRendererStart(s);
    CHECK(e.smooth.has_value() && !e.smooth->on);
    s.reducedMotion = false;
    s.smooth = false;   // sent off as well: the page must learn that it is off
    e = pageeffects::OnRendererStart(s);
    CHECK(e.smooth.has_value() && !e.smooth->on && e.smooth->step == 200 && e.smooth->time == 700);
    CHECK(!e.accessibility && !e.reducedMotion && !e.scanlines && !e.forceDark);
}

void SettingsReachTheTabsTheyConcern() {
    Snapshot s;
    s.scanlines = true;
    // scanlines: every tab with a browser, asleep or not
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::Scanlines, OpenTab(), s).scanlines, true));
    CHECK(!pageeffects::OnSettingChanged(settings::Id::Scanlines, SleepingTab(), s).scanlines);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::Scanlines, OtherBrowser(), s).scanlines);
    // accessibility: every browser that is open
    s.accessibility = true;
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::A11yTree, OtherBrowser(), s).accessibility, true));
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::A11yTree, OpenTab(), s).accessibility, true));
    CHECK(!pageeffects::OnSettingChanged(settings::Id::A11yTree, SleepingTab(), s).accessibility);
    s.accessibility = false;
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::A11yTree, OtherBrowser(), s).accessibility, false));
    // reduced motion: awake tabs, with their scanlines and smooth scrolling
    s.smooth = true;
    s.reducedMotion = true;
    Effects rm = pageeffects::OnSettingChanged(settings::Id::ReducedMotion, OpenTab(), s);
    CHECK(IsSet(rm.reducedMotion, true));
    CHECK(IsSet(rm.scanlines, false));
    CHECK(rm.smooth.has_value() && !rm.smooth->on);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::ReducedMotion, SleepingTab(), s).reducedMotion);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::ReducedMotion, SleepingTab(), s).smooth);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::ReducedMotion, OtherBrowser(), s).reducedMotion);
    // dock apps get reduced motion and smooth scrolling, but not scanlines
    Effects dockRm = pageeffects::OnSettingChanged(settings::Id::ReducedMotion, DockApp(), s);
    CHECK(IsSet(dockRm.reducedMotion, true));
    CHECK(!dockRm.scanlines);
    CHECK(dockRm.smooth.has_value() && !dockRm.smooth->on);
    s.reducedMotion = false;
    rm = pageeffects::OnSettingChanged(settings::Id::ReducedMotion, OpenTab(), s);
    CHECK(IsSet(rm.reducedMotion, false));
    CHECK(rm.smooth.has_value() && rm.smooth->on);
    dockRm = pageeffects::OnSettingChanged(settings::Id::ReducedMotion, DockApp(), s);
    CHECK(IsSet(dockRm.reducedMotion, false));
    CHECK(dockRm.smooth.has_value() && dockRm.smooth->on);
    // high contrast: awake tabs
    s.highContrast = true;
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::HighContrast, OpenTab(), s).scanlines, false));
    CHECK(!pageeffects::OnSettingChanged(settings::Id::HighContrast, SleepingTab(), s).scanlines);
    // smooth scrolling and the battery saver: every tab with a browser
    s.smooth = true;
    for (settings::Id id : { settings::Id::SmoothScroll, settings::Id::SmoothStep, settings::Id::SmoothTime,
                             settings::Id::BatterySaver, settings::Id::BatteryAuto }) {
        CHECK(pageeffects::OnSettingChanged(id, OpenTab(), s).smooth.has_value());
        CHECK(pageeffects::OnSettingChanged(id, DockApp(), s).smooth.has_value());
        CHECK(!pageeffects::OnSettingChanged(id, SleepingTab(), s).smooth);
        CHECK(!pageeffects::OnSettingChanged(id, OtherBrowser(), s).smooth);
    }
    CHECK(!pageeffects::OnSettingChanged(settings::Id::BgLimit, OpenTab(), s).smooth);   // not a smooth setting
    // Force Dark: awake tabs, each for its own address
    s.forceDark = true;
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::ForceDark, OpenTab(), s).forceDark, true));
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::ForceDark, OpenTab(WEB, true), s).forceDark, false));
    CHECK(IsSet(pageeffects::OnSettingChanged(settings::Id::ForceDark, OpenTab(NEONNET), s).forceDark, false));
    CHECK(!pageeffects::OnSettingChanged(settings::Id::ForceDark, SleepingTab(), s).forceDark);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::ForceDark, OtherBrowser(), s).forceDark);
    // a setting with no page effect
    CHECK(!pageeffects::OnSettingChanged(settings::Id::Favicons, OpenTab(), s).scanlines);
    CHECK(!pageeffects::OnSettingChanged(settings::Id::Favicons, OpenTab(), s).smooth);
}

void ExceptionChangeReachesAwakeTabsForForceDarkOnly() {
    Snapshot s;
    CHECK(IsSet(pageeffects::OnExceptionsChanged(sites::List::ForceDark, OpenTab(WEB, true), s).forceDark, false));
    s.forceDark = true;
    CHECK(IsSet(pageeffects::OnExceptionsChanged(sites::List::ForceDark, OpenTab(), s).forceDark, true));
    CHECK(!pageeffects::OnExceptionsChanged(sites::List::ForceDark, SleepingTab(), s).forceDark);
    CHECK(!pageeffects::OnExceptionsChanged(sites::List::ForceDark, OtherBrowser(), s).forceDark);
    CHECK(!pageeffects::OnExceptionsChanged(sites::List::ThirdPartyCookies, OpenTab(), s).forceDark);
    CHECK(!pageeffects::OnExceptionsChanged(sites::List::Ads, OpenTab(), s).forceDark);
}

}  // namespace

void PageEffectsTests() {
    ScanlinesNeedNoMotionAndNoContrast();
    ScanScriptOnlyChangesTheFlag();
    CreatedBrowsersGetOnlyTheOnEffects();
    NewTabGetsForceDarkOnlyWhenItIsOn();
    LoadStartSetsScanlinesAndForceDarkAlways();
    LoadFinishedSetsScanlines();
    RendererStartSendsTheSmoothSettingsAlways();
    SettingsReachTheTabsTheyConcern();
    ExceptionChangeReachesAwakeTabsForForceDarkOnly();
}
